# BACKLOG

IDs: B- bug, F- feature, D- planning/design. Priority: Hög, Medel, Låg.

## Öppna

### B-072 – "Claude svarade inte (fel 400)" ofta (Hög) – klar 2026-12-19, väntar på provning
Ägaren 2026-12-19: "Sedan dess får jag väldigt många Claude svarade inte (fel 400)" (efter första påminnelsen, B-071).
Orsak (läst i koden, stämmer med Anthropics dokumentation för Claude Opus 5.5): när ett svar behöver en andra omgång (Claude använder ett verktyg, till exempel påminnelser, eller pausar en webbsökning) bygger servern om systemtexten. Den innehåller klockslaget och påminnelselistan, som kan ha ändrats. Claude Opus 5.5 binder sitt tänkande till exakt den systemtext som gällde, och en ändrad systemtext mitt i ett svar ger fel 400 ("thinking-blocket hör till ett annat samtal"). Samma ombyggnad är orsaken till B-071.
Förslag: systemtexten byggs en gång per fråga och används oförändrad i alla omgångar; verktygets svar säger tydligt att den nya påminnelsen nu finns; om ett sådant 400-fel ändå kommer försöker servern en gång till utan de gamla tankeblocken; felets text loggas så att det syns vad som hände. Test med påhittade Claude-svar.
- Klar 2026-12-19 (gäller även B-071): systemtexten byggs en gång per fråga; verktygets svar säger att påminnelsen är ny och att listan i systemtexten visar läget före frågan; nummer vid borttagning gäller den listan; samma påminnelse läggs inte två gånger; kommer ändå ett 400-fel om tankeblock försöker servern en gång till utan dem; felets text loggas. Testat med påhittade Claude-svar (även ett påhittat 400-fel). Bara servern ändrades. Inte provat på riktigt än.

### B-071 – Ny påminnelse tas bort som "dubblett" (Hög) – klar 2026-12-19, väntar på provning
Ägaren 2026-12-19: "Jag provade att lägga till en påminnelse för första gången. Då sa prylen att det redan fanns en påminnelse den tiden och att den tog bort dubbletten."
Orsak (läst i koden): när Claude har satt påminnelsen frågar servern Claude igen med verktygets svar, men bygger då om systemtexten med listan där den nya påminnelsen redan finns. Claude tror då att den fanns sedan tidigare, kallar den en dubblett och tar bort den. Påminnelsen är alltså troligen borta på prylen.
Förslag: systemtexten byggs en gång per samtal (listan som den var när frågan ställdes), och verktygets svar säger tydligt att den nya påminnelsen nu finns. Ett test med ett påhittat Claude-svar som visar att inget tas bort.

### F-070 – Längre batteritid (Medel) – steg 1 klar 2026-12-19, väntar på mätning; steg 2 förslag
Ägaren 2026-12-19: "Finns det fler saker vi kan optimera? Tänker för batteri."
Nuläge (läst i koden): processorn går alltid på full takt (160 MHz) och sover aldrig mellan uppgifterna (strömsparläget är avstängt); wifi använder lätt strömsparläge; skärmen dämpas efter 1 minut och släcks efter 3, men skärmpanelen själv är påslagen och ritningen tickar vidare; mikrofon- och högtalarkretsarna är alltid påslagna (bara volymen sänks); rörelsesensorn läses 10 gånger i sekunden hela tiden. Om prylen visar redan förbrukning per timme, så vinsten kan mätas före och efter.
Förslag, i två steg:
1. Snabba och säkra: skärmpanelen sover när skärmen är släckt; ritning och 10-gångers-uppdateringen vilar när skärmen är släckt; mikrofonkretsen stängs av när ingen lyssnar och högtalarkretsen när inget spelas; rörelsesensorn läses glesare när ingen app behöver skakning; kortare tid till dämpning och släckning när prylen går på batteri (val i menyn). Mät före och efter i Om prylen.
2. Strömsparläge för processorn: lägre takt när det är lugnt och lätt sömn mellan uppgifterna med wifi uppe. Störst vinst med släckt skärm, men mer att pröva: knappar, pekskärm och USB-kabeln måste fortfarande fungera direkt.
Fråga (Q34): står prylen mest i laddaren eller går den mest på batteri? Ägaren valde steg 1 utan att svara 2026-12-19.
- Steg 1 klart 2026-12-19: när skärmen är släckt sover skärmpanelen, ingenting ritas, uppdateringen och ansiktet tickar två gånger i sekunden i stället för 10–30, och rörelsesensorn läses en gång i sekunden. Högtalarförstärkaren är avstängd när inget spelas (slås av 0,3 s efter sista ljudet) och mikrofonkretsen sover utom när prylen lyssnar eller ljudtestet körs. Nytt val under Skärm: "Spara batteri" (på som standard): på batteri dämpas skärmen efter 30 s och släcks efter 90 s (i laddaren som förut, 1 och 3 minuter). Inte provat på hårdvaran; vinsten är inte mätt.
- Ägaren mäter: Om prylen visar förbrukning per timme på batteri. Jämför med före uppdateringen; säg till om ljud klickar, om första ordet försvinner eller om skärmen vaknar långsamt.

### B-069 – Robotrösten (vocodern) är svår att förstå i prylen (Hög) – klar 2026-12-19, provad av ägaren
Ägaren 2026-12-19, efter 0.1.37: "Det är väldigt svårt att förstå vad den säger. Provet på webbsidan var betydligt tydligare."
Utredning 2026-12-19: mätt med ett standardmått för taltydlighet (STOI, 0–1) räknar prylens vocoder lika som provet C (0,70 mot 0,71), även med en simulerad liten högtalare. Skillnaden ligger troligen i prylen: (1) mycket av vocoderns energi ligger i djupa toner (110 Hz och övertoner) som den lilla högtalaren inte kan spela och som kan få den att förvränga; (2) ljudnivån in i effekten kan vara högre än i provet, så att toppar trycks ihop; (3) processorn kanske inte hinner (beräknat cirka en femtedel, inte mätt).
Förslag: band 200–7 000 Hz (16 band, lättare för processorn), snabbare följsamhet (100 Hz), brus i stället för surr i banden över 2,5 kHz (s, f, t), automatisk nivå i stället för fast förstärkning, och en rad i Om prylen som visar hur mycket av processorn robotrösten tar. Mätt: 0,76 (C3). Med en fjärdedel av den vanliga rösten under: 0,89 (C4). Prov C3 och C4 ligger på röstsidan.
Fråga (Q33): C3 (ren robot) eller C4 (lite röst under, tydligare)?
Ägaren 2026-12-19 (svar på Q33): "C är bäst ändå. Vad kan det vara för fel? Det låter inte som att det är ett problem med högtalaren. Ljudet i sig är tydligt." C3/C4 väljs bort; C behålls.
Trolig orsak efter svaret: processorn hinner inte. Ljudet är rent men orden går sönder, vilket stämmer med att uppspelningen får små luckor när effekten inte blir klar i tid (ljudkretsen spelar tystnad när den inte får nytt ljud). Effekten räknar med 64-bitars multiplikationer i 40 filter per ljudsampel (cirka 94 instruktioner per band och sampel), och samtidigt ritar prylen ansiktet och tar emot svaret krypterat.
Förslag: samma ljud som C men mycket billigare: (1) filtren räknas med en enda 32-bitars "hög multiplikation" i stället för 64-bitars, (2) bärtonen är densamma hela tiden, så dess 20 filtrerade band räknas en gång vid start och spelas ur en tabell (cirka 6 kB), (3) en rad i Om prylen visar hur stor del av processorn robotrösten tog i senaste svaret, så att det går att se på prylen. Mål: under en tiondel av processorn.
- Klar 2026-12-19: bärtonens 20 band kommer ur en tabell gjord med exakt labbets filter (scripts/gen_vocoder_table.py), och rösten filtreras med 32-bitars höga multiplikationer: 39 i stället för 74 instruktioner per band och sampel, 6 i stället för 16 multiplikationer, ungefär halva processorbelastningen (beräknat cirka 8–10 %). Samma klangbild som C; tydlighetsmåttet blev 0,78 (C: 0,71). Om prylen visar för senaste svaret: antal luckor och hur långa, hur stor del av processorn robotrösten tog, nivån in och om toppar dämpades. Provet C2 på röstsidan är uppdaterat. Inte provat på hårdvaran.
- Ägaren provar: ett svar med robotrösten, sedan Om prylen och läser raden "Senaste svar: … luckor …". Luckor eller hög nivå in visar vad som är kvar.
- Provat på hårdvaran 2026-12-19 (0.1.39), ägaren: "Nu funkar det bättre!" Det talar för att processorn inte hann med den första versionen. Mätraden i Om prylen finns kvar om det behövs.

### F-068 – Bricks-skärmen: färger, luft och långa poäng (Medel) – klar 2026-12-19
Bricks-sessionen 2026-12-19 (med ägarens ja, efter ägarens foto av 1 Player-skärmen):
1. Färger: bitarna på prylen har en enda färg, medan spelet använder spelarens färgval (Retro, Tones eller Vivid; Retro och Tones byter med nivån). Bricks skickar nu (Bricks 6c09b91) ett valfritt fält "colors" med varje bits färger: {"T": {"fill": "#F4F1EA", "ring": "#3C7BF0"}, "J": {"fill": "#3C7BF0"}, …}; "ring" bara där spelet ritar en ljus bit med färgad kant (Retro: T, O och I). I match får spelarna ett valfritt "color" (#RRGGBB). Formatet är fortfarande v1 och under 1 kB; äldre lägen utan fälten ska se ut som i dag.
2. Luft: på 1 Player-skärmen ligger den stora poängen för tätt mot bitarna ovanför (ägaren: "Poängen ligger lite väl tajt mot objekten ovan").
3. Långa poäng: sex siffror eller fler hoppar direkt från den stora klocksiffran till 22 px; en mellanstorlek för sex och sju siffror och tunt mellanrum som tusentalsavgränsare ("12 480", som i spelet). I match kan ett långt namn och en lång poäng krocka; namnet kortas eller poängen krymps.
Förslag: allt tre på prylen (bricks_ui.c och bricks.c), provas i simulatorn med Bricks exempeldata.
- Klar 2026-12-19: bitarna ritas i spelets färger när de skickas (med färgad kant där spelet har det), annars som förut. Spelarna i match får en liten ruta i sin färg. Bitrutorna är lite lägre så att poängen får luft. Upp till fyra siffror visas stort, fem till sju siffror en storlek mindre med tunna mellanrum ("12 480"), fler som text. I match ritas poängen först och namnet kortas med "…" om det inte får plats. Provat i simulatorn, inte på hårdvaran.

### B-067 – Skärmen slocknar mitt i ett Bricks-spel (Hög) – klar 2026-12-19
Ägaren 2026-12-19: "Skärmen slocknar automatiskt när prylen är inkopplad. När denna app visar ett pågående spel så ska prylen inte somna. Den får somna efter normal tid om man pausar spelet."
Orsak (läst i koden): dämpningen räknar bara tryck på prylen; spellägen från Bricks räknas inte som aktivitet, så skärmen dämpas efter en minut och släcks efter tre.
Förslag: varje spelläge med status nedräkning eller spelar räknas som aktivitet (väcker också skärmen om den är släckt). Pausat, slut eller lämnat räknas inte, så då dämpas och släcks skärmen efter vanlig tid räknat från senaste spelläget.
- Klar 2026-12-19: varje spelläge med nedräkning eller pågående spel räknas som aktivitet medan Bricks-skärmen visas (väcker också en släckt skärm). Inte provat på hårdvaran än.

### B-066 – Matchen visas inte medan "Koppla Bricks" är öppen (Hög) – klar 2026-12-19
Ägaren 2026-12-19: "Jag trodde att bricks-kopplingen skulle ligga på skärmen. Har inte provat något annat." Bricks visade "Last summary: delivered", men prylen visade inget.
Trolig orsak (läst i koden, inte bekräftad på prylen): bricks_can_take_over i ui.c släpper bara fram matchen från ansiktet, Klockan och Orakel, inte från kopplingsskärmen med QR-koden, och skärmen säger inte att man ska trycka på Klar.
Förslag: matchen tar över även från "Koppla Bricks", och texten under QR-koden säger att matchen visas här när spelet startar.
- Ägaren provar först: Klar på kopplingsskärmen, sedan ett nytt spel i 1 Player. Visas inget då finns ett annat fel också (anslutningen mellan servern och prylen).
- Bekräftat 2026-12-19 (ägaren via Bricks-sessionen): från ansiktet eller Klocka visas spelet. Anslutningen fungerar; kvar är bara att matchen också tar över från kopplingsskärmen.
- Fråga (Q31): ska matchen även ta över när den vanliga menyn är öppen? Rekommendation: nej, så att den inte avbryter mitt i en inställning. Ägaren valde körningen utan att svara 2026-12-19; rekommendationen gäller tills vidare.
- Klar 2026-12-19: spelet tar nu över även från kopplingsskärmen (inte från menyn), och texten under QR-koden säger "Skanna med mobilen. Spelet visas här när du spelar." Inte provat på hårdvaran än.

### D-065 – Designlyft: göra prylen "top tier" (Medel) – alla punkter klara 2026-12-19
Ägarens fråga 2026-12-09. Oberoende granskning (Fable) plus egen bedömning, rangordnade efter effekt mot insats:
1. Väntan ska kännas levande: strömmande svar (F-052), ett mjukt "uppfattat"-ljud när knappen släpps, BOOT ska kunna avbryta medan prylen tänker, fel ska visas direkt (inte först när knappen släpps), och återanvänd anslutningen så att varje samtal inte börjar med en ny krypterad uppkoppling.
2. Tydligare lyssna och tänka i ögonansiktena: idag blir ögonen bara lite större när prylen lyssnar och stirrar stilla när den tänker. Förslag: en nivåring eller stapel under ögonen när den lyssnar och en tänkande rörelse.
3. Ny meny: indelad i Ljud, Ansikte, Skärm, Appar, Wifi och Om prylen (felsökningsrader sist), en snabbpanel med ett svep nedåt för volym, ljusstyrka och text, och en ansiktsväljare som visar ansiktet medan man bläddrar.
4. Svarstexten som en riktig undertext: ljusare, två–tre rader under ansiktet (som flyttar upp), fel i en egen färg, tips dämpade.
5. Förinspelade röstrader i prylen: Orakelns svar, fel och batterivarningar spelas direkt, utan nät och utan kostnad.
6. Personligheten: Claude får veta hur prylen ser ut och fungerar (knappar, appar, meny) så att den kan svara på "hur höjer jag volymen?"; exempelrepliker så att ironin inte kommer i varje svar.
7. En egen familj av ljudsignaler (två toner med mjuk avklingning) för lyssna, uppfattat, fel, wifi och volym, i stället för enkla pip.
8. Mjukare rörelser: ögon med lite överslag och små ögonrörelser, dubbelblink ibland, och ljusstyrkan tonar i stället för att hoppa.
9. En sammanhållen stil: accentfärgen följer valt ansikte i meny, klocka och Orakel, samma övergång överallt, och små prickar som visar vilken app man är i.
10. Introduktion första gången: fyra korta steg om BOOT, svep, svep uppåt och PLUS; idag syns bara "Håll in BOOT och prata".
11. Prestanda: ljudansiktena slutar rita när skärmen är släckt, enklare matte, och en rad i menyn som visar bildfrekvensen.
12. Installationssidan som en guidad checklista med bild på prylen, bockar per steg, svenska texter i dialogerna, begripliga felmeddelanden och ett sista "prova prylen"-steg.
13. Mobilsidan för wifi: visa lösenord, och sidan uppdateras själv med resultatet.
14. Struktur: dela upp skärmkoden per skärm med en gemensam stil innan fler appar läggs till.

- Klart 2026-12-19 (punkt 1, 2, 7): mjuka ljudsignaler (lyssnar, uppfattat, fel, wifi, volym, Orakel, batteri), BOOT avbryter även medan prylen tänker, felet visas direkt om servern inte nås, nivåmätare under ögonen när prylen lyssnar, cirklande blick och tre pulserande prickar när den tänker, strömmande svar (F-052). Återanvänd uppkoppling (snabbare start) gjordes inte. Inte provat på hårdvaran än.
- Klart 2026-12-19 (punkt 3, 9): menyn är ett nav med avsnitten Ljud, Röst och samtal, Ansikte och text, Skärm, Appar, Wifi och Om prylen (felsökningsinfo sist); avsnitten byggs när de öppnas. Svep nedåt öppnar Snabbval med reglage för volym och ljusstyrka och textknapp. "Välj ansikte" visar det riktiga ansiktet med pilar (eller svep) och Klar. Accentfärgen i menyer, klocka och prickar följer valt ansikte, och små prickar överst visar vilken app man bytt till. Inte provat på hårdvaran än.
- Klart 2026-12-19 (punkt 4, 5): svarstexten är en undertext på högst tre rader längst ned, på en mörk halvgenomskinlig platta så att den syns över ljudansiktena; svar i ljus text, fel och varningar i gult, tipset "Håll in BOOT och prata" dämpat utan platta. Långa svar rullar en rad i taget i takt med uppläsningen; hela svaret finns under Senaste svar. Ansiktet flyttas inte upp (plattan ligger över nederkanten i stället). Förinspelade röstrader: Orakelns 20 svar och fem systemrader (servern nås inte, ingen wifi, håll in knappen, batteriet snart slut, batteriet tomt) läses in en gång med vald röst när prylen är ledig och sparas i flashminnet; de spelas sedan direkt och utan wifi. Byts röst läses de in på nytt. Nedladdningen viker undan direkt för ett samtal (en krypterad anslutning åt gången). Inte provat på hårdvaran än.
- Klart 2026-12-19 (punkt 8, 10, 11): ögonen rör sig med en fjäder (litet överslag i stället för att krypa till stopp), gör små ögonrörelser när blicken vilar och blinkar ibland två gånger. Ljusstyrkan tonar: snabbt upp vid väckning, mjukt ned vid dämpning. Introduktion i fyra steg (BOOT, svep åt sidan, svep upp och ned, PLUS) visas en gång av sig själv när wifi fungerar, och kan visas igen under Om prylen. Ansiktena ritar inget när skärmen är släckt, ljudansiktena räknar med en snabb sinustabell i stället för långsam matte, och Om prylen visar ansiktets bildfrekvens och ritningstid per bild. Inte provat på hårdvaran än; hastighetsvinsten är inte mätt på prylen.
- Klart 2026-12-19 (punkt 6, 12, 13): Claude får en beskrivning av prylen (knappar, svep, appar, menyns avsnitt, påminnelser, skärmens dämpning) och några exempelsvar som visar att de flesta svar är raka och ironin bara kommer ibland. Installationssidan har en bild på prylen, en checklista med bockar för fem steg (säkerhetskopia, installera, wifi, server och nyckel, prova prylen), en ordlista för de engelska rutorna (själva rutorna kommer från ett färdigt verktyg och går inte att översätta), begripligare felmeddelanden och ett sista steg där prylen själv kontrollerar att den når servern och att nyckeln stämmer (kostar inget). Mobilsidan för wifi kan visa lösenordet och visar resultatet av anslutningen av sig själv. Inte provat på hårdvaran än.
- Klart 2026-12-19 (punkt 14): skärmkoden är uppdelad i en fil per skärm (klocka, Orakel, senaste svar, wifi, Bricks, introduktion, meny) plus en gemensam stilfil och en kärna; koden är rad för rad oförändrad, bara flyttad. Inget ska märkas på prylen.
### F-055 – Robotröst med riktiga effekter (Medel) – klar 2026-12-19 (vocoder C), provad av ägaren
Ägaren 2026-12-04: vill ha en röst med mer effekter, som robot eller liknande. Robotfiltret vi byggde (F-030) är inte på den nivån. Tidigare försök att designa en robotröst direkt i ElevenLabs gav mänskliga röster (F-029).
Förslag: ett "röstlabb" i två steg. (1) Samma mening läses upp med prylens röst och bearbetas på datorn med flera effekter: vocoder (stämman spelas av en syntetisk ton, som klassiska robotar), ringmodulator (metalliskt, burkigt), plattad tonhöjd med metallisk klang (kall dator), bitkross (gammal dator), samt nuvarande filter som jämförelse. Ägaren lyssnar på en sida och väljer. (2) Den valda effekten byggs in i prylen. Effekten körs på prylen, eftersom Cloudflares gratisplan bara ger 10 ms processortid per anrop. Prylens chip saknar flyttalsenhet, så effekten skrivs med heltalsräkning; en vocoder med cirka 16 band bör rymmas.
Kostnad: några få ElevenLabs-uppläsningar för proven.
Beslut 2026-12-04 (Q23): gör några olika förslag; effekterna ovan verkar bra.
Steg 1 klart 2026-12-04: åtta ljudprov (A original, B nuvarande filter, C vocoder, D vocoder med röst, E ringmodulator, F metallisk dator, G gammal dator, H robot med tydlighet) ligger som filer i sessionen (mappen rostlabb, ingår inte i repot). Appen kunde inte öppna filerna; ägaren valde 2026-12-04 att lägga lyssningssidan på installationssidans webbplats under en olänkad adress (rostlabb-k7q3), som tas bort efter valet. Sidan: https://badbagel47.github.io/prylen/rostlabb-k7q3/ Ägaren 2026-12-04: ingen brådska att ta bort sidan (inget hemligt); funderar på vilka effekter vi kör med. Väntar på ägarens val.
Beslut 2026-12-19 (ägaren): "Jag gillar röst C bäst, men det fanns fler coola effekter. Vi kör dock på C, men sparar röstsidan." Effekten C (vocoder) byggs in; röstlabbets sida ligger kvar.
Recept för C (från röstlabbets skript): 20 band, geometriskt fördelade mellan 110 och 6 500 Hz, bandpassfilter av andra ordningen; bandets styrka = lågpassfiltrerat (45 Hz, andra ordningen) belopp av rösten i bandet; bärvåg = sågtand på 110 Hz plus 6 % brus; utsignalen = summan av bärvågen filtrerad i varje band gånger bandets styrka.
Beslut 2026-12-19 (ägaren): "Ersätt den inbyggda robotrösten med C." Robotfiltret (lätt/stark) ersätts av vocodern; i menyn blir det robotröst av eller på.
Förslag steg 2: vocodern skrivs med heltalsräkning i prylens uppspelning (som robotfiltret, F-030) och blir ett nytt val i menyn ("Robotröst: av / lätt / stark / vocoder"); antalet band sänks till 16 om processorn inte hinner. Förinspelade rader (D-065 punkt 5) får effekten vid uppspelning, så de behöver inte spelas in igen. Mäts på prylen innan det sätts som standard.
- Klar 2026-12-19: vocodern (20 band, heltalsräkning) ersätter robotfiltret. Menyn har "Robotröst: på/av" under Röst och samtal; den som hade lätt eller stark får vocodern, standard är på som förut. Gäller svar, Orakel och förinspelade rader. Provad på datorn med röstlabbets mening: klangen ligger inom några dB från C i nästan alla frekvensband och ljudstyrkan är densamma. Ett prov av prylens version ligger på röstsidan som C2. Beräknad belastning cirka en femtedel av processorn medan prylen pratar; inte mätt på prylen. Hackar ljudet går antalet band att sänka till 16.

## Parkerat

### F-036 – Timer-app (Låg) – idé, ingår nu i F-053
Ägaren 2026-12-03: kanske senare. Äggklocka med pling, ställs med tryck eller med rösten. Bygger på D-035.

### F-032 – Visa pågående Claude-sessioner på prylen (Parkerad 2026-12-03 – ägaren: en fundering, inget nu)
Idé: prylen visar vilka av ägarens Claude Code-sessioner som arbetar, väntar på svar eller är klara. Möjliga vägar: (1) via GitHub (byggen och ändringar i repona, en nyckel som bara får läsa), (2) sessionerna rapporterar själva en statusrad till prylens server. Det kräver en ändring i agentreglerna och samordning med INFRA om nyckeln.

### D-017 – EU-väg för röstkedjan (Parkerad 2026-12-03 – ägaren: pausa)
Från trythis-infra, ägarens beslut Q11 2026-12-02: prylen kör med Anthropic och ElevenLabs i USA tills vidare, men EU föredras. Ta fram ett förslag på en EU-väg, till exempel Claude via Google Vertex AI eller Amazon Bedrock med EU-region, och en europeisk tjänst för tal till text och text till tal. Förslaget ska visa vad som krävs: konton, kodändringar i Workern och kostnad. Ingen brådska.

### F-010 – Lokalt väckningsord (Parkerad 2026-12-03 – ägaren: vi kör utan väckningsord tills vidare)
ESP-SR WakeNet9s (eller nyare WakeNet10s) körs på C6 utan PSRAM. Färdiga ord är engelska/kinesiska ("Hi ESP", "Hi Jason", kinesiska fraser); inget svenskt ord finns färdigt – eget ord kräver Espressifs träningstjänst. Ljudet lämnar prylen först efter väckningsordet. Minnet delas med wifi + TLS; mäts noga.
- Fråga (sparas): vilket väckningsord? Ägaren 2026-12-02: ett ord som Espressif tränar kan vi inte göra själva. Alternativ att utreda: ett färdigt engelskt ord, eller ett öppet system där vi tränar ett svenskt ord själva (troligen för tungt för C6, kanske möjligt på ESP-Mosaico).
- Underlag 2026-12-03 (på ägarens begäran, Q2):
  1. Färdigt ord från Espressif (WakeNet9s eller 10s, till exempel "Hi ESP"). Gratis och officiellt stöd på C6. Mikrofonen och processorn arbetar hela tiden, vilket kostar minne och batteri. Engelskt ord.
  2. Eget ord via Espressif. Pris bara via säljavdelningen, en tredje part tar cirka 1 000 dollar per modell. Två till tre veckor. Oklart om C6 stöds.
  3. Eget ord med öppna microWakeWord. Gratis att träna (cirka 20 minuter i Colab, syntetiska röster från Piper). Ett svenskt ord som "Hej Prylen" går att prova, men engelskt klingande fraser fungerar bättre. Byggt för ESP32-S3, så stöd på C6 är oprövat och kräver portering. Passar troligen bättre på ESP-Mosaico (F-013).
  4. Inget väckningsord: starta lyssnandet med en rörelse, till exempel att lyfta prylen eller knacka två gånger, med rörelsesensorn. Gratis, mikrofonen är av tills du startar och det drar inget extra batteri.
  Rekommendation: 4 nu på C6, och 3 när ESP-Mosaico finns. Ägaren 2026-12-03: inget väckningsord tills vidare.

### F-018 – Ljudeffekter: "gör ett åskmuller" (Parkerad 2026-12-02 – ägaren: avvakta med ljudeffekter och musik)
Från trythis-infra på ägarens begäran 2026-12-02. Ägaren säger till exempel "gör ett åskmuller", och ljudet spelas upp på prylen. ElevenLabs-nyckeln får behörigheten Sound Effects när den skapas (eget kredittak). Speech to Speech behövs inte.

Förslag (utrett 2026-12-02, ElevenLabs dokumentation):
- **Hur:** Claudes svar får ett valfritt fält "ljud": en kort engelsk beskrivning plus en längd i sekunder. Workern anropar ElevenLabs Sound Effects (`POST /v1/sound-generation`, `output_format=pcm_16000`, `duration_seconds` alltid satt) samtidigt som talet skapas. Svaret strömmas i samma format som vanligt tal: först en kort replik ("Här kommer åska!"), sedan ljudet. Prylen behöver ingen ändring, den spelar upp det som kommer.
- **Kostnad:** 40 krediter per sekund när längden anges. Ett ljud på 5 s kostar alltså 200 krediter, på 10 s 400 krediter. Utan angiven längd anger dokumentationen inget pris, så längden sätts alltid. Som jämförelse kostar tal ungefär 0,5–1 kredit per tecken, så ett vanligt svar kostar några hundra krediter.
- **Längd:** tjänsten klarar 0,1–30 s. Förslag: Claude väljer 1–10 s, och Workern stoppar allt över 10 s.
- **Fördröjning:** ljudet skapas medan repliken talas, så väntan blir ungefär som för ett vanligt svar.
- **Skydd:** nyckelns eget kredittak. Workern tillåter högst ett ljud per svar.

### F-011 – Styra Hue-lampor (Parkerad 2026-12-02 – användaren: "vi skippar hue så länge")
Prylen parar sig själv med Hue-bryggan (du trycker på bryggans knapp), nyckeln stannar på prylen. Claude kan tända/släcka/dimma via röst. Kanske användarens mål 3 – fråga ställd 2026-12-02.

### F-013 – ESP-Mosaico (ESP32-S31) (Parkerad – väntar på hårdvara, beställd med batterimodul)
Egen mapp i repot. Planeras när kortet har kommit.
Utredning 2026-12-03 (på ägarens begäran): går ESP-Mosaico att använda som prylen gör nu?
Hårdvara (Espressifs användarguide för V1.2): ESP32-S31, två kärnor RISC-V upp till 320 MHz, 16 MB PSRAM i chippet, 16 MB flash plus 128 MB NAND, wifi 6. 2,16" AMOLED 480×480 med pekskärm (CO5300 via QSPI, pekkrets CST9220). Ljud: ES8311 med en mikrofon, förstärkare NS4150B (PA på GPIO45). I2S: MCLK 54, BCK 37, WS 49, DOUT 40, DIN 52. Rörelsesensor BMI270, kompass BMM150. AI-knapp GPIO7, BOOT-knapp, och strömknappen sköts av en egen krets (SAM8108; programmet kan be den stänga av via GPIO57). Batteri 65 mAh med bränslemätare BQ27220. USB-C går till chippets USB OTG, inte USB Serial/JTAG (den finns bara på ett stifthuvud).
Slutsatser:
- Installation från Chrome: ja. ESP Web Tools och esptool-js i installationssidan känner redan till ESP32-S31, så samma knapp kan välja rätt program automatiskt. Första gången måste prylen sättas i laddningsläge för hand (håll BOOT och slå på). Senare kan programmet själv starta om till laddningsläge via USB, om vi lägger in en USB-serieport (CDC) som Espressifs fabriksprogram har. Det behövs också för wifi-inställning (Improv) och prylens egna inställningar via USB.
- Uppdateringar (OTA): ja, samma sätt som nu, med gott om plats.
- Röstkedjan: ja, och enklare. 16 MB PSRAM ger gott om minne för ljud och krypterad anslutning samtidigt. En mikrofon i stället för två räcker för tryck-och-prata.
- Ansiktena: ja, men skärmen behöver en ny drivrutin (CO5300) och ritningen måste skalas till 480×480 (dubbla måtten). Retro passar bra. AMOLED är svart där inget lyser, vilket är bra för ögonen och batteriet. Inbränning undviks genom att ögonen rör sig och skärmen släcks när prylen är oanvänd.
- Skärmvridning: ja, med BMI270 i stället för QMI8658.
- Väckningsord (F-010): troligen möjligt här. Chippet är kraftigare och har PSRAM, så WakeNet och microWakeWord blir realistiska.
Risker och arbete: ESP32-S31 kräver ESP-IDF 6.1, där chippet ännu är en förhandsversion (`idf.py --preview set-target esp32s31`). Docker-avbilden `espressif/idf:v6.1` finns. Koden behöver delas upp, så att ansikte, röst, meny och inställningar blir gemensamma och bara hårdvarudelen skiljer sig (`firmware/c6-lcd-1.54/` och `firmware/mosaico/`). Det är en större körning (stark modell, hög nivå). Batteriet är litet (65 mAh), så räkna med att Mosaico mest står på USB.
Tillägg 2026-12-03: ägaren har beställt batterimodulen. Enligt Espressifs butik och video har den 1 000 mAh, cirka 10 timmars normal användning, och fästs magnetiskt på baksidan. Modulen har också en egen serieanslutning för programmering och felsökning, och sätter Mosaico i laddningsläge automatiskt. Då slipper man BOOT-tricket vid installation från Chrome, och batteriproblemet ovan försvinner till stor del. Källor: https://store.mosaico.ai/products/esp-mosaico , https://www.hackster.io/news/esp-mosaico-lets-ai-agents-do-the-coding-707ebfc43a55
Källor: https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html , https://developer.espressif.com/workshops/introduction-to-esp32-s31-security/overview-esp32-s31-features/ , https://www.cnx-software.com/2026/10/21/esp-mosaico-an-esp32-s31-based-modular-development-platform-for-ai-assisted-hardware-creation/ , https://docs.wokwi.com/parts/board-esp-mosaico

## Klart

### F-053 – Påminnelser och timer via rösten (Medel) (ersätter F-036)
Ägarens önskemål 2026-12-04. "Påminn mig klockan tre att ringa mamma", "sätt en timer på tio minuter", "vilka påminnelser har jag?", "ta bort påminnelsen".
Förslag: Claude får ett verktyg för påminnelser. Servern skickar påminnelsen till prylen, som sparar den och håller tiden själv med sin klocka. Det kräver ingen lagring eller schemaläggning hos Cloudflare och fungerar även om nätet är nere just då. När det är dags piper prylen, ansiktet ändras och påminnelsen visas och läses upp (uppläsningen hämtas från servern i stunden; utan nät visas bara texten). Menyn får "Påminnelser" med en lista där man kan ta bort. Ersätter timer-appen F-036.
- Klar 2026-12-19: Claude har verktyg för att lägga till och ta bort påminnelser och timrar ("påminn mig klockan tre …", "sätt en timer på tio minuter", "vilka påminnelser har jag?"). Prylen sparar upp till åtta, håller tiden själv och när det är dags spelas ett eget ljud, påminnelsen visas och läses upp (utan wifi bara ljud och text). Listan finns under Meny → Röst och samtal, där man trycker två gånger för att ta bort. Provat med låtsade svar. Inte provad på hårdvaran än.

### F-052 – Strömmande samtal: prylen börjar prata tidigare (Medel)
Ägarens önskemål 2026-12-04. Idag väntar servern på hela svaret från Claude innan uppläsningen börjar, så långa svar ger lång tystnad.
Förslag: servern tar emot Claudes svar bit för bit, skickar varje färdig mening till ElevenLabs direkt och strömmar ljudet vidare till prylen medan resten skrivs. Känslan (den inledande taggen) kommer först, så ögonen hinner ändras. Texten för skärmen och "Senaste svar" skickas med i samma ström i stället för i rubrikerna, vilket kräver ett nytt format mellan server och pryl (den gamla vägen behålls tills prylen är uppdaterad). Inga nya tjänster eller Cloudflare-inställningar, så inget behöver gå via INFRA. Väntan före första ordet bör minska märkbart, mest vid långa svar och sökningar.
- Klar 2026-12-19: servern tar emot Claudes svar bit för bit och skickar varje färdig mening till uppläsning direkt; nästa mening hämtas medan den förra spelas. Prylen får känslan först, sedan text och ljud mening för mening. Äldre prylar får det gamla formatet. Provat med låtsade svar från Claude och ElevenLabs. Inte provad på hårdvaran än.

### F-014 – Bricks på prylen (Medel) – fungerar (ägaren 2026-12-19); gräns per IP påslagen 2026-12-19 (bindningen FEED_LIMIT, namespace_id "1001" från INFRA)
Ursprunglig idé: visa nästa och hållen bit från Bricks i 1 Player. Bricks-sessionen meddelade 2026-12-19 (med ägarens ja i den sessionen) att Bricks del är klar: Bricks F-083, ADR 0013. Bricks har bara ett allmänt "extern skärm"-flöde och nämner aldrig prylen; allt prylspecifikt ligger här. Avstängt på bricks.trythis.one tills ägaren sätter repovariabeln SCREEN_FEED_URL = https://prylen.trythis.one i Bricks-repot.
Bricks sida: parning genom att mobilen öppnar https://bricks.trythis.one/#screen=<token> (16–128 tecken A–Z a–z 0–9 _ -). Under spel skickar Bricks JSON till <SCREEN_FEED_URL>/feed/<token> (CORS från https://bricks.trythis.one, ingen inloggning): vid ändring högst var 250:e ms, livstecken var 30:e sekund, slutresultatet direkt och "left" när spelaren lämnar. Format v1: solo {kind, status, score, level, lines, next[3], hold} och match {mode battle/score-duel, players[{name, score, height, out, me}], winner}; status countdown/playing/paused/over/left.
Ägarens beslut i Bricks-sessionen: Q1 prylen visar parningslänken som QR-kod, med en lång slumpad nyckel som prylen gör och registrerar hos sin server med prylnyckeln. Layouter: 1 Player = alternativ A (Hold, tre nästa bitar, poäng, nivå, rader); 2 Players = alternativ C (namn, stora poäng, stapel för varje stapels höjd, läge, sedan resultatskärm). Q2 prylen byter själv till Bricks-skärmen när ett pågående spel kommer in, och tillbaka en stund efter "over"/"left" eller när meddelandena slutar.
Förslag för prylens del:
- Server: en Durable Object per nyckel som sparar senaste läget och skickar det vidare till prylen över en WebSocket som prylen håller öppen och som "sover" mellan meddelanden (Hibernation API). POST /feed/<token> med CORS bara för https://bricks.trythis.one, storleksgräns (cirka 1 kB), hastighetsgräns (cirka 4/s), okända nycklar nekas. POST /screen/register (prylnyckeln) registrerar en ny nyckel. Ingen polling från prylen.
- Gratisplanens gränser (Cloudflares prissida 2026-12-19): Durable Objects med SQLite finns på gratisplanen, 100 000 anrop och 13 000 GB-s per dag; sovande objekt kostar ingen tid, inkommande WebSocket-meddelanden räknas 20:1, utgående och ping kostar inget. Varje Bricks-meddelande blir ett Worker-anrop plus ett Durable Object-anrop; en timmes spel med ändringar ungefär varje sekund blir cirka 3 600 + 3 600, väl inom ramen. Worker-anropen delas med kontots andra tjänster.
- Prylen: ny app "Bricks" med de två layouterna och resultatskärm, menyval "Koppla Bricks" som visar QR-koden och "Bricks: på/av". Anslutningen (krypterad WebSocket) tar arbetsminne; den stängs medan prylen pratar och öppnas igen efteråt. Fungerar bara när Bricks spelas i Sverige (adressen har Sverige-spärren).
- INFRA: en Durable Object-koppling och en migrering i wrangler.toml (ingen nyckel); fråga INFRA innan bygget, som med AI-kopplingen. Ägaren sätter SCREEN_FEED_URL i Bricks när mottagaren är klar, sedan provas båda sidor tillsammans.
INFRA svarade 2026-12-19:
- Bindningen och migreringen läggs i prylens wrangler.toml; den är prylens egen resurs (AR-040). INFRA noterar den i NYCKLAR.md.
- Byggnyckeln (Workers Scripts Edit med flera) bör räcka men är inte provad; stoppar bygget med behörighetsfel säger ägaren till INFRA. Ingen egen nyckel.
- Inga kvotlarm på gratisplanen (infra F-022, ägarens Q18). Tar kvoten slut får alla Workers i kontot fel resten av dygnet (UTC). Krav: i /feed högst ett meddelande per sekund och nyckel, och ett hårt tak per dygn och nyckel (t.ex. 20 000) som ger 429. Bricks bör skicka högst 1 per sekund och bara vid förändring.
- INFRA kan lägga zonens oanvända gratisregel för hastighetsbegränsning på prylen.trythis.one/feed/* (per IP, 10 s) som extra skydd. Beslut 2026-12-19 (Q26, rekommendationen): ja, INFRA ombeds lägga den.
- Ägaren behöver inget göra i Cloudflare; klassen skapas vid publiceringen. Ett GitHub-arbetsflöde som anropar /feed behöver TRYTHIS_COUNTRY_BYPASS (prylen har den inte). Därefter sätter ägaren SCREEN_FEED_URL i Bricks.
- Klar 2026-12-19 (prylens del): mottagaren på servern (Durable Object per nyckel, vilande WebSocket, högst ett meddelande per sekund och nyckel där senaste läget skickas efter sekunden, tak 20 000 per dygn, CORS bara för bricks.trythis.one, max 1 kB, okända nycklar nekas). På prylen: "Koppla Bricks" i menyn (gör och registrerar nyckeln, visar QR-koden), "Bricks: på/av", skärmar för 1 Player (Håll, tre nästa, poäng, nivå, rader) och 2 Players (läge, rad per spelare med poäng och höjdstapel, resultatskärm). Prylen byter själv till Bricks när ett spel pågår och tillbaka 20 s efter slut, 5 s efter att spelaren lämnat eller när meddelandena slutat i en minut. Anslutningen stängs medan prylen pratar. Provad i Cloudflares lokala testmiljö och i simulatorn. Inte provad på hårdvaran än.
- Säkerhetsgranskning 2026-12-19: /feed kräver en registrerad nyckel (32 slumpade tecken) men ingen inloggning; den som känner nyckeln kan visa påhittat spelläge på prylen, inget mer. Registrering och anslutning kräver prylnyckeln. Storleks- och hastighetsgränser enligt INFRA; anrop med okända nycklar kostar ändå anrop, därför zonregeln (Q26). Spelarnamn passerar servern; senaste läget sparas bara vid ändrad status (t.ex. slut) och skrivs över av nästa spel.
- Kvar för ägaren: sätta repovariabeln SCREEN_FEED_URL i Bricks och koppla mobilen med QR-koden.
- Provat på hårdvaran 2026-12-19 (ägaren via Bricks-sessionen): "Nu funkar det, Prylen visar spelet". Första försöket visade inget eftersom prylen stod kvar i menyn; spelet tar bara över skärmen från ansiktet, Klocka eller Orakel. Bricks har stängt sin del (F-083).
- Kvar (förslag): INFRA:s zonregel blev inte av (Cloudflare tillåter bara en sådan regel per zon och ägaren valde att behålla "Leaked credential check", infras Q49 A). INFRA ber därför om en gräns per IP i Workern, t.ex. högst 20 anrop per 10 sekunder. Dessutom en rad under Om prylen som visar om Bricks är anslutet och när senaste spelläge kom.
- Klart 2026-12-19: Om prylen visar en Bricks-rad (inte kopplad / av / ansluten eller inte, och hur gammalt senaste spelläget är). Servern har koden för gränsen per IP (högst 20 anrop per 10 sekunder ger 429 innan spelläget hanteras); den slås på när Cloudflares hastighetsbindning läggs in, och INFRA har fått frågan om bindningen och dess id. Provat med testanrop, inte på hårdvaran.

### B-060 – PLUS i Orakel-appen öppnar inte menyn (Medel)
Hittat vid designgranskningen 2026-12-09 (kontrollerat i koden): PLUS från Orakel bygger om Orakel i stället för att öppna inställningarna.
- Klar 2026-12-19 (0.1.28): PLUS från Orakel öppnar menyn. Byggd av GitHub; det lokala bygget gick inte (Docker Hub begränsade nedladdningen). Inte provad på hårdvaran än.

### B-061 – Ett tryck på släckt skärm kan trycka på en knapp i menyn (Medel)
Designgranskningen 2026-12-09: bara ansiktet har skyddet att första trycket på en dämpad eller släckt skärm bara väcker den (B-037). I menyn kan samma tryck trigga knappen under fingret.
- Klar 2026-12-19 (0.1.28): Första trycket på en dämpad eller släckt skärm väcker den bara, på alla skärmar (trycket döljs för knapparna tills fingret lyfts). Byggd av GitHub; det lokala bygget gick inte (Docker Hub begränsade nedladdningen). Inte provad på hårdvaran än.

### B-062 – Att hålla in BOOT medan Orakel läser upp startar inte lyssnandet (Låg)
Designgranskningen 2026-12-09 (kontrollerat): uppläsningen stoppas, men prylen börjar inte lyssna som efter vanliga svar (F-040).
- Klar 2026-12-19 (0.1.28): Håller man in BOOT under Orakels svar börjar prylen lyssna, som efter vanliga svar. Byggd av GitHub; det lokala bygget gick inte (Docker Hub begränsade nedladdningen). Inte provad på hårdvaran än.

### B-063 – "Kalibrera vridning" byter app till Assistent (Låg)
Designgranskningen 2026-12-09 (kontrollerat): efter kalibreringen står prylen kvar i Assistent även om man var i klockan.
- Klar 2026-12-19 (0.1.28): Efter kalibreringen går prylen tillbaka till appen man var i; ansiktet visas under kalibreringen. Byggd av GitHub; det lokala bygget gick inte (Docker Hub begränsade nedladdningen). Inte provad på hårdvaran än.

### B-064 – Personlighetstexten säger "två lysande ögon" och svar klipps mitt i en mening (Låg)
Designgranskningen 2026-12-09 (kontrollerat): Claude får höra att prylen har två ögon även med ljudansikten utan ögon. Svar över 500 tecken klipps mitt i en mening i stället för vid meningsslut.
- Klar 2026-12-19 (0.1.28): Personlighetstexten säger nu att prylens ansikte är ljus på skärmen; långa svar kortas vid sista hela meningen (annars vid ett ord med …). Byggd av GitHub; det lokala bygget gick inte (Docker Hub begränsade nedladdningen). Inte provad på hårdvaran än.

### F-059 – Partikelklot: roterande boll av punkter (Medel)
Ägarens idé 2026-12-06: ett ansikte i form av en rund boll av partiklar som roterar. Storleken reagerar när prylen eller ägaren pratar. Vid ilska ser bollen (utöver färgen) oregelbunden ut.
Förslag: cirka 200 punkter jämnt fördelade på en klotyta, som roterar långsamt i 3D. Punkter på baksidan är mindre och svagare, så att den ser rund ut. Storleken andas med rösten och mikrofonen. Känslan syns i färg och form: arg ger taggiga utbuktningar och ryckig rotation, glad en mjuk gungning, ledsen en långsam och lite tillplattad boll, nyfiken en lutad axel, sömnig en dämpad och långsam boll. Ryms i prylen: beräkningen tar någon millisekund per bild, och punkterna ritas som de andra ljudansiktena (cirka 20 bilder i sekunden). Hur mjukt det går beror på hur de nya ljudansiktena (F-056) klarar sig på hårdvaran.
Skiss 2026-12-06 (ägaren bad om skiss först): "Partikelklotet" först på https://claude.ai/artifact/PhrHeb1D8KpU2s4F9pNgiF
Ägaren samma dag: snurra åt andra hållet, arg lite mer taggig. Ändrat i skissen.
- Klar 2026-12-06: ny stil "Partikelklot" under "Ansikte" i menyn, som skissen: 200 punkter, snurrar från höger till vänster, taggig och ryckig när den är arg. Provad i simulatorn med prylens grafikbibliotek. Inte provad på hårdvaran än.

### F-058 – Datum och tid för senaste omstart (Låg)
Ägarens önskemål 2026-12-05: visa när den senaste omstarten skedde.
- Klar 2026-12-05: menyn visar till exempel "Senaste omstart: uppdatering till 0.1.26, 2026-12-05 09:14" (ISO-datum och 24-timmarsklocka enligt ägaren; samma format på "Senaste oväntade"). Tiden räknas baklänges från hur länge prylen varit igång, så den syns först när klockan hämtats från nätet (några sekunder efter start). Senaste oväntade omstart hade redan tid (B-050). Inte provad på hårdvaran än.

### F-056 – Ljudansikte utan ögon (Medel)
Ägarens önskemål 2026-12-04: ett ansikte som bygger på visualisering av ljud, med känslan av en lugn maskin som lyssnar och sedan visar när den pratar. Inga ögon. Egen design (D-016), ingen röd lins.
Tre animerade skisser: https://claude.ai/artifact/PhrHeb1D8KpU2s4F9pNgiF
1. Kärnan: glödande centrum med ringar som dras in när den lyssnar och sänds ut när den pratar.
2. Linjen: en tunn oscilloskoplinje som skälver av ljud och blir en våg när den pratar.
3. Kransen: staplar i en ring som pekar inåt när den lyssnar och utåt när den pratar.
Ägaren bad om fler förslag samma dag; sidan har nu åtta:
4. Bländaren: ett mekaniskt objektiv med lameller som drar ihop sig när den lyssnar och öppnar sig med rösten.
5. Staplarna: en rad staplar som på en ljudanläggning.
6. Svärmen: ljuspunkter som dras in när den lyssnar och sprutar ut när den pratar.
7. Figuren: en slinga av två svängningar (Lissajous); mönstret ändras med röst och känsla.
8. Radarn: svepande radar med ekon när den hör och pulser när den pratar.
Ägaren bad om ett oscilloskop; tre lades först på sidan (nu elva förslag): Oscilloskopet (rutnät, grönt efterglödande spår, kurvan följer rösten; känslan syns i kurvans form), Oscilloskopet XY (strålen ritar figurer) och Oscilloskopet i färg (spåret får känslans färg). Efterglöden görs på prylen genom att rita de senaste spåren svagare.
Beslut 2026-12-04: vi provar 1 (Oscilloskopet) och 2 (Oscilloskopet XY) som nya ansiktsstilar.
Ägaren nämnde också en variant med en vågrät linje som löser upp sig vid ljud. Skiss tillagd som "Upplösningen": linjen löses upp i lysande punkter när det hörs ljud och drar ihop sig i tystnaden. Väntar på Q25 (är det den ägaren menar).
Ägaren 2026-12-04: "Vi provar att göra ansiktena 2, 3, 4, 6 och 10" (sidans numrering efter att Upplösningen lagts till: 2 Oscilloskopet XY, 3 Oscilloskopet i färg, 4 Upplösningen, 6 Linjen, 10 Svärmen). Bekräftat 2026-12-04: de fem plus det gröna Oscilloskopet, alltså sex nya stilar: Oscilloskopet, Oscilloskopet XY, Oscilloskopet i färg, Upplösningen, Linjen och Svärmen.
Känslorna bärs av färg och rörelse. Blir en ny ansiktsstil i menyn bredvid de andra.
- Klar 2026-12-04: sex nya stilar under "Ansikte" i menyn: Oscilloskop, Oscilloskop XY, Oscilloskop färg, Upplösning, Linje och Svärm. De vilar, lyssnar (mikrofonens nivå), tänker och pratar (röstens nivå), och känslan syns i färg och rörelse. Ritas cirka 20 gånger i sekunden; bara det som syns i varje remsa ritas. Provade i simulatorn med prylens grafikbibliotek. Upplösningen byggdes innan ägaren svarat på Q25. Inte provad på hårdvaran än.

### F-057 – Orakelkulan: skaka prylen och få ett svar (Låg)
Ägarens önskemål 2026-12-04: en "8-boll" som säger svaret på svenska när man skakar prylen.
Förslag: en ny app, "Orakel", bredvid Assistent och Klocka (svep dit). Egen design, inte en kopia av den kända leksaken: en mörk, glödande kula där svaret flyter fram ur dimman. Tänk på en ja/nej-fråga och skaka; rörelsesensorn (QMI8658, som redan används för vridningen) känner av skakningen. Skakningar räknas bara i Orakel-appen. Svaren är egna, på svenska och i prylens torra ton, cirka 20 stycken: jakande, nekande och undvikande, till exempel "Mina beräkningar säger ja.", "Inte en chans.", "Fråga igen när du menar allvar." Svaret visas och läses upp med prylens valda röst (och robotfilter).
Q24: (a) fasta svar som visas direkt och läses upp via servern (kort väntan, utan nät bara text), eller (b) Claude hittar på ett nytt svar varje gång i prylens personlighet (mer variation, någon sekunds väntan, kräver nät). Rekommendation: (a), med (b) som möjligt tillval senare.
Beslut 2026-12-04 (Q24): (a) fasta svar.
- Klar 2026-12-04: appen "Orakel" (svep dit; visas/döljs och kan vara startapp i menyn). Skakning känns av med rörelsesensorn bara när appen visas; kulan virvlar en knapp sekund, ett av 20 egna svar flyter fram och läses upp med prylens röst via servern (ny funktion /say). Utan wifi visas bara texten. Inte provad på hårdvaran än.

### F-054 – Jämför taligenkänning: ElevenLabs Scribe och Whisper hos Cloudflare (Låg)
Ägarens önskemål 2026-12-04. Idag tolkar ElevenLabs Scribe (version 2, svenska) rösten till text. Whisper (large-v3-turbo) finns i Cloudflares egen AI-tjänst; då stannar inspelningen hos Cloudflare, och det ryms troligen i Cloudflares dagliga gratiskvot.
Förslag: en provperiod där servern skickar varje inspelning till båda samtidigt. Svaret bygger fortfarande på ElevenLabs, men "Senaste svar" visar båda tolkningarna och hur lång tid varje tog, till exempel "ElevenLabs (0,6 s): …" och "Whisper (0,4 s): …". Slås på och av i menyn ("Jämför taligenkänning"). När ägaren har sett tillräckligt väljer ägaren vilken som ska användas.
Förutsättning: servern behöver tillgång till Cloudflares AI-tjänst (en inställning i serverns konfiguration, ingen ny nyckel). Den använder Cloudflare-kontots AI-kvot, så INFRA tillfrågas först enligt beslutet om central hantering.
Frågan skickad till INFRA 2026-12-04. INFRA svarade samma dag:
- AI-bindningen får ligga i prylens wrangler.toml (ingen nyckel); INFRA noterar den i NYCKLAR.md. Byggnyckeln ("shared build token") saknar Workers AI-behörighet; troligen behövs den inte, men misslyckas serverbygget med ett behörighetsfel om AI ska ägaren säga till INFRA, som då lägger till Workers AI (Read).
- Gratiskvot 10 000 Neurons per dag, cirka 214 minuter Whisper-ljud per dag. Kontot har gratisplanen: över kvoten nekas anropen i stället för att kosta. Ett misslyckat Whisper-anrop ska visas i prylen, inte stoppa svaret. Kontrollera att modellen svarar på gratisplanen.
- Ägaren behöver inte göra något i Cloudflare. Inspelningarna behandlas då även av Cloudflare (globalt); skrivs in i docs/PRIVACY.md.
Redo att köras.
- Servern med AI-kopplingen byggdes av Cloudflare utan behörighetsfel 2026-12-04 och svarar "prylen: redo" (kontrollflödet).
- Klar 2026-12-04: menyknappen "Jämför tolkning: på/av" (av från början). När den är på visar "Senaste svar" båda tolkningarna med tid i stället för "Du: …", eller varför Whisper inte svarade. Inte provad på hårdvaran än.

### B-051 – Klockskärmen släcks och tänds om och om igen med laddaren i (Medel)
Ägaren 2026-12-03/04: med klockan framme och laddaren i (Ugreen-laddare, Apples iPad-kabel, batteriet nästan fullt) blev skärmen svart och kom tillbaka av sig själv, ett par gånger med cirka två minuters mellanrum. Inte på inställningsskärmen; efter byte tillbaka till klockan några minuter utan problem.
Orsak (hittad i koden): troligen ingen omstart utan F-042 som slår av och på. Prylen avgör "laddar" av hur spänningen rör sig. Med nästan fullt batteri står spänningen nästan still, och ett litet mätbrus eller en kort strömtopp från wifi räcker för att prylen ska tro att laddaren dragits ur. Då släcks klockskärmen (efter 3 minuter utan tryck), och när en ny mätning ser laddning igen tänds den till dämpat läge. Menyns "Senaste omstart: strömavbrott" och de 70 omstarterna kommer troligen från när batteriet var tomt (B-050).
Förslag: laddningsläget blir "trögt": det ändras bara när flera mätningar i rad visar ett tydligt hopp upp (sladd i) eller ned (sladd ur), eller när spänningen tydligt sjunker över flera minuter. Brus och korta toppar räknas inte. Kontroll från ägaren: står räknaren för oväntade omstarter fortfarande på 70? Då var det ingen omstart.
Ägaren 2026-12-04: hände igen (svart cirka 10 sekunder). Räknaren står kvar på 70 och senaste omstart är fortfarande "strömavbrott", alltså ingen omstart. Orsaken bekräftad.
- Klar 2026-12-04: laddningsläget ändras bara av ett tydligt hopp i två mätningar i rad, av full spänning, eller av en tydligt sjunkande spänning över fem minuter. Drar man ur sladden med fullt batteri kan "laddar" ligga kvar några minuter. Inte provad på hårdvaran än.

### B-050 – Omstartsloop när batteriet är tomt (Medel)
Ägaren 2026-12-04: menyn visar 70 oväntade omstarter, senaste "strömavbrott" (spänningsfall). Troligast hände de när batteriet var tomt (3,2 V, B-049): prylen startar, wifi drar en strömtopp, spänningen sjunker, prylen startar om, om och om igen. Det tömmer batteriet ytterligare, och djupurladdning sliter på LiPo-batterier.
Förslag: under cirka 3,4 V på batteri visar prylen "Batteriet är tomt – ladda mig" i några sekunder och går sedan i djupsömn. Den vaknar varje minut och kollar spänningen, och startar som vanligt när den laddas. Varning redan vid cirka 10 %. Menyn visar också när den senaste oväntade omstarten skedde och vid vilken spänning, och räknaren kan nollställas.
- Klar 2026-12-04: vid cirka 10 % varnar prylen med ett pip och "Batteriet är snart slut – ladda mig". Under 3,40 V på batteri i cirka 10 sekunder visar den "Batteriet är tomt – ladda mig", släcker skärmen och somnar. Den vaknar varje minut, kollar spänningen och startar när den laddas eller spänningen återhämtat sig. Startar den om av spänningsfall med tomt batteri somnar den direkt i stället för att starta wifi igen. Menyn visar "Senaste oväntade" med tid, spänning, laddare eller batteri och drifttid, och knappen "Nollställ omstarter". Inte provad på hårdvaran än.

### B-049 – Batteriet visar 0 % vid 3,21 V (Medel)
Ägaren 2026-12-03: menyn visar "0 % (3,21 V)" på batteri. 3,2 V är i praktiken ett tomt LiPo-batteri, så siffran kan stämma om prylen gått länge på batteri. Men mätningen sker genom en spänningsdelare med högt motstånd (200k/100k), och sådana kan läsa för lågt på ESP32-C6. Kontroll: ladda fullt och läs spänningen med sladden i (bör vara cirka 4,15–4,2 V) och direkt efter att sladden dragits ur (bör vara cirka 4,1 V). Ligger den klart lägre läser mätningen fel och behöver en korrigering.
Ägaren samma dag: prylen hade troligen gått på batteri sedan förmiddagen eller lunch, alltså flera timmar med skärm, wifi och samtal. Då är ett tomt batteri rimligt. Laddkontrollen ovan återstår.
- Klar 2026-12-04: efter laddning visar menyn "laddar, 95 %", alltså cirka 4,15 V. Mätningen är rimlig, och 0 % vid 3,21 V var ett tomt batteri efter flera timmar på batteri. Ingen ändring behövs. Skyddet mot att köra batteriet helt tomt hanteras i B-050.

### F-048 – Lägga till och ta bort wifi utan kabel (Medel)
Ägarens fråga 2026-12-03: måste wifi läggas till med kabel? Idag ja: via installationssidan över USB.
Alternativ:
1. Prylens eget nät (rekommenderat): via menyn "Lägg till wifi", eller av sig själv när inget känt nät hittas, startar prylen ett tillfälligt wifi "Prylen". Skärmen visar en QR-kod; mobilen skannar den och ansluter, och en sida öppnas där man väljer nät och skriver lösenordet. Fungerar med iPhone och Android utan app. Nätet har ett slumpat lösenord som bara finns i QR-koden på skärmen, och stängs när det är klart eller efter några minuter.
2. Bluetooth: kräver Espressifs app eller Chrome på Android/dator (Safari på iPhone saknar Bluetooth för webben), och Bluetooth tar mycket av det trånga arbetsminnet.
3. Tangentbord på skärmen: välj nät i en lista och skriv lösenordet på den lilla skärmen. Ingen mobil behövs, men det är pilligt på 240×240 punkter.
Beslut 2026-12-03 (Q21): alternativ 1, prylens eget nät med QR-kod.
Ta bort (ägarens fråga samma dag; idag bara via installationssidan över USB). Förslag: mobilsidan visar sparade nät med "Ta bort", och menyn på prylen får "Sparade wifi" där man trycker på ett nät och bekräftar för att ta bort det.
- Klar 2026-12-03: menyn har "Lägg till wifi" och "Sparade wifi". "Lägg till wifi" startar prylens eget nät "Prylen-XXXX" med slumpat lösenord och visar en QR-kod. När mobilen har anslutit byts koden mot en kod till sidan (http://192.168.4.1), som oftast öppnas av sig själv. På sidan väljer man nät (eller skriver namnet), anger lösenord och kan ta bort sparade nät. Resultatet visas på prylens skärm; när det lyckas stängs prylens nät efter 5 sekunder, annars efter 5 minuter eller med "Avbryt". Finns inget sparat nät öppnas "Lägg till wifi" av sig själv efter start. "Sparade wifi" på prylen: tryck två gånger på ett nät för att ta bort det. Skärmarna är provade i simulatorn.
- Ägaren 2026-12-03: lade till ett extra nät via QR-koden på hårdvaran, fungerar. Borttagning inte uttryckligen provad.

### B-047 – Långa svar klipps av på skärmen, så de aldrig rullar (Medel)
Ägaren 2026-12-03 med 0.1.18: varken den automatiska rullningen eller rullning med fingret verkar fungera. Orsak: prylen sparade bara de första cirka 155 tecknen av svaret för skärmen, så texten blev aldrig lång nog att rulla och slutet syntes aldrig. Det var också den egentliga orsaken till att långa svar "inte fick plats". Rullningen och "Senaste svar" provades i en skärmsimulator på datorn med samma grafikbibliotek och fungerade där.
- Klar 2026-12-03: hela svaret (upp till 500 tecken) visas och rullar. Samtalsminnet klipper inte längre mitt i ett å, ä eller ö.
- Ägaren 2026-12-03: fungerar på hårdvaran (0.1.19).

### F-046 – Läsa långa textsvar (Låg)
Ägarens fråga 2026-12-03: går textsvar som inte får plats att läsa på något sätt? Idag nej: svaret radbryts nerifrån och upp, och det som inte får plats hamnar ovanför skärmen. Svaren kan vara upp till 500 tecken, och ungefär 8–9 rader syns.
Förslag:
1. Långa svar rullar långsamt uppåt medan prylen pratar, i takt med uppläsningen, så att hela texten passerar.
2. Svep uppåt på ansiktet öppnar "Senaste svar": din fråga och prylens svar för de senaste replikerna i samtalsminnet, rullbart med fingret. Svep nedåt eller tryck på "Tillbaka" för att gå tillbaka. Svep åt sidorna byter fortfarande app.
Beslut 2026-12-03 (Q20): båda.
- Klar 2026-12-03: svar längre än cirka åtta rader rullar uppåt i takt med uppläsningen. Svep uppåt på ansiktet öppnar "Senaste svar" med frågor och svar, nyaste först, rullbart med fingret. Svep nedåt, "Tillbaka", PLUS eller BOOT lämnar skärmen.
- Ägaren 2026-12-03: fungerar på hårdvaran efter B-047 (0.1.19).

### F-044 – Visa använd kvot för nycklarna (Låg)
Ägarens fråga 2026-12-03: kan prylen visa hur mycket av kvoten på nycklarna som är använd?
- Claude (Anthropic): det vanliga API-nyckeln kan inte läsa förbrukningen. Det kräver en adminnyckel, som gäller hela organisationen och kan skapa och ta bort nycklar. Rekommenderas inte. I stället kan Workern räkna själv: varje svar från Claude talar om hur många ord-bitar (tokens) och sökningar som gick åt. Workern räknar om det till kronor och skickar med siffran, och prylen summerar per månad. Uppskattning, men nära, eftersom bara prylen använder nyckeln.
- ElevenLabs: kontot kan visa använda och totala tecken i abonnemanget via en egen fråga. Kräver att nyckeln får läsa kontouppgifter (behörigheten "User: read"); det ändras hos ElevenLabs av ägaren, via INFRA.
- Visas i inställningsmenyn, till exempel "Claude: cirka 12 kr i december" och "ElevenLabs: 8 400 av 30 000 tecken".
Beslut 2026-12-03 (Q19): ja, så. INFRA bekräftade 2026-12-03: prylens befintliga ElevenLabs-nyckel har fått behörigheten "User: Access" (ElevenLabs har ingen separat läsbehörighet för User), samma nyckel och inget ändrat i Cloudflare. Båda delarna kan byggas.
- Klar 2026-12-03: Workern räknar ut vad varje samtal med Claude kostar (listpris, inklusive sökningar) och läser ElevenLabs-abonnemangets tecken medan Claude tänker. Prylen summerar Claudes kostnad per kalendermånad och visar i menyn "Claude: cirka 0,42 $ i december" och "ElevenLabs: 8 400 av 30 000 tecken (28 %), nollställs 15 december". Räknar bara från den här versionen och bara på den här prylen. Visas i dollar, samma valuta som utgiftstaket i Anthropic Console.
- Ägaren 2026-12-03: fungerar på hårdvaran.
### F-045 – Inställningar för högsta och lägsta ljusstyrka (Låg)
Ägarens önskemål 2026-12-03: en inställning i menyn för att ändra skärmens högsta ljusstyrka. Idag är den fast på 80 %. Samma dag: även lägsta ljusstyrkan (det dämpade läget) ska gå att ändra, men den inställningen får aldrig kunna släcka skärmen helt.
Förslag: två knappar i menyn som sparas på prylen. "Ljusstyrka" växlar mellan 40, 60, 80 och 100 %. "Dämpad" växlar mellan 5, 10, 15 och 25 %, aldrig 0. Dämpat läge hålls alltid under den högsta nivån. Den automatiska släckningen efter 3 minuter (och undantaget för klockan i laddaren, F-042) påverkas inte.
- Klar 2026-12-03: knapparna "Ljusstyrka" (40/60/80/100 %) och "Dämpad" (5/10/15/25 %) i menyn, sparas på prylen. Ny ljusstyrka syns direkt.
- Ägaren 2026-12-03: fungerar på hårdvaran.
### B-043 – Batteriet visar alltid 100 % (Medel)
Ägaren 2026-12-03: inställningarna visar 100 % fast prylen gått länge på batteri. Bekräftat samma dag: menyn visar "laddar, 100 %" och USB-ikonen syns fast sladden inte sitter i.
Orsak (utredd i koden): Waveshares batterikod är skriven för ett annat chip och väljer fel mätkanal för stift GPIO0 på ESP32-C6. Mätningen startar då aldrig, och koden faller tillbaka på ett fast värde (4,2 V), alltså alltid 100 % och "laddar". Dessutom är omräkningen grov: allt över 4,0 V räknas som 100 % och den hoppar i steg om 20 %.
Förslag: rätt mätkanal, medelvärde av flera mätningar, jämnare omräkning från spänning till procent (LiPo-kurva i steg om 5 %). F-042 och F-039 bygger på att mätningen fungerar.
- Ägaren 2026-12-03: laddning och indikatorer fungerar på hårdvaran.
- Klar 2026-12-03: rätt mätkanal, medelvärde av 16 mätningar varannan sekund, procent i steg om 5 enligt LiPo-kurvan, och nivån går inte upp igen på batteri. Mätningar medan prylen pratar hoppas över eftersom högtalaren drar ner spänningen. Laddning känns igen på att spänningen hoppar upp eller stiger, på en ansluten dator eller på fullt batteri. Menyn visar procent och spänning. Inte provad på hårdvaran än.

### F-042 – Klockan förblir tänd i laddaren (Låg)
Ägarens fråga 2026-12-03: släcks skärmen även i klockläget? Ja, idag dämpas den efter 1 minut och släcks efter 3 minuter i alla appar.
Beslut 2026-12-03 (Q18): i klockappen stannar skärmen dämpad i stället för att släckas när prylen sitter i laddaren. På batteri släcks den som förut.
Förslag: prylen ser att den laddas på att batterispänningen ligger högt (samma test som batteriikonen använder). Precis när den lyfts ur laddaren med fullt batteri kan den tro att den fortfarande laddas i några minuter, så skärmen kan hålla sig dämpad lite längre än vanligt.
- Klar 2026-12-03: i klockappen dämpas skärmen men släcks inte när prylen laddas.
- Ägaren 2026-12-03: fungerar på hårdvaran.
### F-039 – Batterimätare med uppskattad förbrukning (Låg)
Ägarens önskemål 2026-12-03: en uppskattning av hur mycket batteri prylen drar.
Förutsättningar: kortet mäter bara batterispänningen (GPIO0) och har ingen strömmätare, så förbrukningen måste uppskattas. Förslag: prylen loggar spänningen varannan minut när den går på batteri, räknar om till procent med LiPo-kurvan och visar i inställningarna "Batteri: 72 %, sjunker cirka 9 % per timme, räcker cirka 8 h". Uppskattningen blir grov de första 15–30 minuterna och påverkas av hur mycket den används (wifi, röst, skärmens ljusstyrka). Den kan visa skillnaden mellan vila och samtal. ESP-Mosaico (F-013) har en riktig bränslemätare (BQ27220) som mäter strömmen direkt, så där blir siffran exakt.
- Klar 2026-12-03: på batteri sparar prylen nivån varannan minut i upp till en timme. Efter cirka 16 minuter visar menyn "Förbrukning: cirka 9 % per timme, räcker cirka 8 h", och innan dess "mäts, klart om cirka … min". Mätningen börjar om när sladden sätts i.
- Ägaren 2026-12-03: fungerar på hårdvaran.
### F-040 – BOOT avbryter uppläsningen (Medel)
Ägarens önskemål 2026-12-03: ett kort tryck på BOOT medan prylen pratar avbryter uppläsningen. Håller man kvar knappen börjar prylen lyssna direkt.
- Klar 2026-12-03 (session 019KYzrCMj9JxDHRuseV9aPL): kort tryck stoppar ljudet och svaret avbryts. Håller man in knappen längre än knappt en halv sekund börjar prylen lyssna. Det som hann sägas finns kvar i samtalsminnet. Ägaren 2026-12-03: fungerar fint på hårdvaran.

### B-041 – Ordet "Text" syns ett ögonblick vid omstart (Låg)
Ägaren 2026-12-03: när prylen startar om står det "Text" längst ner en kort stund. Orsak: statusraden skapades utan innehåll, och grafikbiblioteket visar då ordet "Text" som standard.
- Klar 2026-12-03: statusraden startar tom. Inte provad på hårdvaran än.

### D-035 – Appar på prylen (Medel)
Ägarens idé 2026-12-03: det som finns nu blir en app ("Assistent"), och man kan byta till andra funktioner.
Förslag på grund:
- En app i taget äger skärmen, eftersom minnet är för litet för fler. Byte genom att svepa åt vänster och höger på skärmen. PLUS öppnar menyn som förut.
- BOOT fungerar i alla appar: håll in och prata med Claude, och prylen går tillbaka till appen efteråt.
- Varje app är en egen del i koden (start, ritning och stopp), så det blir lätt att lägga till fler.
- Inställningen för vilka appar som visas, och i vilken ordning, finns i menyn.
Kandidater för de första apparna:
- Klocka: stor tid och datum (hämtas från nätet).
- Timer: äggklocka med pling, ställs med tryck eller med rösten ("sätt en timer på tio minuter").
- Väder: dagens väder via servern.
- Senare: Hue (F-011), Claude-sessioner (F-032). Bricks (F-014) är nu ett förslag under Öppna.
Frågor (Q16): Byte genom att svepa? Vilka appar först? Rekommendation: svepa, och Klocka plus Timer först.
Beslut 2026-12-03 (Q16): byte genom att svepa. Första nya app: Klocka med datum. Timer kanske senare (F-036).
Beslut 2026-12-03 (ägaren): inställningarna (PLUS-menyn) ska nås från alla appar, oavsett vilken app som körs, och få en rad som visar ledigt minne. Apparna tar minne i fasta storlekar och lämnar tillbaka det när man byter app.

- Klar 2026-12-03: apparna Assistent och Klocka (stor tid, svenskt datum, tid från nätet via SNTP och svensk tidszon). Byte genom att svepa vänster och höger med glidande övergång. Klockans skärm tas bort när man lämnar den, så att minnet frigörs. PLUS öppnar menyn från alla appar. BOOT fungerar i Klocka: ansiktet visas under samtalet, och prylen går tillbaka till klockan 3 s efteråt. Ägaren 2026-12-03: klockan fungerar. Dag och datum står nu på två rader. Menyn har "Klocka: visas/dold", "Startapp" och minnesraden "Minne: X kB ledigt, största bit Y kB". Byggd och publicerad, inte provad på prylen än.

### F-033 – Visa att wifi ansluter och är klart, även utan text (Medel)
Ägarens önskemål 2026-12-03: när texten är av syns det inte om prylen är uppkopplad efter start.
Förslag (rekommendation: 1 + 2 + 4):
1. Leta-blick medan prylen ansluter: ögonen tittar sakta åt sidorna, som om de söker.
2. Vid anslutning: ögonen blir glada en kort stund, och ett mjukt tvåtonspling spelas.
3. Alternativ till 2: en liten wifi-symbol pulserar mellan ögonen i två sekunder.
4. Om anslutningen misslyckas efter 30 s, eller tappas senare: ledsna ögon och en kort fallande ton, och varningen "Ingen wifi" visas även när texten är av.
Beslut 2026-12-03 (Q14): 1, 2 och 4, med pling vid anslutning.

- Klar 2026-12-03: leta-blick (ögonen sveper sakta åt sidorna) medan prylen ansluter. Vid anslutning glada ögon i 2,5 s och ett tvåtonspling. Om anslutningen tappas, eller om ingen wifi hittats efter 30 s: ledsna ögon, en fallande ton och en varning som syns även när texten är av. Byggd och publicerad, inte provad på prylen än.

### F-034 – Spara flera wifi-nätverk (Medel)
Ägarens önskemål 2026-12-03. I dag sparas bara ett nätverk, och ett nytt ersätter det gamla.
Förslag:
- Prylen sparar upp till 5 nätverk, till exempel hemma, jobbet och mobilens surfzon. Lösenorden sparas bara på prylen.
- Vid start och när anslutningen tappas söker prylen och väljer det sparade nätverk som har starkast signal.
- Installationssidan, steg 3: visar de sparade nätverken med en Ta bort-knapp per nätverk. "Spara wifi" och "Connect to Wi-Fi" lägger till i listan i stället för att ersätta.
- I prylens meny syns vilket nätverk som används.
- Passar ihop med F-033 (leta-blicken under sökningen).
Beslut 2026-12-03 (Q15): högst 5 nätverk, starkaste signal väljs.

- Klar 2026-12-03: upp till 5 nätverk i NVS (w0s/w0p … w4s/w4p, plus senast använd). Det tidigare enda nätverket flyttas in automatiskt. Prylen skannar och väljer det sparade nätverket med starkast signal, och försöker igen med växande paus (3–30 s). Ett nytt nätverk läggs till, och om listan är full ersätts det som använts minst nyligen. USB: `prylen wifidel <b64>`, och `info` listar `networks`. Installationssidan visar listan med Ta bort-knappar. Menyn visar nätverk som används och antal sparade. Byggd och publicerad, inte provad på prylen än.

### F-038 – Visa orsaken till senaste omstart, och tyst omstart efter uppdatering (Medel)
Ägarens fråga 2026-12-03: prylen piper ibland och vaknar. Orsak: startpipet (`audio_beep(880, 80)` i `app_main`) hörs vid varje omstart, både efter en uppdatering och efter fel som programkrasch, vakthund eller strömavbrott. Det går inte att skilja på dem i dag.
Förslag: (1) menyn visar senaste omstart med orsak (`esp_reset_reason`, plus en markering som sparas före en OTA-omstart, till exempel "uppdatering till 0.1.12", "strömavbrott" eller "fel i programmet") och antal oväntade omstarter; (2) omstart efter uppdatering sker tyst med ett kort glatt ansikte, och pipet hörs bara när prylen slås på.
Beslut 2026-12-03 (Q17): ja, tyst omstart efter uppdatering. Pipet hörs bara när prylen slås på.

- Klar 2026-12-03: menyn visar "Senaste omstart" (påslagning, uppdatering till X, strömavbrott, fel i programmet, omstart, via USB) och "Oväntade omstarter". Startpipet hörs bara vid påslagning, och efter andra omstarter hörs inte heller det första wifi-plinget. Installationssidan visar senaste omstart. Byggd och publicerad, inte provad på prylen än.

### B-037 – Väcktrycket på ansiktet växlar också texten (Medel)
Rapporterat av ägaren 2026-12-03: när skärmen är släckt eller dämpad och prylen väcks med ett kort tryck på ansiktet, slås texten också av eller på. Trycket som väcker ska bara väcka, och först nästa korta tryck ska växla texten.
- Klar 2026-12-03: ett tryck på en dämpad eller släckt skärm väcker den direkt och ögonen vaknar, men texten växlas inte. Byggd och publicerad, inte provad på prylen än.

### B-019 – Säkerhetskopian ger "No serial data received" (Hög)
Rapporterat av ägaren via trythis-infra 2026-12-02. Steg 1 på installationssidan (Säkerhetskopiera prylen) stoppar med "Det gick inte: No serial data received." när fabriksdemot körs. Chrome ser prylen i listan. När BOOT hölls in vid påslag blev skärmen svart (laddningsläge, som väntat), men då syntes ingen enhet i Chrome. Nästa försök startade bara demot igen.

Undersökt utan att ändra kod (2026-12-02):
- Felet kommer från esptool-js när ett svarspaket från prylen tar slut mitt i. Anslutningen till prylens laddningsläge har alltså lyckats.
- Troligaste orsaken: sidan begär 921600 baud. Över C6:ans inbyggda USB (USB Serial/JTAG) spelar hastigheten ingen roll, men esptool-js stänger och öppnar då porten. Över USB Serial/JTAG kan det trigga en omstart av prylen (esptool-js har en reservväg för just det, "The board reset while the serial port was reopened"). Efter omstarten kör prylen demot igen, vilket stämmer med att demot startade.
- På/av-kretsen (U3/Q5) påverkar inte omstarten. Omstarten sker inuti chippet via USB. BOOT + påslag med mittenknappen ger laddningsläge, och då ska prylen synas som "USB JTAG/serial debug unit". Varför den inte syntes i Chrome är okänt. Kontrollera vid nästa test om den syns efter att listan öppnats på nytt.

Förslag:
1. Använd 115200 baud: ingen hastighetsändring och ingen omöppning av porten. Det blir inte långsammare över USB Serial/JTAG.
2. Läs minnet i bitar om 1 MB, med upp till tre nya försök per bit (med ny anslutning vid behov), så att ett avbrott inte kastar hela läsningen.
3. Visa vilket steg som misslyckades (ansluta, ladda hjälpprogram, läsa vid X %) och en kort engelsk logg som kan kopieras.
4. Samma ändring för "Återställ från säkerhetskopia".

- Klar 2026-12-03: 115200 baud utan hastighetsbyte (ingen omöppning av porten), läsning i bitar om 1 MB med upp till två nya försök per bit (med ny anslutning), och felet visar vilket steg som misslyckades plus de sista loggraderna. Samma anslutningssätt för återställning. Publicerad, inte provad med prylen än.

### F-031 – Claude kan söka på nätet (Medel)
Ägarens fråga 2026-12-03. Det går med Anthropics inbyggda webbsökning (`web_search_20260209`) i Workern. Prylen behöver inte ändras.
- Kostnad: 10 dollar per 1 000 sökningar (cirka 10 öre per sökning), plus att sökresultaten blir extra text som Claude läser (uppskattningsvis 10–50 öre per fråga som kräver sökning). Frågor utan sökning kostar som förut.
- Fördröjning: en sökning lägger troligen till några sekunder. Ögonen visar "tänker" under tiden.
- Teknik: webbsökning ger källhänvisningar, och de går inte ihop med det strukturerade svarsformat som används nu. Känslan flyttas därför till en kort märkning först i svaret. Hänvisningarna läses inte upp. Workern hanterar `pause_turn`.
- Engångsåtgärd: webbsökning slås på i Anthropic Console för prylens workspace.
- Integritet: sökfrågorna går via Anthropics sökleverantör. Läggs till i docs/PRIVACY.md.
- Beslut 2026-12-03: Claude söker själv när det behövs (Q11), högst 3 sökningar per fråga (Q12).
- Ägarens önskemål 2026-12-03: en inställning i prylen som slår på och av sökningen. Förslag: menyval "Webbsökning: på/av", sparat på prylen och skickat till Workern med varje fråga. Workern ger då Claude sökverktyget bara när det är på. Kräver en liten ändring i både prylen och Workern. Beslut 2026-12-03 (Q13): på från början.

- Klar 2026-12-03: Workern ger Claude `web_search_20260209` (högst 3 sökningar, ungefärlig plats Sverige) när menyvalet "Webbsökning" är på (X-Web-Search) och `WEB_SEARCH` inte är "off". Känslan är flyttad från strukturerat svar till en tagg först i svaret ("[happy] …"), eftersom webbsökningens källhänvisningar inte fungerar ihop med strukturerade svar. `pause_turn` hanteras. Provad av ägaren 2026-12-03: fungerar.

### F-029 – Egen röst för prylen (Medel)
Ägarens önskemål 2026-12-02: en egen röst i ElevenLabs, inspirerad av GLaDOS men inte en kopia. Ägarens beskrivning: "Kvinnlig AI-röst, lugn och sval, lätt syntetisk, jämn intonation, torrt överlägsen med en antydan av ironi, talar svenska."
Plan: (1) ta fram tre röstförslag med ElevenLabs röstdesign (kostar krediter), med ägarens provmening på svenska; (2) spara den valda rösten i kontot och sätt `VOICE_ID` i `worker/wrangler.toml`; (3) personlighet i Claudes instruktioner enligt ägarens val.
Juridik: GLaDOS är en skyddad figur (Valve). Rösten beskrivs därför bara med egna egenskaper, utan namn, repliker eller efterlikning av originalet.
Personlighet: beslut 2026-12-02 (Q8): mellan – sval, torrt överlägsen, högst en ironisk vändning per svar, aldrig elak på riktigt, allvarlig vid allvarliga frågor.
2026-12-02: tre röstförslag framtagna med ägarens godkända provmening (ElevenLabs röstdesign, förslag g5HGWdM4WyxGX0w9gJFp, eBwh4Np6eq2rroq3gLy2, faIoLqkPNJIP0h4ob8wz). Ägaren 2026-12-02: ingen robotkänsla, och alla tre hade en ton av sexuell spänning som blir fel. Ny omgång med tydlig robotkänsla och utan sexuell spänning (l5g2laR7YWX187wsXgLL, WIvXCLQGJuFAulixC7PI, yMFO8gdtyI8dZkYx8d0o). Väntar på ägarens val. Idé om det fortfarande inte låter tillräckligt robotaktigt: ett robotfilter i prylen (ringmodulering), med valen av, lätt och stark i menyn.
Ägaren 2026-12-03: ingen av de sex fungerade som robotröst. Ny riktning: något liknande HAL. Gräns (juridik): HAL:s röst tillhör skådespelaren Douglas Rain och får inte kopieras eller härmas, och inga filmrepliker används. Vi skapar en egen röst med egenskaperna lugn, mjuk, mycket artig, långsamt och exakt uttal, nästan obehagligt sansad. Ägaren 2026-12-03: prova både manlig och kvinnlig (Q10), robotfilter ja (Q9, se F-030). Omgång 3, manlig: fHly9CTwd06AxHbceoBb, W4kj7UkJguebGEZFQFs2, IKu9VlLUHiSk7UkPxAXj. Omgång 4, kvinnlig: Tb8W7z08MImGYFdp8CQk, FUln1ZdheGysw50LR3lE, RsVyWxcNp1OIh28qc4Rj. Ägaren 2026-12-03: vill välja mellan förslag 7 (fHly9CTwd06AxHbceoBb), 9 (IKu9VlLUHiSk7UkPxAXj) och 11 (FUln1ZdheGysw50LR3lE). Förslag: spara alla tre i ElevenLabs-kontot och lägg ett menyval "Röst" i prylen.

- Klar 2026-12-03: tre röster sparade i ägarens ElevenLabs-konto: Prylen manlig 1 (fHly9CTwd06AxHbceoBb), Prylen manlig 2 (IKu9VlLUHiSk7UkPxAXj), Prylen kvinnlig (FUln1ZdheGysw50LR3lE). Menyvalet "Röst" i prylen skickar X-Voice, och Workern väljer bland `VOICES`. Personligheten "mellan" ligger i Claudes instruktioner. Provad av ägaren 2026-12-03: fungerar.

### F-026 – Ondskefullt ansikte (Låg)
Ägarens önskemål 2026-12-02: en fjärde stil som ser ondskefull ut. Skiss klar 2026-12-02 (stilen "Ond"). En skiss visas först på sidan "Prylens ansikten" (https://claude.ai/artifact/VafuJNaKCcJyDe39ERCFos) och byggs in i prylen efter ägarens ja.

- Klar 2026-12-03: stilen Ond i prylen (röda ögon med inåtsnedställda lock och smala pupiller). Provad av ägaren 2026-12-03: fungerar.

### F-027 – Retroansikte med stora pixlar (Låg)
Ägarens önskemål 2026-12-02: en stil byggd av stora pixlar, retroinspirerad. Skiss klar 2026-12-02 (stilen "Retro"), omgjord samma dag till fasta pixelbilder per känsla efter ägarens synpunkt. Godkänd 2026-12-03. Ordning i menyn: Retro före Ond. En skiss visas först på sidan "Prylens ansikten" och byggs in efter ägarens ja.

- Klar 2026-12-03: stilen Retro i prylen (fasta pixelbilder, flyttar sig hela pixlar, linjer som på en gammal skärm). Kommer före Ond i menyn. Provad av ägaren 2026-12-03: fungerar.

### F-030 – Robotfilter på rösten (Medel)
Ägarens beslut 2026-12-03 (Q9): ett filter i prylen som ger Claudes röst robotklang, som tillval.
- Klar 2026-12-03: ringmodulering plus kort kamfilter, bara på Claudes röst. Menyn har "Robotfilter: av/lätt/stark", och standard är lätt. Beräkningen är provad på datorn (ingen överstyrning). Byggd och publicerad, inte provad på prylen än.

### B-028 – Tunna sneda streck över ögonen när ögonlocken är halvstängda (Medel)
Rapporterat av ägaren med foto 2026-12-02. Ögonlocken ritades som två trianglar, och där de möts skymtade ögats glöd fram som en tunn linje (syns vid sömnig, arg, ledsen, nyfiken och tänker).
- Klar 2026-12-02: ögonlocket ritas som en rektangel plus en enda triangel för lutningen, så att det inte blir någon skarv. Byggd och publicerad, inte provad på prylen än.

### B-025 – Visir-ansiktet får svarta fläckar vid vissa känslor (Låg)
Hittat 2026-12-02 med sidan "Prylens ansikten" (https://claude.ai/artifact/VafuJNaKCcJyDe39ERCFos), som ritar som prylen. Ögonlocken ritas svarta. På Glöd och Bärnsten smälter de in i den svarta bakgrunden, men på Visir syns de som svarta fläckar på den gröna visiren (glad, ledsen, arg, nyfiken, tänker, sömnig). Rättning: rita ögonlocken i visirens färg och klipp dem till visiren.

- Klar 2026-12-02: ögonlocken ritas i visirens färg och håller sig inom visiren. Byggd och publicerad, inte provad på prylen än.

### F-024 – Visa eller dölja texten på skärmen (Låg)
Ägarens önskemål 2026-12-02. En inställning som döljer statustexten under ögonen, så att bara ansiktet syns. Valet sparas på prylen. Långtryck på skärmen betyder redan "prata", så förslaget är ett kort tryck. Felmeddelanden visas en kort stund även när texten är dold, så att fel inte går förbi obemärkt.
- Beslut 2026-12-02: kort tryck på skärmen och ett val i menyn.

- Klar 2026-12-02: kort tryck på ansiktet eller "Text: visas/dold" i menyn. Fel och instruktioner visas i 8 s även när texten är dold. Byggd och publicerad, inte provad på prylen än. Tillägg på ägarens begäran 2026-12-03: statussymbolerna (wifi, USB, batteri) syns bara när texten är på. Byggt och publicerat, inte provat på prylen än.

### F-023 – Skärmen vrider sig efter hur prylen står (Medel)
Ägarens önskemål 2026-12-02. Rörelsesensorn (QMI8658) känner av hur prylen står, och innehållet vrids i steg om 90 grader. Det går billigt: skärmkretsen vrider bilden själv, och pekytan räknas om på samma sätt. Waveshares kod för sensorn (Apache-2.0) kan återanvändas. Byte sker först när prylen har stått still i en annan riktning en kort stund, så att det inte fladdrar.
- Beslut 2026-12-02: alla fyra riktningar.

- Klar 2026-12-02: skärmen vrids när prylen stått still 0,7 s i ny riktning, inte när den ligger platt. Menyn har "Vrid skärmen: på/av" och "Kalibrera vridning" (håll upprätt, vrid sedan ett kvarts varv medsols), eftersom sensorns montering inte kan kontrolleras härifrån. Provad av ägaren 2026-12-02: upprätt och upp och ner blev rätt, men åt sidan blev det fel håll. Standardriktningen är därför ändrad (tecken −1). Kalibreringen i menyn rättar det direkt. Ändringen är byggd och publicerad men inte provad på prylen än.

### D-016 – Ansiktets design: egen originalfigur (Medel) – före F-009
EVE i WALL-E är en skyddad figur (Disney/Pixar). Ansiktet görs som en egen originaldesign i samma minimalistiska anda (t.ex. två lysande ögonformer), inte en kopia av EVE:s ögon, namn eller utseende. Ta fram 2–3 skisser som användaren väljer bland.

- Klar 2026-12-02: ägaren behåller alla tre stilarna (Glöd, Bärnsten, Visir) tills vidare. De byts i menyn.

### B-022 – Minustecknet på "Volym −" visas som en ruta (Låg)
Rapporterat av ägaren 2026-12-02 under körningen av B-021. Skärmens typsnitt saknade tecknet U+2212.
- Klar 2026-12-02: typsnitten är omgjorda med minustecken, tankstreck, typografiska citattecken, punkt (•) och €, så att Claudes svar också visas rätt. Byggd och publicerad, inte provad på prylen än.

### B-021 – Pipljud sprakar och inspelningen i ljudtestet är för låg (Medel)
Rapporterat av ägaren 2026-12-02. Testtonen sprakar, och det gör även pipet från Volym + och Volym − i menyn. Claudes röst och den egna inspelningen sprakar inte, men inspelningen är väldigt låg.
Slutsats: alla pipljud kommer från samma funktion (`audio_beep`), som körs i skärmens tråd och skapar tonen medan den spelas. Högtalaren och uppspelningen av strömmat ljud fungerar. Inspelningen är låg för att mikrofonförstärkningen (30 dB) är lägre än i Waveshares testprogram (max, cirka 37,5 dB), och för att inspelningen spelas upp utan förstärkning.
Rättning: skapa pipljud i ett eget ljudflöde (fasräknare, mjuk start och slut, lägre nivå), höj mikrofonförstärkningen och normalisera uppspelningen i ljudtestet. Kommer ut via OTA.
- Klar 2026-12-02: pipljud skapas färdigt i ett eget ljudflöde och spelas i ett svep, på lägre nivå (cirka −21 dBFS) och med mjuk start och slut. Mikrofonförstärkningen är höjd till 36 dB. Ljudtestet normaliserar inspelningen före uppspelning. Högtalaren stängs inte av av ett pip mitt i tal. Provad av ägaren 2026-12-02: pipljuden sprakar inte längre. Därmed fungerar även trådlös uppdatering (F-006) i praktiken. Uppföljningar samma dag på ägarens begäran: inspelningen höjs efter medelnivå med mjuk begränsare (cirka −12 dBFS, högst 28 dB). De första 60 ms tas bort, och DC-filter samt mjuk in- och uttoning tar bort klicket i början. Den sista delen är byggd och publicerad men inte provad på prylen än.

### F-008 – Röstkedja: håll in knappen och prata (Hög) – bygger på F-005, F-007
Håll knapp → ljud strömmas till Workern medan du pratar → tal-till-text (svenska) → Claude (kort, talvänligt svar på svenska) → text-till-tal strömmas tillbaka och spelas upp direkt. Skärmen visar lyssnar/tänker/pratar. Samtalet minns de senaste replikerna en stund. Minnesbudget: en TLS-anslutning åt gången, ljud i små ringbuffertar.

- Klar 2026-12-02. Provad av ägaren 2026-12-02: håll in BOOT, prata och få svar från Claude. Det fungerar.

### F-007 – Mellanserver: Cloudflare Worker (Hög)
`worker/` (TypeScript). Uppdateras från GitHub via Cloudflare Workers Builds. API-nycklar som Cloudflare-hemligheter. Kräver prylnyckel i varje anrop så ingen annan kan använda den. Svarslängd och antal anrop begränsas. Talar ett enkelt WebSocket-protokoll med prylen: rått 16 kHz-ljud in, ljud tillbaka – ingen omkodning i Workern (sparar CPU-tid) och ingen Opus-avkodning på prylen.
- Beslut 2026-12-02: ElevenLabs för tal (Q3), Claude Opus 5.5 på låg nivå (Q4).

- Klar 2026-12-02: servern prylen körs i Cloudflare på https://prylen.trythis.one. Provad av ägaren 2026-12-02: fungerar.

### B-020 – "Talsyntesen svarade inte" vid första samtalet (Hög)
Rapporterat av ägaren 2026-12-02. Tal till text och Claude fungerar, men text till tal misslyckas.
Orsak (hittad 2026-12-02): standardrösten `VOICE_ID` i `worker/wrangler.toml` är fel id (`EXAVITQu4vr4xnJBQwRF`). ElevenLabs standardröst Sarah har id `EXAVITQu4vr4xnSDxMaL` (kontrollerat i ägarens ElevenLabs-konto). ElevenLabs svarar då att rösten inte finns.
Rättning: byt till rätt id. Visa också ElevenLabs felkod i felmeddelandet på skärmen, så att nästa fel går att se direkt.

- Klar 2026-12-02: rätt röst-id, och felkoden visas nu på skärmen. Provad av ägaren 2026-12-02: fungerar.

### F-001 – Firmware-grund (Hög)
Eget ESP-IDF 5.5-program i `firmware/c6-lcd-1.54/` som återanvänder Waveshares BSP (Apache-2.0, licenstext behålls). Skärm (ST7789, LVGL med delbuffertar), touch, tre knappar, visar namn + version. Partitionstabell för 16 MB med två programplatser (för F-006) och plats för väckningsordsmodell (F-010). Byggs i GitHub Actions vid varje push; färdig fil sparas som byggresultat.
- Beslut 2026-12-02: eget program (Q1).
- Klar 2026-12-02: byggs i GitHub Actions, LVGL 9 (registret levererade 9 i stället för 8), svenska typsnitt. Inte provad på hårdvaran än.

### F-002 – Installationssida på GitHub Pages (Hög) – bygger på F-001
Statisk sida med ESP Web Tools: "Installera" i Chrome på Macen via USB (Web Serial, inga drivrutiner behövs för C6). Publiceras av samma Action som bygger. Kräver engångsåtgärden "GitHub Pages: källa GitHub Actions". Följer WEB.md-grunderna.
- Klar 2026-12-02: https://badbagel47.github.io/prylen/. Provad av ägaren 2026-12-02: installationen fungerar.

### F-003 – Spara och återställa fabriksprogrammet (Hög)
På installationssidan: (a) "Säkerhetskopiera" läser hela minnet (16 MB) från prylen och sparar filen på Macen – stannar där, kan innehålla wifi-lösenordet från fabrikstestet, läggs aldrig i repot; (b) "Återställ fabriksprogram" skriver Waveshares officiella fil (`ESP32-C6-Touch-LCD-1.54_FactoryOnly_20260529.bin`, fäst vid en viss version). Ska köras innan första egna installation.
- Klar 2026-12-02: säkerhetskopia av hela minnet, återställning från egen kopia och Waveshares fil (kontrollsumma låst). Inte provad med prylen än.

### F-004 – Inställningar via USB (Hög) – bygger på F-001, F-002
Wifi (Improv-protokollet, stöds av ESP Web Tools direkt efter installation) och senare prylnyckel till mellanservern, via sidan över USB. Värdena går bara mellan Chrome och prylen, sparas krypterat i prylens minne (NVS), aldrig i repot eller på nätet.
- Klar 2026-12-02: Improv-wifi i ESP Web Tools plus egen inställningsruta (wifi, serveradress, prylnyckel). Provad av ägaren 2026-12-02: wifi via ESP Web Tools fungerar. Inställningsrutan är inte provad än.

### F-005 – Ljudtest: mikrofon och högtalare (Hög) – bygger på F-001
ES7210 + ES8311 på samma I2S-buss, 16 kHz. Testläge: nivåmätare på skärmen när man pratar; håll knapp = spela in ~3 s till flash, släpp = spela upp. Ett testljud vid start. Bekräftar den otestade ljuddelen innan röstkedjan byggs.
- Klar 2026-12-02: Meny → Ljudtest. Inte provad på hårdvaran än.

### F-006 – Trådlösa uppdateringar (OTA) (Medel) – bygger på F-001, F-002, F-004
Prylen kollar en versionsfil på GitHub Pages, laddar ner ny version till den lediga programplatsen och startar om; startar den inte rätt går den tillbaka till förra versionen. Knapptryck eller meny för "Sök uppdatering".
- Klar 2026-12-02: kollar vid start och var 6:e timme, samt Meny → Sök uppdatering. Bekräftar ny version efter 30 s, annars återgång. Inte provad på hårdvaran än.

### F-009 – Animerat ansikte med känslor (Medel) – bygger på F-001
Enkel, egen robotfigur: lysande ögon på svart bakgrund som blinkar, tittar, ändrar form efter känsla (glad, nyfiken, tänker, ledsen, förvånad, sover). Ritas med vektorformer i LVGL (inga stora bilder i minnet). Kopplas till röstkedjan: Claude anger en känsla per svar. Rörelsesensorn kan ge reaktioner (skaka, luta).
- Se D-016 (originaldesign).
- Klar 2026-12-02: tre stilar (Glöd, Bärnsten, Visir) byts i Menyn. Inte provad på hårdvaran än.

### F-012 – Batterinivå och skärmsläckning (Låg) – bygger på F-001
Visa batterinivå, släck skärmen efter en stund, väck med knapp/rörelse.
- Klar 2026-12-02: dämpas efter 1 min, släcks efter 3 min. Batterivisning i menyn. Inte provad på hårdvaran än.

### D-015 – Integritet och regler för röstfunktionen (Medel) – före F-008
Röstinspelningar skickas till Cloudflare, taltjänsten och Anthropic. Privat bruk i hemmet omfattas i regel av GDPR:s undantag för privat verksamhet, men andra i hemmet eller gäster kan spelas in. Åtgärder att föreslå: mikrofonen aktiv bara när knappen hålls (och senare lokalt väckningsord), tydlig indikering på skärmen, välja tjänsteinställningar utan lagring/träning där det går, inga loggar av ljud i Workern. Ingen juridisk rådgivning – hänvisa till IMY vid behov. Användaren beslutar.
- Klar 2026-12-02: se docs/PRIVACY.md.

## Proposed runs

Ögonblicksbild 2026-12-19 – bygg alltid ett eget förslag från backloggen.
Prioriterat för: batteritid, säkra steg först.

- **A** – stark modell, hög nivå – Batteri steg 2: processorn sover mellan uppgifterna – väntar på mätningen av steg 1
  - F-070 (steg 2)
- Väntar på provning på hårdvaran: F-070 (steg 1), B-072, B-071, F-068, B-067, B-066, D-065 (6, 12, 13), D-065 (8, 10, 11), D-065 (4, 5), F-053, D-065 (3, 9), F-052, D-065 (1, 2, 7), B-060–B-064, F-059, F-058, F-056, F-057, F-054, B-050, B-051. Ägaren 2026-12-19: "vad jag kan se funkar allt jag testat" (vilka delar som provats är inte angivet, Q32).
- Parkerat: F-036 (timer), F-032 (Claude-sessioner på prylen), D-017 (EU-väg), F-010 (väckningsord), F-011 (Hue), F-013 (ESP-Mosaico), F-018 (ljudeffekter och musik)
