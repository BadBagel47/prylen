# Integritet och regler för röstfunktionen (D-015)

Ingen juridisk rådgivning. Officiella källor: [IMY om GDPR](https://www.imy.se/) och [IMY om privatpersoner](https://www.imy.se/privatperson/).

## Vad som skickas vart
| Steg | Tjänst | Vad |
|---|---|---|
| Inspelning | Prylen | Mikrofonen läses bara medan BOOT-knappen (eller skärmen) hålls in. Inget sparas på prylen. |
| Vidarebefordran | Cloudflare (Worker) | Ljudet och de senaste replikerna passerar. Workern loggar och sparar varken ljud eller text. |
| Tal till text | ElevenLabs (Scribe) | Ljudet. ElevenLabs kan spara förfrågningar enligt sina villkor; nolllagring finns bara för företagskunder. |
| Tal till text, jämförelse | Cloudflare Workers AI (Whisper) | Bara när "Jämför tolkning" är på i menyn (F-054): ljudet behandlas också av Cloudflares AI-tjänst (globalt). Inget sparas av Workern. |
| Svar | Anthropic (Claude) | Texten du sa och de senaste replikerna. |
| Webbsökning | Anthropic och dess sökleverantör | Sökfrågor som Claude formulerar utifrån din fråga, när webbsökning är på (F-031). Stängs av i prylens meny. |
| Text till tal | ElevenLabs | Svarstexten. |

Samtalsminnet (högst sex repliker, nollställs efter fem minuters tystnad) finns bara i prylens arbetsminne och försvinner vid omstart.

Förinspelade rader (D-065): Orakelns svar och några fasta systemrader (till exempel "Ingen wifi just nu") läses upp av ElevenLabs en gång med vald röst och sparas som ljud i prylens flashminne. Det är fasta texter i koden, aldrig något du har sagt.

Förbrukningen (F-044): Workern frågar ElevenLabs hur många tecken abonnemanget har använt och räknar ut vad varje Claude-svar kostar. Bara siffrorna skickas till prylen, som sparar månadens summa. Ingen text eller ljud ingår.

## Bedömning
- Privat bruk i det egna hemmet omfattas i regel av GDPR:s undantag för rent privat verksamhet.
- Andra i hemmet och gäster kan komma med på inspelningen. Mikrofonen är bara på när någon håller in knappen, och ögonen visar "lyssnar" under tiden.
- Tredjepartstjänsterna (Cloudflare, ElevenLabs, Anthropic) behandlar ljud och text enligt sina egna villkor. Anthropic och ElevenLabs körs i USA tills vidare (beslut Q11 2026-12-02). En EU-väg utreds i D-017.

## Åtgärder i koden
- Tryck-för-att-prata. Ett senare väckningsord (F-010) körs lokalt på prylen, och ljudet lämnar prylen först efter ordet.
- Workern kräver prylnyckeln och loggar bara felkoder, aldrig innehåll.
- Inga nycklar eller lösenord i repot.

## Beslut för användaren
- Är det okej att ljud och text går via ElevenLabs och Anthropic? (Förutsätts ja i och med beslut Q3/Q4 2026-12-02, men bekräfta gärna.)
- Vill du berätta för andra i hemmet hur prylen fungerar? Rekommendation: ja.

Wifi utan kabel (F-048): prylens tillfälliga nät är skyddat med ett slumpat lösenord som bara visas på prylens skärm. Lösenordet du skriver på mobilsidan går bara till prylen och sparas där, som när wifi ställs in över USB. Nätet stängs när det är klart eller efter fem minuter.

Orakelkulan (F-057): när ett svar läses upp skickas bara svarets fasta text (till exempel "Inte en chans.") via Workern till ElevenLabs. Ingen inspelning och ingen fråga lämnar prylen.

Bricks på prylen (F-014): när Bricks är kopplat skickar Bricks i webbläsaren spelläget (poäng, bitar och spelarnas namn) via Workern till prylen. Workern sparar bara det senaste läget när statusen ändras (till exempel när ett spel är slut), hos Cloudflare, tills nästa spel skriver över det. Inget annat sparas.
