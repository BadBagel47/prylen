# HANDOFF

- Rules version: 1.18 (agent-rules), adapted 2026-12-19 (previously 1.14)
- Inventory: 2026-12-02 (repo was empty: no branches, PRs or issues; nothing sensitive found)
- Project language: English for code, comments, commits and README. Swedish for everything the user sees: the assistant's voice, on-screen text and the install page.
- Backlog: [BACKLOG.md](BACKLOG.md) · Hardware: [docs/HARDWARE.md](docs/HARDWARE.md) · Voice setup: [docs/SETUP.md](docs/SETUP.md) · Privacy: [docs/PRIVACY.md](docs/PRIVACY.md)

## Current state
Groups A–F ran 2026-12-02. Firmware, install page and Worker are built; the install page is published at https://badbagel47.github.io/prylen/. Nothing has been tried on the hardware yet.
Next: the user (1) backs up the factory firmware, (2) installs Prylen, (3) runs the audio test, (4) does the Cloudflare one-time steps in [docs/SETUP.md](docs/SETUP.md), then reports what the screen shows. Fix findings as B- items.

Technical notes:
- LVGL 9 is used: the component registry delivered LVGL 9.6 even when 8.4 was requested. `firmware/c6-lcd-1.54/dependencies.lock` pins all component versions.
- Local build: Docker `espressif/idf:v5.5.1` with the session proxy (needs `--network host`, the CA bundle and `HTTPS_PROXY`). After adding source files run `idf.py reconfigure` (files are globbed).
- Version = `0.1.<GitHub run number>`, written by the workflow. OTA compares versions numerically.
- Wi-Fi setup without a cable (F-048): device AP + page at http://192.168.4.1 (main/setup.c).
- Screen code (D-065 point 14): one file per screen (main/ui_*.c), core in ui.c, shared declarations in ui_int.h. A new screen gets its own ui_<name>.c and a line in forget_temp_screen() in ui.c.
- Worker endpoints: POST /talk (voice turn; streamed frames with X-Stream: 1, F-052), POST /say (F-057; also fills the pre-recorded lines in flash, D-065), POST /feed/:token, POST /screen/register and GET /screen WebSocket (F-014, Durable Object SCREENS), GET / (status).
- USB protocol: Improv serial (ESP Web Tools) plus text lines `prylen info|wifi|wifidel|server|key|check|reboot` (see `main/serial.c`).
- Talk button: BOOT (GPIO9), or long-press on the face. PLUS (GPIO18) switches screens. Swipe left/right switches apps (Assistent, Klocka, Orakel), swipe up on the face opens "Senaste svar", swipe down opens Snabbval (volume, brightness, text).

## Goals (user's order)
1. Build in GitHub Actions and an install page (GitHub Pages) where the user flashes the device from Chrome on a Mac over USB, with no local installs. Then over-the-air updates if possible.
2. Voice with Claude: hold a button and talk. Chain speech-to-text → Claude API → text-to-speech via a middle server (Cloudflare Worker deployed from GitHub). Swedish. ElevenLabs is a possible speech service.
3. (Missing in the user's list – asked 2026-12-02; Hue was parked the same day.)
4. Later: local wake word (WakeNet9s).
5. Assistant with an animated face showing emotions, simple, in the spirit of EVE from WALL-E (must be an original design, see D-016).

Later ideas: ESP-Mosaico (ESP32-S31) in its own folder (F-013). Bricks on Prylen (F-014) is now a proposal with a plan.

## Way of working
- The user does not code. The user tests on the hardware and describes or photographs what is shown. Every run that changes firmware ends with a short test script for the user: what to click, what should be seen.
- Everything is installed from the browser (Chrome on Mac, Web Serial). No local toolchains for the user.

## Publishing
- Firmware + install page: `.github/workflows/build.yml` builds with ESP-IDF 5.5.1 on every push to main that touches `firmware/`, `web/` or `scripts/`, assembles the site with `scripts/build-site.sh` and deploys to GitHub Pages: https://badbagel47.github.io/prylen/. Devices update themselves from `firmware/c6-lcd-1.54/ota.json` there.
- Middle server: Cloudflare Worker `prylen` in `worker/`, built by Cloudflare Workers Builds (shared build token) once the owner has connected it ([docs/SETUP.md](docs/SETUP.md)). Address https://prylen.trythis.one, wired from trythis-infra; no workers.dev. Check locally with `npm run check` in `worker/`.
- Agent pushes directly to `main` (works, verified 2026-12-02). Automatic merge is not needed.

## Decisions
- 2026-12-19: The Worker never changes `system` or `tools` between rounds of one reply (Claude Opus 5.5 preserved thinking); per-round information goes in tool results or appended messages.
- 2026-12-19: Robot voice F-055: the owner chose C (vocoder); the voice-lab page rostlabb-k7q3 stays published.
- 2026-12-02: No secrets in the repo. Wi-Fi password and Hue key are entered on the device and stay there. API keys are Cloudflare secrets on the Worker.
- 2026-12-02: Middle server is a Cloudflare Worker updated from GitHub.
- 2026-12-02: Install over USB from Chrome on the Mac; no local installations.
- 2026-12-02: ESP-Mosaico goes in the same repo, own folder.
- 2026-12-02: Keep the factory firmware recoverable (user wish).
- 2026-12-02 (Q1): Own ESP-IDF firmware built on Waveshare's BSP (Apache-2.0). xiaozhi-esp32 is only a reference.
- 2026-12-02 (Q2): Swedish for on-screen text and the install page. Code, comments, commits and README in English.
- 2026-12-02 (Q3): ElevenLabs for both speech-to-text and text-to-speech.
- 2026-12-02 (Q4): Claude Opus 5.5 at low effort for the assistant.
- 2026-12-02: Hue (F-011) parked for now. Focus: being able to talk with Claude.
- 2026-12-02: Keys and Cloudflare (Worker publishing, address, secrets) are handled centrally by the INFRA session/repo (trythis-infra); addresses and DNS are only wired from trythis-infra, so all repos and keys are tracked in one place. Do not set up Cloudflare or keys from this repo. Setup steps: docs/SETUP.md. Worker settings: Workers Builds with the shared build token, `workers_dev = false`, `preview_urls = false`, no routes; own Anthropic workspace and ElevenLabs key with spending caps; key names registered in trythis-infra/NYCKLAR.md.

- 2026-12-02 (owner, Q11 in trythis-infra): prylen uses Anthropic and ElevenLabs in the USA for now (Anthropic's API only offers workspace region "us"; ElevenLabs EU storage needs Enterprise). EU preferred later: D-017.
- 2026-12-02: Keep all three face styles for now (D-016). Sound effects and music parked (F-018). Auto-rotate in all four directions (F-023). Hide text with a short tap and a menu option (F-024).
- 2026-12-02 (Q8): Prylen's personality is "middle": cool, dryly superior, at most one ironic turn per reply, never truly mean, serious for serious questions (F-029). The voice is described only by its own traits, never as a copy of GLaDOS.
- 2026-12-03: No wake word for now (F-010 parked).
- 2026-12-19 (Q26): INFRA is asked to put the zone's free rate-limiting rule in front of prylen.trythis.one/feed/* (F-014).
- 2026-12-05: Dates on the device are written as ISO dates (YYYY-MM-DD) with a 24-hour clock (owner).
- 2026-12-04 (Q24): The oracle ball (F-057) uses a fixed list of answers, spoken via the server.
- 2026-12-03 (Q21): Wi-Fi without a cable through the device's own temporary access point with a QR code and a setup page (F-048).
- 2026-12-03 (Q20): Long replies scroll while spoken, and swipe up on the face opens "Senaste svar" (F-046).
- 2026-12-03 (Q19): Show used quota in the menu (F-044). Claude: the Worker estimates cost from response usage (no admin key). ElevenLabs: read subscription usage with the existing key which INFRA confirmed 2026-12-03 has "User: Access" (ElevenLabs has no separate read level for User); noted in trythis-infra/NYCKLAR.md.
- 2026-12-03 (Q18): In the clock app the screen stays dimmed instead of turning off while on the charger; on battery it turns off as before (F-042).

## One-time actions
| Action | Status | Why |
|---|---|---|
| Enable GitHub Pages with source "GitHub Actions" (Settings → Pages) | Done 2026-12-02 (user) | Needed for the install page |
| Cloudflare account + connect repo with Workers Builds (root `worker/`) | Pending (owner), steps in docs/SETUP.md (decided with INFRA) | Worker updates itself from GitHub; no Cloudflare token in GitHub |
| API keys as Cloudflare secrets (Anthropic, speech service), plus a device key | Pending (owner), steps in docs/SETUP.md (decided with INFRA) | Keys never pass through the repo or the chat |
| Spending limit on the Anthropic and speech-service accounts | Pending (owner), steps in docs/SETUP.md (decided with INFRA) | Caps cost if the device key leaks |
| Workflow files: can the agent push `.github/workflows/`? | Works (2026-12-02) | |
| Web search allowed for the Anthropic workspace prylen (Console) | Pending (owner), only if prylen says it cannot search | F-031 |

## Security settings (checked 2026-12-19, rules 1.15)
- Dependabot security updates on, secret scanning with push protection on, CodeQL runs on pushes (Analyze checks present). Open Dependabot alerts: 0. Code-scanning and secret-scanning alerts cannot be read from this environment (403 through the integration/proxy).

## Environment limitations (2026-12-02, cloud session)
- GitHub: repo contents read/write OK (admin), workflow files can be pushed. Actions API and Pages API are blocked through the session proxy; CI status can be read via `repos/BadBagel47/prylen/commits/<sha>/check-runs`.
- No access to the hardware: everything on the device is verified by the user.
- Docker (start `dockerd` first), Node 22 and Python 3 exist; the ESP-IDF Docker build works. Raw files from some other GitHub repos are blocked; `git clone` works.

## Pending adaptation
- 1.1 Web basics (WEB.md points 3–9 added in rules 1.15–1.17) for the install page and the phone Wi-Fi page: shared look/theme choice (base design or own, point 9), symbols at the right height, numbers and words, mobile basics, tap targets and reduced motion, and the professional UI/UX bar. Changes the product, so it waits for the owner's approval (shown 2026-12-19).

## Latest entries
- 2026-12-19: Run A: F-070 step 1. ui.c panel_rest(): panel SLPIN + LVGL invalidation off + refresh timer 500 ms when the backlight reaches 0, woken in set_brightness before the light comes up; face tick 500 ms while dark; orient polls 1 s while dark; audio.c switches the speaker amplifier (GPIO15) off 0.3 s after the last sound and powers the ES7210 down via bsp_codec_mic_power() unless the mic task or the sound test is recording; NVS "bat_save" (default on): on battery dim 30 s, dark 90 s. Not yet tried on the hardware.
- 2026-12-19: Run A: B-072 + B-071 (Worker only). The system prompt is built once per question (Opus 5.5 binds thinking to the exact system text; rebuilding it between tool/pause rounds gave 400 "thinking block bound to a different conversation" and made Claude remove a reminder it had just set). Reminder tool results say the reminder is new; remove numbers refer to the snapshot list; a thinking-binding 400 is retried once with thinking stripped; Claude error messages are logged. Mock-tested (test3.mjs in the session, not in the repo).
- 2026-12-19: Owner tried 0.1.39: the robot voice works better (B-069, F-055 verified on the hardware). Likely cause was CPU time in the first vocoder version.
- 2026-12-19: Run A: B-069. vocoder.c now reads the carrier bands from vocoder_table.h (generated by scripts/gen_vocoder_table.py with the lab's scipy filters; 20 x 1160 int16 in flash) and filters the voice with Q30 mulh biquads: 39 instead of 74 instructions per band and sample (objdump). voice.c play_task records gaps (speaker ran dry > 3 ms), robot-voice CPU share, input peak and knee hits for the last reply; shown in Om prylen. Not yet tried on the hardware.
- 2026-12-19: Run A: F-055 step 2. main/vocoder.c (20-band channel vocoder, Q28 band-pass biquads, 110 Hz saw carrier + 6 % noise, two one-pole envelopes at 64 Hz, fixed gain measured on the lab sentence) replaces the ring/comb robot filter in audio.c; NVS "robot" is now 0/1 (old 2 means on). About 94 instructions per band per sample (objdump), roughly a fifth of the CPU while speaking; not measured on the device. Sample of the device version on the voice-lab page as C2.
- 2026-12-19: Owner tested on the hardware: "everything I tested works" (which parts not stated, Q32). F-055: owner chose C; the vocoder recipe from the lab script is written into BACKLOG F-055.
- 2026-12-19: Run A: F-068 (bricks.c parses the optional "colors" and player "color"; bricks_ui.c draws them, new layout, new font fonts/font_score_44.c: Montserrat SemiBold 44 px digits + U+2009 from @fontsource/montserrat 5.3.1 woff, OFL) and the per-IP limit on /feed switched on ([[ratelimits]] FEED_LIMIT, namespace_id "1001" from INFRA, 20 per 10 s). Not yet tried on the hardware.
- 2026-12-19: INFRA approved the rate-limit binding for /feed: namespace_id "1001" (noted in trythis-infra NYCKLAR.md); free-plan availability not confirmed in the docs, needs wrangler 4.36+. Bricks proposed F-068 (piece colours from the optional "colors" field, spacing, long scores).
- 2026-12-19: Run A+B: B-067 (running Bricks summaries count as activity while the Bricks screen shows) and D-065 point 14: ui.c split into ui.c (core: status text, brightness, apps, gestures, refresh, init), ui_style.c (make_screen, make_button, labels, section columns), ui_clock.c, ui_oracle.c, ui_hist.c, ui_wifi.c, ui_bricks.c, ui_intro.c, ui_menu.c; shared state and helpers in ui_int.h. Code lines identical to before (checked), only moved; state used by one screen lives in that file. Not yet tried on the hardware.
- 2026-12-19: Run A: B-066 (the game also takes over from the Bricks pairing screen; Q31 unanswered, recommendation kept: not from the menu) and F-014 rest: Bricks line in Om prylen (bricks_status_text), per-IP limit on /feed in the Worker using an optional rate-limit binding FEED_LIMIT (20 per 10 s, 429 before the Durable Object). The binding is not in wrangler.toml yet: INFRA was asked for approval and a namespace_id. Not yet tried on the hardware.
- 2026-12-19: F-014 works on the hardware (owner via the Bricks session; first try showed nothing because the device was in its menu). INFRA: no zone rate-limit rule for /feed (owner kept "Leaked credential check", infra Q49 A); a per-IP limit in the Worker (e.g. 20 per 10 s) is proposed as the next run.
- 2026-12-19: B-066 filed: the owner stayed on the "Koppla Bricks" QR screen, which the match does not take over. Likely why nothing showed (Bricks F-083 reports "delivered"); the owner tests with Klar first. No code changed.
- 2026-12-19: Run A: D-065 points 6, 12, 13. Worker system prompt gets DEVICE_GUIDE (keep in step with ui.c) and TONE_EXAMPLES. Install page: checklist with ticks (localStorage key prylen-steps for steps 1, 2, 5), glossary for the English ESP Web Tools dialogs, plain USB error texts, step 5 runs the new serial command `prylen check` (POST /say with an empty text: 400 = key ok, 401 = wrong key; costs nothing). Phone Wi-Fi page: show password, result polled from GET /status. Not yet tried on the hardware.
- 2026-12-19: Run A: D-065 points 8, 10, 11. Eyes use a damped spring (face.c spring()), micro saccades and occasional double blinks; the backlight fades (ui.c fade_cb, s_brightness is the target); first-time introduction (NVS key "intro", also under Om prylen); faces skip drawing while the screen is dark (ui_screen_dark); face_sound.c uses a sine table (fsin/fcos) and fexpn; Om prylen shows the face frame rate and render time. Not yet tried on the hardware.
- 2026-12-19: Run A: D-065 points 4 and 5. Caption: status text max three lines on a dark plate (replies bright, alerts amber, hint dim), scrolls line by line. Pre-recorded lines: main/clips.c keeps the oracle answers and five system lines as PCM in the "storage" partition (160 KB slots, NVS keys cl_v, cl<i>, ch<i>), downloaded via POST /say when idle; a shared net lock (net_take/net_give) makes the download give way to a voice turn, and Bricks stays closed meanwhile. Not yet tried on the hardware.
- 2026-12-19: Run A+B: D-065 points 3 and 9 (menu hub with sections built on demand, quick panel on swipe down, face picker, accent from the face, app dots) and F-053 (reminder tools on the Worker when the device sends X-Reminders; 'M' frames; reminders.c keeps up to eight in NVS and fires them). Not yet tried on the hardware.
- 2026-12-19: Run A+B: D-065 points 1, 2, 7 and F-052 (streamed replies: frames E/R/A/C/V/K/X/Z when the device sends X-Stream: 1), F-014 Prylen side (Durable Object ScreenFeed, /feed/:token, /screen/register, /screen WebSocket; device bricks.c and bricks_ui.c). Owner still has to set SCREEN_FEED_URL in BadBagel47/bricks. Not yet tried on the hardware.
- 2026-12-19: Regelkoll: adapted to agent rules 1.18 (from 1.14): CLAUDE.md pointer added, security settings checked, web basics put under Pending adaptation. The session's designated work branch ccr-bf9e0a06-m6wj7x has no claude/ prefix (set by the environment).
- 2026-12-19: Run A: B-060..B-064 fixed (0.1.28). Built by CI only: Docker Hub returned 429 for espressif/idf:v5.5.1 after the container restart, so no local build. After a worker restart, start containerd first, then dockerd --containerd=/run/containerd/containerd.sock.
- 2026-12-19: The Bricks session (session_019KYzrAhZhPUsFoNjgC2bJ8) reported Bricks' side of F-014 done (Bricks F-083, ADR 0013: generic external-screen feed, off until the owner sets SCREEN_FEED_URL). F-014 is back under Öppna with a receiver plan (Durable Object per token, hibernating WebSocket to the device). Replied to the Bricks session; waiting on the owner's go and an INFRA question about the Durable Object binding.
- 2026-12-10: Sent INFRA a status line for the owner's project overview (Q30): 0.1.27 published; waiting on the owner for the next run choice, a hardware test of the sound faces and Orakel, and a voice-lab pick.
- 2026-12-09: INFRA asked (for the owner) whether this session needs direct access to prylen.trythis.one past the Sweden block. Answered no: the Site status workflow covers publish checks, and /talk and /say need the device key, which this session does not hold.
- 2026-12-06: F-059 particle sphere face (SOUND_SPHERE in face_sound.c, 200 Fibonacci points). Not yet tried on the hardware.
- 2026-12-05: F-058 restart date and time in the menu (boot time = now minus uptime, once SNTP has set the clock). Not yet tried on the hardware.
- 2026-12-04: Run A+B: F-056 six sound faces (main/face_sound.c, culled per draw strip via layer->_clip_area) and F-057 oracle app (shake detection in orient.c, POST /say on the Worker, voice_say in voice.c). Not yet tried on the hardware.
- 2026-12-04: Run C: F-054 Whisper comparison (Workers AI binding in wrangler.toml; header X-Compare-Stt; menu "Jämför tolkning"; both transcripts in Senaste svar). Not yet tried on the hardware.
- 2026-12-04: INFRA approved a Workers AI binding for F-054 in worker/wrangler.toml (no key; free plan 10k Neurons/day, calls are refused above it). If the Workers Build fails on AI permissions, the owner asks INFRA to add Workers AI (Read) to the shared build token.
- 2026-12-04: Run A: B-051 sticky charging detection (two-sample steps, full voltage, falling trend), B-050 low-battery warning at ~10 %, deep sleep below 3.40 V with a 60 s timer check (power_boot_check first in app_main), RTC_NOINIT diagnostics for unexpected restarts shown in the menu, counter reset button. Not yet tried on the hardware.
- 2026-12-04: B-049 closed (battery reading plausible: 95 % while charging; 3.21 V was a truly empty battery). B-050 (restart loop on empty battery) and B-051 (brownout restart on the charger) proposed; owner said wait.
- 2026-12-03: Owner verified F-048 on the hardware (added a network via the QR code).
- 2026-12-03: Run A: F-048 Wi-Fi setup without a cable: setup.c (APSTA access point Prylen-XXXX with random WPA2 password, captive DNS, esp_http_server page to add/remove networks), QR screen (LV_USE_QRCODE) and "Sparade wifi" screen in the menu; auto-opens when nothing is saved. The join loop pauses while the AP runs. Not yet tried on the hardware.
- 2026-12-03: Owner verified F-044 (quota in the menu), F-045 (brightness), F-042 (clock on the charger) and F-039 (battery drain) on the hardware. No open items.
- 2026-12-03: Owner verified F-046 and B-047 (scrolling replies, Senaste svar) on the hardware with 0.1.19.
- 2026-12-03: B-047: the status buffer was 160 bytes, so replies were cut and never scrolled; now 1024. A host LVGL simulator (same LVGL source and sdkconfig, renders PNGs) confirmed the scroll logic; build recipe: compile managed_components/lvgl__lvgl/src with -DLV_CONF_SKIP -DLV_CONF_KCONFIG_EXTERNAL_INCLUDE='"sdkconfig.h"' -I build/config.
- 2026-12-03: Run A: F-046 long replies scroll with playback progress (status text in a clipping box), swipe up on the face opens "Senaste svar" (built on demand, deleted on leave). Not yet tried on the hardware.
- 2026-12-03: Run A: F-044 used quota in the menu (Worker headers X-Cost-Usd-Micro and X-Voice-Usage; device sums Claude cost per month in NVS), F-045 max and dimmed brightness settings. Not yet tried on the hardware.
- 2026-12-03: Owner verified B-043 (charging detection and battery indicators) on the hardware. INFRA messaged about the ElevenLabs key permission for F-044. F-045 (max brightness setting) added.
- 2026-12-03: Run A+B: B-043 battery reading fixed (Waveshare's ADC mapping skipped GPIO0 on the C6, so the voltage was always the 4.2 V fallback), F-042 clock stays dimmed on the charger, F-039 drain estimate in the menu. Charging is inferred (no charge pin): voltage jump/trend, USB host, or full cell. Not yet tried on the hardware.
- 2026-12-03: Owner verified F-040 (BOOT stops playback) on the hardware.
- 2026-12-03: F-040 BOOT stops playback (hold to listen again), B-041 no "Text" flash at start, clock day and date on two lines (D-035). Not yet tried on the hardware.
- 2026-12-03: Run A–D: F-033 Wi-Fi feedback, F-034 up to 5 saved networks (strongest known wins), D-035 apps (Assistent, Klocka; swipe; menu from any app; memory line; SNTP), F-038 restart reason and quiet restarts. Not yet tried on the hardware.
- 2026-12-03: Owner said "använd kontrollflödet": trythis-status attached; Site status for prylen.trythis.one passed ("prylen: redo", run 47013121258). B-037 fixed.
- 2026-12-03: Owner verified on the hardware: the three voices, the Retro and Ond faces, and web search work (F-029, F-027, F-026, F-031). Backup on the install page (B-019) not yet retested.
- 2026-12-03: INFRA reports prylen.trythis.one is wired and the owner has seen "prylen: redo". Approved by the owner 2026-12-03: check the address from GitHub despite the Sweden block via the "Site status" workflow, which moved 2026-12-03 to the private repo BadBagel47/trythis-status (rules in its AGENTS.md: only start the workflow); it only reads GET /.
- 2026-12-03: Run A–D: faces Retro and Ond (F-027, F-026), own voices with a menu choice and personality "middle" (F-029), web search with an on/off menu setting (F-031; emotion now a leading tag, not structured output), backup on the install page at 115200 baud in 1 MB pieces with retries (B-019). Not yet tried on the hardware.
- 2026-12-02: Run A–C (owner): B-021 follow-up merged from `claude/b021-louder-wip`, F-023 auto-rotate (QMI8658, LVGL software rotation, calibration in the menu), F-024 hide text (short tap or menu; alerts stay visible), B-025 Visir lids, B-028 lid seam. Not yet tried on the hardware. The merged branch `claude/b021-louder-wip` could not be deleted from this environment (push --delete is cut off); it is fully merged and may be removed.
- 2026-12-02: B-021 verified by the owner (no more crackle) after an over-the-air update to 0.1.4, so OTA (F-006) works on the hardware.
- 2026-12-02: Voice chain works end to end on the hardware (owner): hold BOOT, talk, Claude answers with ElevenLabs voice via https://prylen.trythis.one. B-020 (wrong default voice id) fixed on the way.
- 2026-12-02: First hardware test (owner, guided by the INFRA session): installation from the install page (ESP Web Tools, Erase) and Wi-Fi via Improv work. Backup (step 1) failed, see B-019; skipped. Cloudflare and keys not done yet.
- 2026-12-02: INFRA answered (trythis-infra F-015) and the owner approved it there ("Kör f15 rek", verified in the INFRA session). Decided: Workers Builds with the existing shared build token; `workers_dev = false` and `preview_urls = false`, no routes in wrangler.toml; address prylen.trythis.one wired from trythis-infra (Sweden-only IP block, no browser challenge, so the device gets through from Sweden); the owner enters secret values directly in Cloudflare; key names are registered in trythis-infra/NYCKLAR.md; own Anthropic and ElevenLabs keys for prylen with spending caps. wrangler.toml and docs/SETUP.md updated accordingly.
- 2026-12-02: Checked the schematic: on/off on the middle key is pure hardware (U3 + Q5), no firmware feature needed. Noted in docs/HARDWARE.md.
- 2026-12-02: Run A–F: firmware (F-001, F-004, F-005, F-006, F-008, F-009, F-012), install page + Actions (F-002, F-003), Worker (F-007), privacy notes (D-015). Not yet tried on the hardware.
- 2026-12-02: Repo set up per agent rules 1.14: AGENTS.md, HANDOFF.md, BACKLOG.md, docs/HARDWARE.md. Researched the board, factory firmware, wake word support and memory limits.
