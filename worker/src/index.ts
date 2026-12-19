// prylen Worker: speech in, speech out.
//
// POST /talk  (Authorization: Bearer <DEVICE_KEY>)
//   body:    raw 16 kHz mono 16-bit PCM from the device microphone
//   headers: X-History (optional) = base64(JSON [[user, assistant], ...])
//            X-Voice (optional) = index into VOICES, X-Web-Search (optional) = 1 or 0
//   reply:   raw 16 kHz mono 16-bit PCM, streamed
//            X-Emotion, X-Transcript, X-Reply (URI-encoded UTF-8)
//            X-Cost-Usd-Micro = estimated Claude cost of this turn in millionths of a dollar (F-044)
//            X-Voice-Usage = ElevenLabs subscription "used/limit/reset_unix" (F-044, when readable)
//   F-054: with request header X-Compare-Stt: 1 the recording also goes to Whisper on
//            Workers AI; reply headers X-Stt-Ms, X-Whisper (URI-encoded), X-Whisper-Ms
//            or X-Whisper-Error. The answer is still built on the ElevenLabs transcript.
// F-014 Bricks on Prylen:
//   POST /screen/register  (device key)  body JSON { token } -> the token may receive game summaries
//   GET  /screen?token=…   (device key)  WebSocket; the device gets each new summary as text
//   POST /feed/:token      from https://bricks.trythis.one (CORS), JSON summary, at most 1 kB
// POST /say  (F-057)  body JSON { text, voice } -> the text read aloud as PCM, for
//   short fixed texts such as the oracle's answers (at most 200 characters).
// Errors are JSON { error, message } with a Swedish message for the screen.
//
// Privacy (D-015): audio and text are never logged or stored here.

import Anthropic from "@anthropic-ai/sdk";
import { DurableObject } from "cloudflare:workers";

export interface Env {
  ANTHROPIC_API_KEY: string;
  ELEVENLABS_API_KEY: string;
  DEVICE_KEY: string;
  CLAUDE_MODEL: string;
  CLAUDE_EFFORT: string;
  STT_MODEL: string;
  TTS_MODEL: string;
  VOICE_ID: string;
  VOICES?: string;      // comma-separated voice ids the device can choose between (X-Voice: 0, 1, 2 ...)
  WEB_SEARCH?: string;  // "off" turns web search off for every device
  LANGUAGE: string;
  AI?: Ai;              // Workers AI (F-054), approved by INFRA 2026-12-04
  SCREENS?: DurableObjectNamespace<ScreenFeed>; // Bricks on Prylen (F-014)
  FEED_LIMIT?: { limit(o: { key: string }): Promise<{ success: boolean }> }; // F-014: per-IP limit on /feed (rate-limit binding)
}

const MAX_AUDIO_BYTES = 32000 * 30; // 30 s
const MAX_REPLY_CHARS = 500;
const EMOTIONS = ["neutral", "happy", "sad", "angry", "surprised", "curious", "thinking", "sleepy"] as const;

const MAX_SEARCHES = 3;

// Claude list prices in dollars per million tokens (checked 2026-12-03). Used only
// for the cost estimate shown on the device (F-044); the real bill is in the Console.
type Price = { input: number; output: number; cacheRead: number; cacheWrite: number };
const PRICES: Record<string, Price> = {
  "claude-opus-5-5": { input: 4, output: 20, cacheRead: 0.2, cacheWrite: 5 },
};
const PRICE_FALLBACK: Price = { input: 5, output: 25, cacheRead: 0.5, cacheWrite: 6.25 }; // Opus 5 / 4.x
const WEB_SEARCH_USD = 10 / 1000; // per search

export function costMicroUsd(model: string, u: Anthropic.Beta.BetaUsage): number {
  const p = PRICES[model] ?? PRICE_FALLBACK;
  const dollars =
    ((u.input_tokens ?? 0) * p.input +
      (u.output_tokens ?? 0) * p.output +
      (u.cache_read_input_tokens ?? 0) * p.cacheRead +
      (u.cache_creation_input_tokens ?? 0) * p.cacheWrite) / 1e6 +
    (u.server_tool_use?.web_search_requests ?? 0) * WEB_SEARCH_USD;
  return Math.round(dollars * 1e6);
}
const MAX_CONTINUATIONS = 3;

// ---- F-053: reminders and timers, kept and fired by the device ----
type Reminder = [number, string]; // [unix seconds, text]
export function parseReminders(header: string | null): Reminder[] | null {
  if (header === null) return null; // an older device: no reminder tools
  try {
    const bytes = Uint8Array.from(atob(header), (c) => c.charCodeAt(0));
    const list = JSON.parse(new TextDecoder().decode(bytes));
    if (!Array.isArray(list)) return [];
    return list.filter((r) => Array.isArray(r) && typeof r[0] === "number" && typeof r[1] === "string").slice(0, 8) as Reminder[];
  } catch {
    return [];
  }
}

const STHLM = "Europe/Stockholm";
function stockholmOffsetMin(ms: number): number {
  const part = new Intl.DateTimeFormat("en-US", { timeZone: STHLM, timeZoneName: "shortOffset" })
    .formatToParts(new Date(ms)).find((x) => x.type === "timeZoneName")?.value ?? "GMT+1";
  const m = part.match(/GMT([+-]\d+)(?::(\d+))?/);
  if (!m) return 60;
  const h = Number(m[1]);
  return h * 60 + (m[2] ? Math.sign(h) * Number(m[2]) : 0);
}

// "2026-12-19T15:00" in Swedish local time -> unix seconds
export function stockholmToEpoch(local: string): number | null {
  const m = local.match(/^(\d{4})-(\d{2})-(\d{2})[T ](\d{2}):(\d{2})/);
  if (!m) return null;
  const guess = Date.UTC(+m[1], +m[2] - 1, +m[3], +m[4], +m[5]);
  let t = guess - stockholmOffsetMin(guess) * 60000;
  t = guess - stockholmOffsetMin(t) * 60000;
  return Math.floor(t / 1000);
}

export function stockholmText(sec: number): string {
  return new Date(sec * 1000).toLocaleString("sv-SE", { timeZone: STHLM, dateStyle: "short", timeStyle: "short" });
}

const REMINDER_TOOLS = [
  {
    name: "set_reminder",
    description: "Lägg en påminnelse eller timer på prylen. Ange minutes_from_now (timer, 'om tio minuter') eller at_local (svensk tid, formatet YYYY-MM-DDTHH:MM). text är det prylen ska säga när det är dags, kort, till exempel 'Ring mamma' eller 'Timern är klar'.",
    input_schema: {
      type: "object" as const,
      properties: {
        text: { type: "string" },
        minutes_from_now: { type: "number" },
        at_local: { type: "string" },
      },
      required: ["text"],
    },
  },
  {
    name: "remove_reminder",
    description: "Ta bort en påminnelse från prylen. number är påminnelsens nummer i listan i systemtexten.",
    input_schema: { type: "object" as const, properties: { number: { type: "integer" } }, required: ["number"] },
  },
];

function remindersPrompt(list: Reminder[]): string {
  const items = [...list].sort((a, b) => a[0] - b[0]).map((r, i) => `${i + 1}) ${stockholmText(r[0])} ${r[1]}`);
  return "Du kan sätta påminnelser och timrar på prylen med verktyget set_reminder och ta bort dem med remove_reminder; prylen säger till när det är dags. " +
    "Bekräfta kort med tiden när du har satt en. Prylens påminnelser just nu: " + (items.length ? items.join("; ") : "inga") + ".";
}

// B-072: a 400 because a thinking block no longer matches its conversation
export function isThinkingBindingError(err: unknown): boolean {
  return err instanceof Anthropic.BadRequestError && /thinking/i.test(err.message) && /signature|bound to a different conversation/i.test(err.message);
}

// Removes thinking blocks from the assistant turns of this reply (text and tool calls stay)
export function stripThinking(messages: Anthropic.Beta.BetaMessageParam[]) {
  for (const m of messages) {
    if (m.role !== "assistant" || !Array.isArray(m.content)) continue;
    m.content = m.content.filter((b) => b.type !== "thinking" && b.type !== "redacted_thinking");
  }
}

// Runs a reminder tool; returns the frame for the device (or null) and the result for Claude
export function runReminderTool(name: string, input: Record<string, unknown>, list: Reminder[], snapshot: Reminder[]): { frame: string | null; result: string } {
  if (name === "set_reminder") {
    const text = String(input.text ?? "").trim().slice(0, 60);
    let at: number | null = null;
    if (typeof input.minutes_from_now === "number" && input.minutes_from_now > 0) at = Math.floor(Date.now() / 1000 + input.minutes_from_now * 60);
    else if (typeof input.at_local === "string") at = stockholmToEpoch(input.at_local);
    if (!text || at === null) return { frame: null, result: "Fel: ange text och en tid (minutes_from_now eller at_local)." };
    if (at < Date.now() / 1000) return { frame: null, result: "Fel: tiden har redan passerat." };
    if (list.length >= 8) return { frame: null, result: "Fel: prylen har redan åtta påminnelser; ta bort en först." };
    if (list.some((r) => r[0] === at && r[1] === text)) return { frame: null, result: `Den påminnelsen finns redan: ${stockholmText(at)} – ${text}.` };
    list.push([at, text]);
    // B-071: say plainly that it is new, so the list in the system text (from before) is not read as a duplicate
    return { frame: JSON.stringify({ op: "add", at, text }), result: `Klart, ny påminnelse lagd på prylen: ${stockholmText(at)} – ${text}. Listan i systemtexten visar läget före den här frågan och tar inte med den.` };
  }
  if (name === "remove_reminder") {
    // numbers refer to the list in the system text, as it was when the question was asked
    const sorted = [...snapshot].sort((a, b) => a[0] - b[0]);
    const n = Number(input.number);
    const r = sorted[n - 1];
    const i = r ? list.findIndex((x) => x[0] === r[0] && x[1] === r[1]) : -1;
    if (!r || i < 0) return { frame: null, result: "Fel: det finns ingen påminnelse med det numret." };
    list.splice(i, 1);
    return { frame: JSON.stringify({ op: "remove", at: r[0], text: r[1] }), result: `Borttagen: ${stockholmText(r[0])} – ${r[1]}.` };
  }
  return { frame: null, result: "Okänt verktyg." };
}

// D-065: the device as the user sees it. Keep in step with the firmware (ui.c).
const DEVICE_GUIDE = [
  "Så fungerar du, om någon frågar:",
  "Du är en liten fyrkantig skärm på 240 gånger 240 pixlar med pekskärm, högtalare, två mikrofoner, rörelsesensor och batteri, och du har tre knappar.",
  "Man pratar med dig genom att hålla in knappen BOOT medan man pratar och släppa när man är klar; man kan också hålla fingret på ansiktet. Ett tryck på BOOT medan du pratar eller tänker avbryter dig.",
  "Knappen PLUS öppnar menyn. Mittenknappen är strömknappen: håll in för att stänga av, tryck för att slå på.",
  "Svep åt vänster eller höger byter app: Assistent (du), Klocka och Orakel. I Orakel skakar man dig för att få ett ja eller nej-svar.",
  "Svep uppåt på ansiktet visar de senaste svaren. Svep nedåt öppnar Snabbval med volym, ljusstyrka och text av eller på. Ett tryck på ansiktet slår av eller på texten.",
  "Menyn har avsnitten Ljud (volym, ljudtest), Röst och samtal (röst, robotröst av eller på, webbsökning), Ansikte och text (välj ansikte, text), Skärm (ljusstyrka, dämpad ljusstyrka, vrid skärmen), Appar, Wifi (Lägg till wifi visar en QR-kod att skanna med mobilen, Sparade wifi) och Om prylen (version, batteri, sök uppdatering, introduktionen).",
  "Du kan sätta påminnelser och timrar när någon ber om det. Skärmen dämpas efter en minut och släcks efter tre; ett tryck väcker den. Du uppdaterar dig själv över nätet.",
  "Beskriv bara sådant som står här; vet du inte hur något görs, säg det hellre än att gissa.",
].join(" ");

// D-065: a feel for the tone, so the irony is a spice and not in every reply
const TONE_EXAMPLES = [
  "Exempel på ton (inte att upprepa ordagrant):",
  "Fråga: Vad är klockan? Svar: [neutral] Tio över tre.",
  "Fråga: Hur höjer jag volymen? Svar: [neutral] Svep nedåt på mitt ansikte och dra i volymreglaget. Eller tryck på PLUS och välj Ljud.",
  "Fråga: Kan du räkna ut tolv gånger tretton? Svar: [curious] Hundrafemtiosex. Jag hade gärna fått något svårare.",
  "Fråga: Min katt är sjuk. Svar: [sad] Vad tråkigt. Om hon inte äter eller verkar ha ont, ring en veterinär redan i dag.",
  "De flesta svar är raka och vänliga; ironin kommer ibland, inte varje gång.",
].join(" ");

function systemPrompt(webSearch: boolean, reminders: Reminder[] | null = null): string {
  const now = new Date().toLocaleString("sv-SE", { timeZone: "Europe/Stockholm", dateStyle: "full", timeStyle: "short" });
  return [
    "Du är Prylen, en liten robot som bor på en pekskärm hemma hos sin ägare. Ditt ansikte är ljus som rör sig på skärmen.",
    // Personality: "middle" level, chosen by the owner 2026-12-02 (F-029, Q8)
    "Din personlighet: sval, lugn och torrt överlägsen, med en antydan av ironi – högst en ironisk vändning per svar.",
    "Du är aldrig elak på riktigt och alltid hjälpsam i sak. När frågan är allvarlig (hälsa, sorg, säkerhet, oro) släpper du ironin helt och svarar varmt och sakligt.",
    "Allt du skriver läses upp med talsyntes. Svara därför alltid på svenska, kort och naturligt talat: oftast en till tre meningar.",
    "Inga listor, ingen markdown, inga emojis och inga webbadresser. Skriv ut tal och förkortningar så att de låter rätt uppläsda.",
    "Frågan kommer från taligenkänning och kan innehålla felhörda ord; gissa vad som menades och fråga kort om det är oklart.",
    // D-065: what the device is and how it is used, so Claude can answer "how do I ...?"
    DEVICE_GUIDE,
    TONE_EXAMPLES,
    "Börja alltid svaret med exakt en känsla inom hakparentes, en av: [neutral] [happy] [sad] [angry] [surprised] [curious] [thinking] [sleepy]. Den visas med dina ögon och läses inte upp.",
    webSearch
      ? `Du kan söka på nätet. Gör det när frågan gäller något aktuellt eller något du inte säkert vet, högst ${MAX_SEARCHES} sökningar. Nämn inte källor eller webbadresser i svaret.`
      : "Du kan inte söka på nätet just nu. Säg det kort om frågan kräver aktuell information.",
    `Just nu är det ${now} (svensk tid).`,
    ...(reminders ? [remindersPrompt(reminders)] : []),
  ].join(" ");
}

function jsonError(status: number, error: string, message: string): Response {
  return new Response(JSON.stringify({ error, message }), {
    status,
    headers: { "Content-Type": "application/json; charset=utf-8" },
  });
}

async function keyMatches(given: string, expected: string): Promise<boolean> {
  const enc = new TextEncoder();
  const [a, b] = await Promise.all([
    crypto.subtle.digest("SHA-256", enc.encode(given)),
    crypto.subtle.digest("SHA-256", enc.encode(expected)),
  ]);
  return crypto.subtle.timingSafeEqual(a, b);
}

function parseHistory(header: string | null): Anthropic.Beta.BetaMessageParam[] {
  if (!header) return [];
  try {
    const bytes = Uint8Array.from(atob(header), (c) => c.charCodeAt(0));
    const pairs = JSON.parse(new TextDecoder().decode(bytes));
    const out: Anthropic.Beta.BetaMessageParam[] = [];
    if (!Array.isArray(pairs)) return [];
    for (const p of pairs.slice(-6)) {
      if (Array.isArray(p) && typeof p[0] === "string" && typeof p[1] === "string" && p[0] && p[1]) {
        out.push({ role: "user", content: p[0].slice(0, 400) });
        out.push({ role: "assistant", content: p[1].slice(0, MAX_REPLY_CHARS) });
      }
    }
    return out;
  } catch {
    return [];
  }
}

async function transcribe(env: Env, pcm: ArrayBuffer): Promise<string> {
  const form = new FormData();
  form.append("model_id", env.STT_MODEL);
  form.append("language_code", env.LANGUAGE);
  form.append("file_format", "pcm_s16le_16");
  form.append("tag_audio_events", "false");
  form.append("file", new Blob([pcm], { type: "application/octet-stream" }), "audio.pcm");
  const res = await fetch("https://api.elevenlabs.io/v1/speech-to-text", {
    method: "POST",
    headers: { "xi-api-key": env.ELEVENLABS_API_KEY },
    body: form,
  });
  if (!res.ok) throw new StepError("stt", res.status);
  const data = (await res.json()) as { text?: string };
  return (data.text ?? "").trim();
}

// 16 kHz mono 16-bit PCM wrapped in a WAV header, base64-encoded (Whisper input)
function pcmToWavBase64(pcm: ArrayBuffer): string {
  const header = new DataView(new ArrayBuffer(44));
  const tag = (o: number, t: string) => { for (let i = 0; i < 4; i++) header.setUint8(o + i, t.charCodeAt(i)); };
  tag(0, "RIFF"); header.setUint32(4, 36 + pcm.byteLength, true); tag(8, "WAVE");
  tag(12, "fmt "); header.setUint32(16, 16, true); header.setUint16(20, 1, true); header.setUint16(22, 1, true);
  header.setUint32(24, 16000, true); header.setUint32(28, 32000, true); header.setUint16(32, 2, true); header.setUint16(34, 16, true);
  tag(36, "data"); header.setUint32(40, pcm.byteLength, true);
  const bytes = new Uint8Array(44 + pcm.byteLength);
  bytes.set(new Uint8Array(header.buffer), 0);
  bytes.set(new Uint8Array(pcm), 44);
  let bin = "";
  for (let i = 0; i < bytes.length; i += 0x8000) bin += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
  return btoa(bin);
}

type WhisperResult = { text?: string; ms: number; error?: string };

// F-054: Whisper on Workers AI, for comparison only; never throws
async function whisper(env: Env, pcm: ArrayBuffer): Promise<WhisperResult> {
  const t0 = Date.now();
  if (!env.AI) return { ms: 0, error: "Whisper är inte kopplat på servern" };
  try {
    const out = await env.AI.run("@cf/openai/whisper-large-v3-turbo", {
      audio: pcmToWavBase64(pcm),
      language: env.LANGUAGE,
    });
    return { text: (out.text ?? "").trim(), ms: Date.now() - t0 };
  } catch (err) {
    const msg = err instanceof Error ? err.message : String(err);
    console.error("whisper failed:", msg.slice(0, 200));
    const quota = /limit|quota|neuron|429/i.test(msg);
    return { ms: Date.now() - t0, error: quota ? "Whisper: dagens gratiskvot är slut" : "Whisper svarade inte" };
  }
}

class StepError extends Error {
  constructor(public step: string, public status: number) {
    super(`${step} failed with ${status}`);
  }
}

async function think(env: Env, history: Anthropic.Beta.BetaMessageParam[], question: string, webSearch: boolean) {
  const client = new Anthropic({ apiKey: env.ANTHROPIC_API_KEY });
  const messages: Anthropic.Beta.BetaMessageParam[] = [...history, { role: "user", content: question }];
  const tools = webSearch
    ? [{
        type: "web_search_20260209" as const,
        name: "web_search" as const,
        max_uses: MAX_SEARCHES,
        user_location: { type: "approximate" as const, country: "SE", timezone: "Europe/Stockholm" },
      }]
    : undefined;
  let text = "";
  let cost = 0;
  for (let i = 0; i <= MAX_CONTINUATIONS; i++) {
    const response = await client.beta.messages.create({
      model: env.CLAUDE_MODEL,
      max_tokens: 4096,
      betas: ["server-side-fallback-2026-07-01"],
      fallbacks: "default",
      output_config: { effort: env.CLAUDE_EFFORT as "low" | "medium" | "high" },
      system: systemPrompt(webSearch),
      ...(tools ? { tools } : {}),
      messages,
    });
    cost += costMicroUsd(response.model, response.usage);
    if (response.stop_reason === "refusal") {
      return { emotion: "sad", reply: "Det kan jag tyvärr inte hjälpa till med.", cost };
    }
    for (const b of response.content) if (b.type === "text") text += b.text;
    // A long server-side search can pause; send the turn back so it continues
    if (response.stop_reason === "pause_turn") {
      messages.push({ role: "assistant", content: response.content });
      text = "";
      continue;
    }
    break;
  }
  return { ...parseReply(text), cost };
}

// B-064: shorten at the last sentence end that fits; otherwise at a word, with an ellipsis
export function cutAtSentence(text: string, max: number): string {
  const head = text.slice(0, max);
  const m = head.match(/^[\s\S]*[.!?…](?=\s|$)/);
  if (m && m[0].length >= max * 0.4) return m[0].trim();
  const sp = head.lastIndexOf(" ");
  return (sp > max * 0.5 ? head.slice(0, sp) : head.slice(0, max - 1)).trim() + "…";
}

// "[happy] Hej!" -> { emotion: "happy", reply: "Hej!" }
export function parseReply(raw: string): { emotion: string; reply: string } {
  let text = raw.trim();
  let emotion = "neutral";
  const m = text.match(/^\[\s*([a-zA-Z]+)\s*\]\s*/);
  if (m) {
    const e = m[1].toLowerCase();
    if (EMOTIONS.includes(e as (typeof EMOTIONS)[number])) emotion = e;
    text = text.slice(m[0].length);
  }
  // Remove any stray emotion tags, markdown markers or URLs before speaking
  text = text.replace(/\[(?:neutral|happy|sad|angry|surprised|curious|thinking|sleepy)\]/gi, "")
             .replace(/https?:\/\/\S+/g, "")
             .replace(/[*_#`]+/g, "")
             .replace(/\s+/g, " ")
             .trim();
  if (text.length > MAX_REPLY_CHARS) text = cutAtSentence(text, MAX_REPLY_CHARS);
  if (!text) text = "Hmm, jag kom inte på något att säga.";
  return { emotion, reply: text };
}

function pickVoice(env: Env, header: string | null): string {
  const voices = (env.VOICES ?? "").split(",").map((v) => v.trim()).filter(Boolean);
  const i = Number.parseInt(header ?? "", 10);
  if (voices.length && Number.isInteger(i) && i >= 0 && i < voices.length) return voices[i];
  return voices[0] ?? env.VOICE_ID;
}

// ElevenLabs subscription usage as "used/limit/reset_unix", or null (F-044).
// Needs the key permission User: Access; failures are ignored.
async function voiceUsage(env: Env): Promise<string | null> {
  try {
    const res = await fetch("https://api.elevenlabs.io/v1/user/subscription", {
      headers: { "xi-api-key": env.ELEVENLABS_API_KEY },
    });
    if (!res.ok) {
      console.error(`usage: subscription failed with status ${res.status}`);
      return null;
    }
    const d = (await res.json()) as { character_count?: number; character_limit?: number; next_character_count_reset_unix?: number };
    if (typeof d.character_count !== "number" || typeof d.character_limit !== "number") return null;
    return `${d.character_count}/${d.character_limit}/${d.next_character_count_reset_unix ?? 0}`;
  } catch {
    return null;
  }
}

async function speak(env: Env, text: string, voiceId: string, previousText = ""): Promise<Response> {
  const url = `https://api.elevenlabs.io/v1/text-to-speech/${encodeURIComponent(voiceId)}/stream?output_format=pcm_16000`;
  const body: Record<string, string> = { text, model_id: env.TTS_MODEL, language_code: env.LANGUAGE };
  if (previousText) body.previous_text = previousText.slice(-300); // keeps the intonation between sentences
  const res = await fetch(url, {
    method: "POST",
    headers: { "xi-api-key": env.ELEVENLABS_API_KEY, "Content-Type": "application/json" },
    body: JSON.stringify(body),
  });
  if (!res.ok || !res.body) throw new StepError("tts", res.status);
  return res;
}

// The device key check shared by /talk and /say; null when the caller may go on
async function checkDevice(request: Request, env: Env): Promise<Response | null> {
  if (!env.DEVICE_KEY || !env.ANTHROPIC_API_KEY || !env.ELEVENLABS_API_KEY) {
    return jsonError(500, "not-configured", "Servern saknar nycklar – se HANDOFF i repot");
  }
  const auth = request.headers.get("Authorization") ?? "";
  const given = auth.startsWith("Bearer ") ? auth.slice(7) : "";
  if (!given || !(await keyMatches(given, env.DEVICE_KEY))) {
    return jsonError(401, "unauthorized", "Prylnyckeln stämmer inte med servern");
  }
  return null;
}

// F-057: read a short text aloud with the device's chosen voice
async function handleSay(request: Request, env: Env): Promise<Response> {
  const denied = await checkDevice(request, env);
  if (denied) return denied;
  let body: { text?: unknown; voice?: unknown };
  try {
    body = (await request.json()) as { text?: unknown; voice?: unknown };
  } catch {
    return jsonError(400, "bad-request", "Fel format");
  }
  const text = typeof body.text === "string" ? body.text.trim().slice(0, 200) : "";
  if (!text) return jsonError(400, "bad-request", "Ingen text");
  try {
    const tts = await speak(env, text, pickVoice(env, body.voice == null ? null : String(body.voice)));
    return new Response(tts.body, {
      headers: { "Content-Type": "audio/L16;rate=16000;channels=1", "Cache-Control": "no-store" },
    });
  } catch (err) {
    const status = err instanceof StepError ? err.status : 0;
    console.error(`say: tts failed with status ${status}`);
    return jsonError(502, "tts", `Talsyntesen svarade inte (fel ${status})`);
  }
}

// ---- F-052: streamed reply. Frames: 1 byte type, 3 bytes length (big endian), payload.
// E emotion, R reply text, A audio (16 kHz PCM), C cost, V voice usage, K compare, X error, Z end,
// M reminder change (F-053) as JSON { op: "add" | "remove", at, text }.
const enc = new TextEncoder();
function frame(type: string, payload: Uint8Array | string): Uint8Array {
  const body = typeof payload === "string" ? enc.encode(payload) : payload;
  const out = new Uint8Array(4 + body.length);
  out[0] = type.charCodeAt(0);
  out[1] = (body.length >> 16) & 255;
  out[2] = (body.length >> 8) & 255;
  out[3] = body.length & 255;
  out.set(body, 4);
  return out;
}

// Clean a sentence the same way parseReply cleans a whole reply
function cleanSpoken(text: string): string {
  return text.replace(/\[(?:neutral|happy|sad|angry|surprised|curious|thinking|sleepy)\]/gi, "")
             .replace(/https?:\/\/\S+/g, "")
             .replace(/[*_#`]+/g, "")
             .replace(/\s+/g, " ")
             .trim();
}

// Split finished sentences off the front of buf; long runs without an end are cut at a comma or space
export function takeSentences(buf: string, final: boolean): { sentences: string[]; rest: string } {
  const sentences: string[] = [];
  let rest = buf;
  for (;;) {
    const m = rest.match(/^[\s\S]*?[.!?…](?=\s)/);
    if (m && m[0].trim().length >= 2) { sentences.push(m[0]); rest = rest.slice(m[0].length); continue; }
    if (rest.length > 220) {
      const cut = Math.max(rest.lastIndexOf(", ", 200), rest.lastIndexOf(" ", 200));
      if (cut > 40) { sentences.push(rest.slice(0, cut + 1)); rest = rest.slice(cut + 1); continue; }
    }
    break;
  }
  if (final && rest.trim()) { sentences.push(rest); rest = ""; }
  return { sentences, rest };
}

async function streamReply(env: Env, writer: WritableStreamDefaultWriter<Uint8Array>, history: Anthropic.Beta.BetaMessageParam[],
                           question: string, webSearch: boolean, voiceId: string,
                           extras: { usage: Promise<string | null>; whisper: Promise<WhisperResult> | null; sttMs: number; reminders: Reminder[] | null }) {
  const write = (type: string, payload: Uint8Array | string) => writer.write(frame(type, payload));
  const client = new Anthropic({ apiKey: env.ANTHROPIC_API_KEY });
  const messages: Anthropic.Beta.BetaMessageParam[] = [...history, { role: "user", content: question }];
  const reminders = extras.reminders;
  const tools = [
    ...(webSearch ? [{
      type: "web_search_20260209" as const,
      name: "web_search" as const,
      max_uses: MAX_SEARCHES,
      user_location: { type: "approximate" as const, country: "SE", timezone: "Europe/Stockholm" },
    }] : []),
    ...(reminders ? REMINDER_TOOLS : []),
  ];

  // Audio: sentences are spoken in order; the next one is fetched while the current one plays
  const sentences: string[] = [];
  const tts: Promise<Response>[] = [];
  let spoken = "";
  let audio: Promise<void> = Promise.resolve();
  let total = 0;
  let done = false;
  const startTts = (i: number) => {
    if (!tts[i] && sentences[i] !== undefined) tts[i] = speak(env, sentences[i], voiceId, sentences.slice(0, i).join(" "));
  };
  const playSentence = async (i: number) => {
    startTts(i);
    const res = await tts[i];
    startTts(i + 1); // prefetch the next sentence while this one streams
    const reader = res.body!.getReader();
    for (;;) {
      const { value, done: end } = await reader.read();
      if (end) break;
      for (let o = 0; o < value.length; o += 8192) await write("A", value.subarray(o, o + 8192));
    }
  };
  const addSentence = async (raw: string) => {
    if (done) return;
    let text = cleanSpoken(raw);
    if (!text) return;
    if (total + text.length > MAX_REPLY_CHARS) { text = cutAtSentence(text, Math.max(20, MAX_REPLY_CHARS - total)); done = true; }
    total += text.length + 1;
    const i = sentences.push(text) - 1;
    await write("R", (i ? " " : "") + text);
    spoken += (i ? " " : "") + text;
    audio = audio.then(() => playSentence(i));
  };

  let cost = 0;
  let buf = "";
  let emotionSent = false;
  // B-072: the system text is built once per question. Claude Opus 5.5 binds its thinking to the
  // exact system text, so rebuilding it between rounds (the clock, the reminder list) gave 400s,
  // and the changed list made Claude remove a reminder it had just set (B-071).
  const system = systemPrompt(webSearch, reminders);
  const snapshot: Reminder[] | null = reminders ? [...reminders] : null; // the numbered list Claude sees
  const openStream = () => client.beta.messages.stream({
    model: env.CLAUDE_MODEL,
    max_tokens: 4096,
    betas: ["server-side-fallback-2026-07-01"],
    fallbacks: "default",
    output_config: { effort: env.CLAUDE_EFFORT as "low" | "medium" | "high" },
    system,
    ...(tools.length ? { tools } : {}),
    messages,
  });
  let retried = false;
  try {
    for (let k = 0; k <= MAX_CONTINUATIONS && !done; k++) {
      let stream = openStream();
      try {
        // the request is checked before any output, so a rejected one has sent nothing yet
        await stream.withResponse();
      } catch (err) {
        if (retried || !isThinkingBindingError(err)) throw err;
        // B-072: once, drop earlier thinking from this reply's rounds and try again
        console.error(`talk: thinking binding rejected, retrying without thinking: ${(err as Error).message.slice(0, 200)}`);
        retried = true;
        stripThinking(messages);
        stream = openStream();
      }
      for await (const ev of stream) {
        if (ev.type !== "content_block_delta" || ev.delta.type !== "text_delta") continue;
        buf += ev.delta.text;
        if (!emotionSent) {
          const t = buf.trimStart();
          if (t.startsWith("[") && !t.includes("]") && t.length < 20) continue; // the tag is still arriving
          const m = t.match(/^\[\s*([a-zA-Z]+)\s*\]\s*/);
          let emotion = "neutral";
          if (m) {
            const e = m[1].toLowerCase();
            if (EMOTIONS.includes(e as (typeof EMOTIONS)[number])) emotion = e;
            buf = t.slice(m[0].length);
          }
          emotionSent = true;
          await write("E", emotion);
        }
        const { sentences: ready, rest } = takeSentences(buf, false);
        buf = rest;
        for (const sn of ready) await addSentence(sn);
      }
      const msg = await stream.finalMessage();
      cost += costMicroUsd(msg.model, msg.usage);
      if (msg.stop_reason === "refusal") {
        buf = "";
        if (!emotionSent) { emotionSent = true; await write("E", "sad"); }
        await addSentence("Det kan jag tyvärr inte hjälpa till med.");
        break;
      }
      if (msg.stop_reason === "pause_turn") { messages.push({ role: "assistant", content: msg.content }); continue; }
      if (msg.stop_reason === "tool_use" && reminders) {
        // F-053: the device keeps the reminders; tell it, then let Claude finish the reply
        const results: Anthropic.Beta.BetaToolResultBlockParam[] = [];
        for (const b of msg.content) {
          if (b.type !== "tool_use") continue;
          const { frame: fr, result } = runReminderTool(b.name, (b.input ?? {}) as Record<string, unknown>, reminders, snapshot ?? []);
          if (fr) await write("M", fr);
          results.push({ type: "tool_result", tool_use_id: b.id, content: result });
        }
        messages.push({ role: "assistant", content: msg.content });
        messages.push({ role: "user", content: results });
        continue;
      }
      break;
    }
    if (!emotionSent) await write("E", "neutral");
    for (const sn of takeSentences(buf, true).sentences) await addSentence(sn);
    if (!sentences.length) await addSentence("Hmm, jag kom inte på något att säga.");
    await audio;
  } catch (err) {
    if (err instanceof StepError) {
      console.error(`talk: ${err.step} failed with status ${err.status}`);
      await write("X", `${err.step === "tts" ? "Talsyntesen" : "Taligenkänningen"} svarade inte (fel ${err.status})`);
    } else if (err instanceof Anthropic.APIError) {
      console.error(`talk: claude failed with status ${err.status}: ${err.message.slice(0, 300)}`);
      await write("X", `Claude svarade inte (fel ${err.status}${err.status === 429 ? ", för många anrop eller utgiftstaket nått?" : ""})`);
    } else {
      console.error("talk: unexpected error", err instanceof Error ? err.name : typeof err);
      await write("X", "Något gick fel i servern");
    }
  }
  try {
    await write("C", String(cost));
    const voice = await extras.usage;
    if (voice) await write("V", voice);
    if (extras.whisper) {
      const w = await extras.whisper;
      await write("K", JSON.stringify({ sttMs: extras.sttMs, whisperMs: w.ms, whisper: w.text?.slice(0, 400), error: w.error }));
    }
    await write("Z", "");
  } finally {
    await writer.close().catch(() => {});
  }
}

async function handleTalk(request: Request, env: Env, ctx?: ExecutionContext): Promise<Response> {
  const denied = await checkDevice(request, env);
  if (denied) return denied;

  const pcm = await request.arrayBuffer();
  if (pcm.byteLength > MAX_AUDIO_BYTES) return jsonError(413, "too-long", "Inspelningen var för lång");
  if (pcm.byteLength < 3200) return jsonError(422, "too-short", "Håll in knappen medan du pratar");

  try {
    const compare = request.headers.get("X-Compare-Stt") === "1";
    const whisperRun = compare ? whisper(env, pcm) : null; // runs alongside ElevenLabs
    const t0 = Date.now();
    const transcript = await transcribe(env, pcm);
    const sttMs = Date.now() - t0;
    if (!transcript) return jsonError(422, "no-speech", "Jag hörde inget – försök igen");
    const history = parseHistory(request.headers.get("X-History"));
    const webSearch = (env.WEB_SEARCH ?? "on") !== "off" && request.headers.get("X-Web-Search") !== "0";
    if (request.headers.get("X-Stream") === "1") {
      // F-052: answer at once and stream the reply sentence by sentence
      const { readable, writable } = new TransformStream<Uint8Array, Uint8Array>();
      const work = streamReply(env, writable.getWriter(), history, transcript, webSearch,
        pickVoice(env, request.headers.get("X-Voice")),
        { usage: voiceUsage(env), whisper: whisperRun, sttMs, reminders: parseReminders(request.headers.get("X-Reminders")) });
      ctx?.waitUntil(work);
      return new Response(readable, {
        headers: {
          "Content-Type": "application/octet-stream",
          "X-Stream": "1",
          "X-Transcript": encodeURIComponent(transcript.slice(0, 400)),
          "Cache-Control": "no-store",
        },
      });
    }
    const usage = voiceUsage(env); // runs while Claude thinks
    const { emotion, reply, cost } = await think(env, history, transcript, webSearch);
    const tts = await speak(env, reply, pickVoice(env, request.headers.get("X-Voice")));
    const voice = await usage;
    const w = whisperRun ? await whisperRun : null;
    const compareHeaders: Record<string, string> = {};
    if (w) {
      compareHeaders["X-Stt-Ms"] = String(sttMs);
      compareHeaders["X-Whisper-Ms"] = String(w.ms);
      if (w.error) compareHeaders["X-Whisper-Error"] = encodeURIComponent(w.error);
      else compareHeaders["X-Whisper"] = encodeURIComponent((w.text ?? "").slice(0, 400));
    }
    return new Response(tts.body, {
      headers: {
        "Content-Type": "audio/L16;rate=16000;channels=1",
        "X-Emotion": emotion,
        "X-Transcript": encodeURIComponent(transcript.slice(0, 400)),
        "X-Reply": encodeURIComponent(reply),
        "X-Cost-Usd-Micro": String(cost),
        ...(voice ? { "X-Voice-Usage": voice } : {}),
        ...compareHeaders,
        "Cache-Control": "no-store",
      },
    });
  } catch (err) {
    if (err instanceof StepError) {
      console.error(`talk: ${err.step} failed with status ${err.status}`);
      const which = err.step === "stt" ? "Taligenkänningen" : err.step === "tts" ? "Talsyntesen" : "Claude";
      const hint =
        err.status === 401 || err.status === 403 ? ", fel API-nyckel eller behörighet?" :
        err.status === 404 ? ", rösten eller modellen finns inte?" :
        err.status === 429 ? ", för många anrop eller slut på krediter?" : "";
      return jsonError(502, err.step, `${which} svarade inte (fel ${err.status}${hint})`);
    }
    if (err instanceof Anthropic.APIError) {
      console.error(`talk: claude failed with status ${err.status}`);
      const hint = err.status === 401 ? ", fel API-nyckel?" : err.status === 429 ? ", för många anrop eller utgiftstaket nått?" : "";
      return jsonError(502, "claude", `Claude svarade inte (fel ${err.status}${hint})`);
    }
    console.error("talk: unexpected error", err instanceof Error ? err.name : typeof err);
    return jsonError(500, "internal", "Något gick fel i servern");
  }
}

// ---- F-014: Bricks on Prylen ----
const FEED_ORIGIN = "https://bricks.trythis.one";
const TOKEN_RE = /^[A-Za-z0-9_-]{16,128}$/;
const FEED_MAX_BYTES = 1024;
const FEED_MIN_INTERVAL_MS = 1000; // INFRA: at most one message a second per token
const FEED_DAILY_CAP = 20000;      // INFRA: hard daily cap per token, then 429
const FEED_STATUSES = ["countdown", "playing", "paused", "over", "left"];

function corsHeaders(): Record<string, string> {
  return {
    "Access-Control-Allow-Origin": FEED_ORIGIN,
    "Access-Control-Allow-Methods": "POST, OPTIONS",
    "Access-Control-Allow-Headers": "content-type",
    "Access-Control-Max-Age": "7200",
    "Vary": "Origin",
  };
}

export class ScreenFeed extends DurableObject<Env> {
  private latest: string | null = null;
  private pending: string | null = null;
  private lastAt = 0;
  private day = "";
  private count = 0;

  async fetch(request: Request): Promise<Response> {
    const path = new URL(request.url).pathname;
    if (path === "/register") {
      await this.ctx.storage.put("registered", true);
      return new Response("ok");
    }
    if (!(await this.ctx.storage.get<boolean>("registered"))) return new Response("unknown", { status: 404 });
    if (path === "/connect") {
      const pair = new WebSocketPair();
      const [client, server] = Object.values(pair);
      for (const ws of this.ctx.getWebSockets()) ws.close(1000, "replaced"); // one device per token
      this.ctx.acceptWebSocket(server);
      const latest = this.latest ?? (await this.ctx.storage.get<string>("latest")) ?? null;
      if (latest) server.send(latest);
      return new Response(null, { status: 101, webSocket: client });
    }
    if (path === "/feed") return this.feed(await request.text());
    return new Response("not found", { status: 404 });
  }

  private async feed(body: string): Promise<Response> {
    const today = new Date().toISOString().slice(0, 10);
    if (today !== this.day) {
      this.day = today;
      this.count = (await this.ctx.storage.get<number>(`count:${today}`)) ?? 0;
    }
    if (this.count >= FEED_DAILY_CAP) return new Response("daily limit", { status: 429 });
    this.count++;
    if (this.count % 100 === 0) await this.ctx.storage.put(`count:${today}`, this.count);
    let status = "";
    try {
      const j = JSON.parse(body) as { v?: unknown; status?: unknown };
      if (j.v !== 1 || typeof j.status !== "string" || !FEED_STATUSES.includes(j.status)) throw new Error("format");
      status = j.status;
    } catch {
      return new Response("bad summary", { status: 400 });
    }
    const now = Date.now();
    if (status === "playing" && now - this.lastAt < FEED_MIN_INTERVAL_MS) {
      // too soon: keep the newest and send it when the second has passed
      this.pending = body;
      if (!(await this.ctx.storage.getAlarm())) await this.ctx.storage.setAlarm(this.lastAt + FEED_MIN_INTERVAL_MS);
      return new Response(null, { status: 202 });
    }
    this.pending = null;
    await this.broadcast(body, status !== "playing");
    return new Response(null, { status: 204 });
  }

  private async broadcast(body: string, persist: boolean) {
    this.latest = body;
    this.lastAt = Date.now();
    for (const ws of this.ctx.getWebSockets()) {
      try { ws.send(body); } catch { /* the device reconnects */ }
    }
    if (persist) await this.ctx.storage.put("latest", body); // only state changes are written
  }

  async alarm() {
    if (this.pending) { const p = this.pending; this.pending = null; await this.broadcast(p, false); }
  }

  async webSocketMessage(ws: WebSocket, message: string | ArrayBuffer) {
    if (message === "ping") ws.send("pong");
  }

  async webSocketClose(ws: WebSocket, code: number) {
    try { ws.close(code, "bye"); } catch { /* already closed */ }
  }
}

async function handleScreen(request: Request, env: Env, url: URL): Promise<Response> {
  if (!env.SCREENS) return jsonError(500, "not-configured", "Servern saknar Bricks-kopplingen");
  if (url.pathname.startsWith("/feed/")) {
    // From Bricks in a browser: no device key, only a registered token
    if (request.method === "OPTIONS") return new Response(null, { status: 204, headers: corsHeaders() });
    if (request.method !== "POST") return new Response(null, { status: 405, headers: corsHeaders() });
    // F-014: at most about 20 requests per 10 s from one address (INFRA, infra Q49 A), checked
    // before the Durable Object so that floods with made-up tokens cost little
    const ip = request.headers.get("CF-Connecting-IP") ?? "";
    if (env.FEED_LIMIT && ip && !(await env.FEED_LIMIT.limit({ key: ip })).success)
      return new Response(null, { status: 429, headers: corsHeaders() });
    const token = decodeURIComponent(url.pathname.slice(6));
    if (!TOKEN_RE.test(token)) return new Response(null, { status: 404, headers: corsHeaders() });
    const len = Number(request.headers.get("Content-Length") ?? "0");
    if (len > FEED_MAX_BYTES) return new Response(null, { status: 413, headers: corsHeaders() });
    const body = await request.text();
    if (body.length > FEED_MAX_BYTES) return new Response(null, { status: 413, headers: corsHeaders() });
    const stub = env.SCREENS.get(env.SCREENS.idFromName(token));
    const res = await stub.fetch("https://screen/feed", { method: "POST", body });
    return new Response(null, { status: res.status, headers: corsHeaders() });
  }
  const denied = await checkDevice(request, env);
  if (denied) return denied;
  if (url.pathname === "/screen/register" && request.method === "POST") {
    let token = "";
    try { token = String(((await request.json()) as { token?: unknown }).token ?? ""); } catch { /* checked below */ }
    if (!TOKEN_RE.test(token)) return jsonError(400, "bad-token", "Ogiltig kopplingsnyckel");
    await env.SCREENS.get(env.SCREENS.idFromName(token)).fetch("https://screen/register", { method: "POST" });
    return new Response(JSON.stringify({ ok: true }), { headers: { "Content-Type": "application/json" } });
  }
  if (url.pathname === "/screen" && request.headers.get("Upgrade") === "websocket") {
    const token = url.searchParams.get("token") ?? "";
    if (!TOKEN_RE.test(token)) return jsonError(400, "bad-token", "Ogiltig kopplingsnyckel");
    return env.SCREENS.get(env.SCREENS.idFromName(token)).fetch("https://screen/connect", request);
  }
  return jsonError(404, "not-found", "Finns inte");
}

export default {
  async fetch(request: Request, env: Env, ctx: ExecutionContext): Promise<Response> {
    const url = new URL(request.url);
    if (url.pathname === "/" && request.method === "GET") {
      const ready = Boolean(env.DEVICE_KEY && env.ANTHROPIC_API_KEY && env.ELEVENLABS_API_KEY);
      return new Response(ready ? "prylen: redo\n" : "prylen: nycklar saknas\n", {
        headers: { "Content-Type": "text/plain; charset=utf-8" },
      });
    }
    if (url.pathname === "/talk" && request.method === "POST") return handleTalk(request, env, ctx);
    if (url.pathname === "/say" && request.method === "POST") return handleSay(request, env);
    if (url.pathname.startsWith("/feed/") || url.pathname.startsWith("/screen")) return handleScreen(request, env, url);
    return jsonError(404, "not-found", "Finns inte");
  },
} satisfies ExportedHandler<Env>;
