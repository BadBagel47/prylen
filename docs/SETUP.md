# Kom igång med rösten (engångssteg)

> **Obs 2026-12-02:** nycklar och Cloudflare sköts centralt via INFRA. Följ inte steg 1–2 nedan förrän de är anpassade efter INFRA:s upplägg.

Det här görs en gång. Inga nycklar skrivs i chatten eller i repot.

## 1. Nycklar från tjänsterna
1. **Anthropic (Claude):** skapa en API-nyckel på https://console.anthropic.com/settings/keys. Sätt gärna ett utgiftstak under *Limits* (https://console.anthropic.com/settings/limits).
2. **ElevenLabs:** skapa en API-nyckel på https://elevenlabs.io/app/settings/api-keys. Ge den bara behörigheterna *Speech to Text* och *Text to Speech*. Sätt gärna en kreditgräns på nyckeln.

## 2. Cloudflare Worker från GitHub
1. Logga in på https://dash.cloudflare.com (gratiskonto räcker att börja med).
2. Gå till *Workers & Pages* → *Create* → *Import a repository* (Workers Builds) och koppla GitHub-repot `BadBagel47/prylen`.
3. Inställningar:
   - Project name: `prylen` (måste matcha `name` i `worker/wrangler.toml`)
   - Root directory: `worker`
   - Build command: lämna tomt
   - Deploy command: `npx wrangler deploy`
4. Spara och vänta tills första bygget är klart. Adressen blir ungefär `https://prylen.<ditt-konto>.workers.dev`.
5. Öppna Workern → *Settings* → *Variables and Secrets* → lägg till tre **Secret**:
   - `ANTHROPIC_API_KEY` – nyckeln från Anthropic
   - `ELEVENLABS_API_KEY` – nyckeln från ElevenLabs
   - `DEVICE_KEY` – prylnyckeln du skapar på installationssidan (steg 3 där)
6. Öppna Worker-adressen i webbläsaren. Den ska visa `prylen: redo`.

## 3. Prylen
På installationssidan (https://badbagel47.github.io/prylen/), steg 3: anslut, spara wifi, klistra in Worker-adressen under *Server*, skapa prylnyckeln och kopiera den till Cloudflare (`DEVICE_KEY`).

## Byta röst eller modell
I Cloudflare under *Variables and Secrets* (vanliga variabler, inte hemligheter):
- `VOICE_ID` – röst-id från ElevenLabs. Svenska röster finns i röstbiblioteket; lägg till rösten i *My Voices* först.
- `CLAUDE_MODEL`, `CLAUDE_EFFORT`, `TTS_MODEL`, `STT_MODEL` – standardvärden står i `worker/wrangler.toml`.

Obs: ändringar i `wrangler.toml` som pushas till GitHub skriver över variabler som ändrats i Cloudflare. Hemligheterna påverkas inte.
