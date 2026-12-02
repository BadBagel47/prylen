# Kom igång med rösten (engångssteg)

Upplägget är beslutat 2026-12-02 (trythis-infra F-015): Cloudflare bygger servern från repot, nycklarna läggs bara på servern i Cloudflare och adressen `prylen.trythis.one` kopplas från trythis-infra. Inga nycklar skrivs i GitHub eller i en chatt.

## 1. Egna nycklar med tak
1. **Anthropic (Claude):**
   1. Skapa en egen workspace som heter `prylen`: https://console.anthropic.com/settings/workspaces
   2. Sätt ett utgiftstak på den workspacen, under dess *Limits*.
   3. Skapa en API-nyckel **i den workspacen**: https://console.anthropic.com/settings/keys
2. **ElevenLabs:** skapa en API-nyckel på https://elevenlabs.io/app/settings/api-keys
   - Behörigheter: bara *Speech to Text* och *Text to Speech*.
   - Sätt ett kredittak på nyckeln.

Låt båda flikarna vara öppna. Nycklarna klistras in i steg 2.

## 2. Servern i Cloudflare
1. Gå till https://dash.cloudflare.com → *Workers & Pages* → *Create* → *Import a repository*. Välj GitHub-repot `BadBagel47/prylen`.
2. Inställningar:
   - Project name: `prylen`
   - Root directory: `worker`
   - Build command: lämna tomt
   - Deploy command: `npx wrangler deploy`
   - API token (under avancerade inställningar): välj den befintliga **shared build token**. Skapa ingen ny.
3. Spara och vänta tills bygget är klart. Servern får ingen workers.dev-adress, det är meningen.
4. Öppna Workern `prylen` → *Settings* → *Variables and secrets*. Lägg till tre av typen **Secret**:
   - `ANTHROPIC_API_KEY` – nyckeln från Anthropic
   - `ELEVENLABS_API_KEY` – nyckeln från ElevenLabs
   - `DEVICE_KEY` – prylnyckeln, se steg 3
5. Säg till i INFRA-sessionen att Workern finns, så kopplar INFRA `prylen.trythis.one`. Kontrollera sedan själv hemifrån att https://prylen.trythis.one/ visar `prylen: redo`. INFRA kan inte kontrollera det, eftersom Sverige-spärren stoppar dess miljö.

## 3. Prylen
På installationssidan https://badbagel47.github.io/prylen/, steg 3:
1. Anslut till prylen.
2. Spara wifi.
3. Skriv in serveradressen `https://prylen.trythis.one` och spara.
4. Tryck *Skapa ny prylnyckel*, kopiera den och lägg in den som `DEVICE_KEY` i Cloudflare (steg 2.4).

## Byta röst eller modell
Standardvärdena står i `worker/wrangler.toml`:
- `VOICE_ID` – röst-id från ElevenLabs. Svenska röster finns i röstbiblioteket; lägg till rösten i *My Voices* först.
- `CLAUDE_MODEL`, `CLAUDE_EFFORT`, `TTS_MODEL`, `STT_MODEL`

Ändra dem helst i repot, via en agent, eftersom nästa bygge skriver över ändringar som görs direkt i Cloudflare. Hemligheterna påverkas inte av byggen.
