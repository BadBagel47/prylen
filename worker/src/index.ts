// prylen Worker: speech in, speech out.
//
// POST /talk  (Authorization: Bearer <DEVICE_KEY>)
//   body:    raw 16 kHz mono 16-bit PCM from the device microphone
//   headers: X-History (optional) = base64(JSON [[user, assistant], ...])
//   reply:   raw 16 kHz mono 16-bit PCM, streamed
//            X-Emotion, X-Transcript, X-Reply (URI-encoded UTF-8)
// Errors are JSON { error, message } with a Swedish message for the screen.
//
// Privacy (D-015): audio and text are never logged or stored here.

import Anthropic from "@anthropic-ai/sdk";

export interface Env {
  ANTHROPIC_API_KEY: string;
  ELEVENLABS_API_KEY: string;
  DEVICE_KEY: string;
  CLAUDE_MODEL: string;
  CLAUDE_EFFORT: string;
  STT_MODEL: string;
  TTS_MODEL: string;
  VOICE_ID: string;
  LANGUAGE: string;
}

const MAX_AUDIO_BYTES = 32000 * 30; // 30 s
const MAX_REPLY_CHARS = 500;
const EMOTIONS = ["neutral", "happy", "sad", "angry", "surprised", "curious", "thinking", "sleepy"] as const;

const REPLY_SCHEMA = {
  type: "object",
  properties: {
    emotion: { type: "string", enum: [...EMOTIONS] },
    reply: { type: "string" },
  },
  required: ["emotion", "reply"],
  additionalProperties: false,
};

function systemPrompt(): string {
  const now = new Date().toLocaleString("sv-SE", { timeZone: "Europe/Stockholm", dateStyle: "full", timeStyle: "short" });
  return [
    "Du är Prylen, en liten vänlig robot med två lysande ögon som bor på en rund pekskärm hemma hos sin ägare.",
    "Allt du skriver läses upp med talsyntes. Svara därför alltid på svenska, kort och naturligt talat: oftast en till tre meningar.",
    "Inga listor, ingen markdown, inga emojis och inga webbadresser. Skriv ut tal och förkortningar så att de låter rätt uppläsda.",
    "Frågan kommer från taligenkänning och kan innehålla felhörda ord; gissa vad som menades och fråga kort om det är oklart.",
    "Välj också en känsla som passar ditt svar; den visas med dina ögon.",
    `Just nu är det ${now} (svensk tid).`,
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

class StepError extends Error {
  constructor(public step: string, public status: number) {
    super(`${step} failed with ${status}`);
  }
}

async function think(env: Env, history: Anthropic.Beta.BetaMessageParam[], question: string) {
  const client = new Anthropic({ apiKey: env.ANTHROPIC_API_KEY });
  const response = await client.beta.messages.create({
    model: env.CLAUDE_MODEL,
    max_tokens: 4096,
    betas: ["server-side-fallback-2026-07-01"],
    fallbacks: "default",
    output_config: {
      effort: env.CLAUDE_EFFORT as "low" | "medium" | "high",
      format: { type: "json_schema", schema: REPLY_SCHEMA },
    },
    system: systemPrompt(),
    messages: [...history, { role: "user", content: question }],
  });
  if (response.stop_reason === "refusal") {
    return { emotion: "sad", reply: "Det kan jag tyvärr inte hjälpa till med." };
  }
  const text = response.content.find((b) => b.type === "text");
  if (!text || text.type !== "text") throw new StepError("claude", 500);
  try {
    const parsed = JSON.parse(text.text) as { emotion?: string; reply?: string };
    const emotion = EMOTIONS.includes(parsed.emotion as (typeof EMOTIONS)[number]) ? parsed.emotion! : "neutral";
    let reply = (parsed.reply ?? "").trim();
    if (reply.length > MAX_REPLY_CHARS) reply = reply.slice(0, MAX_REPLY_CHARS);
    if (!reply) reply = "Hmm, jag kom inte på något att säga.";
    return { emotion, reply };
  } catch {
    throw new StepError("claude", 500);
  }
}

async function speak(env: Env, text: string): Promise<Response> {
  const url = `https://api.elevenlabs.io/v1/text-to-speech/${encodeURIComponent(env.VOICE_ID)}/stream?output_format=pcm_16000`;
  const res = await fetch(url, {
    method: "POST",
    headers: { "xi-api-key": env.ELEVENLABS_API_KEY, "Content-Type": "application/json" },
    body: JSON.stringify({ text, model_id: env.TTS_MODEL, language_code: env.LANGUAGE }),
  });
  if (!res.ok || !res.body) throw new StepError("tts", res.status);
  return res;
}

async function handleTalk(request: Request, env: Env): Promise<Response> {
  if (!env.DEVICE_KEY || !env.ANTHROPIC_API_KEY || !env.ELEVENLABS_API_KEY) {
    return jsonError(500, "not-configured", "Servern saknar nycklar – se HANDOFF i repot");
  }
  const auth = request.headers.get("Authorization") ?? "";
  const given = auth.startsWith("Bearer ") ? auth.slice(7) : "";
  if (!given || !(await keyMatches(given, env.DEVICE_KEY))) {
    return jsonError(401, "unauthorized", "Prylnyckeln stämmer inte med servern");
  }

  const pcm = await request.arrayBuffer();
  if (pcm.byteLength > MAX_AUDIO_BYTES) return jsonError(413, "too-long", "Inspelningen var för lång");
  if (pcm.byteLength < 3200) return jsonError(422, "too-short", "Håll in knappen medan du pratar");

  try {
    const transcript = await transcribe(env, pcm);
    if (!transcript) return jsonError(422, "no-speech", "Jag hörde inget – försök igen");
    const history = parseHistory(request.headers.get("X-History"));
    const { emotion, reply } = await think(env, history, transcript);
    const tts = await speak(env, reply);
    return new Response(tts.body, {
      headers: {
        "Content-Type": "audio/L16;rate=16000;channels=1",
        "X-Emotion": emotion,
        "X-Transcript": encodeURIComponent(transcript.slice(0, 400)),
        "X-Reply": encodeURIComponent(reply),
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

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    const url = new URL(request.url);
    if (url.pathname === "/" && request.method === "GET") {
      const ready = Boolean(env.DEVICE_KEY && env.ANTHROPIC_API_KEY && env.ELEVENLABS_API_KEY);
      return new Response(ready ? "prylen: redo\n" : "prylen: nycklar saknas\n", {
        headers: { "Content-Type": "text/plain; charset=utf-8" },
      });
    }
    if (url.pathname === "/talk" && request.method === "POST") return handleTalk(request, env);
    return jsonError(404, "not-found", "Finns inte");
  },
} satisfies ExportedHandler<Env>;
