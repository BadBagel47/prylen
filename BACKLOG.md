# BACKLOG

IDs: B- bug, F- feature, D- planning/design. Priority: Hög, Medel, Låg.

## Öppna

### F-001 – Firmware-grund (Hög) – Pågår 2026-12-02 (session ccr-bf9e0a06-m6wj7x)
Eget ESP-IDF 5.5-program i `firmware/c6-lcd-1.54/` som återanvänder Waveshares BSP (Apache-2.0, licenstext behålls). Skärm (ST7789, LVGL med delbuffertar), touch, tre knappar, visar namn + version. Partitionstabell för 16 MB med två programplatser (för F-006) och plats för väckningsordsmodell (F-010). Byggs i GitHub Actions vid varje push; färdig fil sparas som byggresultat.
- Beslut 2026-12-02: eget program (Q1).

### F-002 – Installationssida på GitHub Pages (Hög) – bygger på F-001 – Pågår 2026-12-02 (session ccr-bf9e0a06-m6wj7x)
Statisk sida med ESP Web Tools: "Installera" i Chrome på Macen via USB (Web Serial, inga drivrutiner behövs för C6). Publiceras av samma Action som bygger. Kräver engångsåtgärden "GitHub Pages: källa GitHub Actions". Följer WEB.md-grunderna.

### F-003 – Spara och återställa fabriksprogrammet (Hög) – Pågår 2026-12-02 (session ccr-bf9e0a06-m6wj7x)
På installationssidan: (a) "Säkerhetskopiera" läser hela minnet (16 MB) från prylen och sparar filen på Macen – stannar där, kan innehålla wifi-lösenordet från fabrikstestet, läggs aldrig i repot; (b) "Återställ fabriksprogram" skriver Waveshares officiella fil (`ESP32-C6-Touch-LCD-1.54_FactoryOnly_20260529.bin`, fäst vid en viss version). Ska köras innan första egna installation.

### F-004 – Inställningar via USB (Hög) – bygger på F-001, F-002 – Pågår 2026-12-02 (session ccr-bf9e0a06-m6wj7x)
Wifi (Improv-protokollet, stöds av ESP Web Tools direkt efter installation) och senare prylnyckel till mellanservern, via sidan över USB. Värdena går bara mellan Chrome och prylen, sparas krypterat i prylens minne (NVS), aldrig i repot eller på nätet.

### F-005 – Ljudtest: mikrofon och högtalare (Hög) – bygger på F-001 – Pågår 2026-12-02 (session ccr-bf9e0a06-m6wj7x)
ES7210 + ES8311 på samma I2S-buss, 16 kHz. Testläge: nivåmätare på skärmen när man pratar; håll knapp = spela in ~3 s till flash, släpp = spela upp. Ett testljud vid start. Bekräftar den otestade ljuddelen innan röstkedjan byggs.

### F-006 – Trådlösa uppdateringar (OTA) (Medel) – bygger på F-001, F-002, F-004 – Pågår 2026-12-02 (session ccr-bf9e0a06-m6wj7x)
Prylen kollar en versionsfil på GitHub Pages, laddar ner ny version till den lediga programplatsen och startar om; startar den inte rätt går den tillbaka till förra versionen. Knapptryck eller meny för "Sök uppdatering".

### F-007 – Mellanserver: Cloudflare Worker (Hög) – Pågår 2026-12-02 (session ccr-bf9e0a06-m6wj7x)
`worker/` (TypeScript). Uppdateras från GitHub via Cloudflare Workers Builds. API-nycklar som Cloudflare-hemligheter. Kräver prylnyckel i varje anrop så ingen annan kan använda den. Svarslängd och antal anrop begränsas. Talar ett enkelt WebSocket-protokoll med prylen: rått 16 kHz-ljud in, ljud tillbaka – ingen omkodning i Workern (sparar CPU-tid) och ingen Opus-avkodning på prylen.
- Beslut 2026-12-02: ElevenLabs för tal (Q3), Claude Opus 5.5 på låg nivå (Q4).

### F-008 – Röstkedja: håll in knappen och prata (Hög) – bygger på F-005, F-007 – Pågår 2026-12-02 (session ccr-bf9e0a06-m6wj7x)
Håll knapp → ljud strömmas till Workern medan du pratar → tal-till-text (svenska) → Claude (kort, talvänligt svar på svenska) → text-till-tal strömmas tillbaka och spelas upp direkt. Skärmen visar lyssnar/tänker/pratar. Samtalet minns de senaste replikerna en stund. Minnesbudget: en TLS-anslutning åt gången, ljud i små ringbuffertar.

### D-015 – Integritet och regler för röstfunktionen (Medel) – före F-008 – Pågår 2026-12-02 (session ccr-bf9e0a06-m6wj7x)
Röstinspelningar skickas till Cloudflare, taltjänsten och Anthropic. Privat bruk i hemmet omfattas i regel av GDPR:s undantag för privat verksamhet, men andra i hemmet eller gäster kan spelas in. Åtgärder att föreslå: mikrofonen aktiv bara när knappen hålls (och senare lokalt väckningsord), tydlig indikering på skärmen, välja tjänsteinställningar utan lagring/träning där det går, inga loggar av ljud i Workern. Ingen juridisk rådgivning – hänvisa till IMY vid behov. Användaren beslutar.

### F-009 – Animerat ansikte med känslor (Medel) – bygger på F-001 – Pågår 2026-12-02 (session ccr-bf9e0a06-m6wj7x)
Enkel, egen robotfigur: lysande ögon på svart bakgrund som blinkar, tittar, ändrar form efter känsla (glad, nyfiken, tänker, ledsen, förvånad, sover). Ritas med vektorformer i LVGL (inga stora bilder i minnet). Kopplas till röstkedjan: Claude anger en känsla per svar. Rörelsesensorn kan ge reaktioner (skaka, luta).
- Se D-016 (originaldesign).

### D-016 – Ansiktets design: egen originalfigur (Medel) – före F-009 – Pågår 2026-12-02 (session ccr-bf9e0a06-m6wj7x)
EVE i WALL-E är en skyddad figur (Disney/Pixar). Ansiktet görs som en egen originaldesign i samma minimalistiska anda (t.ex. två lysande ögonformer), inte en kopia av EVE:s ögon, namn eller utseende. Ta fram 2–3 skisser som användaren väljer bland.

### F-010 – Lokalt väckningsord (Låg) – bygger på F-008
ESP-SR WakeNet9s (eller nyare WakeNet10s) körs på C6 utan PSRAM. Färdiga ord är engelska/kinesiska ("Hi ESP", "Hi Jason", kinesiska fraser); inget svenskt ord finns färdigt – eget ord kräver Espressifs träningstjänst. Ljudet lämnar prylen först efter väckningsordet. Minnet delas med wifi + TLS; mäts noga.
- Fråga (sparas): vilket väckningsord?

### F-012 – Batterinivå och skärmsläckning (Låg) – bygger på F-001 – Pågår 2026-12-02 (session ccr-bf9e0a06-m6wj7x)
Visa batterinivå, släck skärmen efter en stund, väck med knapp/rörelse.

## Parkerat

### F-011 – Styra Hue-lampor (Parkerad 2026-12-02 – användaren: "vi skippar hue så länge")
Prylen parar sig själv med Hue-bryggan (du trycker på bryggans knapp), nyckeln stannar på prylen. Claude kan tända/släcka/dimma via röst. Kanske användarens mål 3 – fråga ställd 2026-12-02.

### F-013 – ESP-Mosaico (ESP32-S31) (Parkerad – väntar på hårdvara)
Egen mapp i repot. Planeras när kortet har kommit.

### F-014 – Bricks på prylen (Parkerad – idé för senare)
Visa nästa och hållen bit från Bricks i 1 Player på prylen. Kräver samordning med Bricks-repot.

## Klart

(inget ännu)

## Proposed runs

Ögonblicksbild 2026-12-02 – bygg alltid ett eget förslag från backloggen.

Körs nu: A–F (godkänt med rekommendationer 2026-12-02).

- **G** – stark modell, hög nivå – Väckningsord – bygger på F-008 – väntar på svar (vilket ord)
  - F-010
- Parkerat: F-011 (Hue), F-013 (ESP-Mosaico), F-014 (Bricks)
