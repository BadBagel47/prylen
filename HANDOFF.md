# HANDOFF

- Rules version: 1.14 (agent-rules), adapted 2026-12-02
- Inventory: 2026-12-02 (repo was empty: no branches, PRs or issues; nothing sensitive found)
- Project language: English for code, comments, commits and README. Swedish for everything the user sees: the assistant's voice, on-screen text and the install page.
- Backlog: [BACKLOG.md](BACKLOG.md) · Hardware: [docs/HARDWARE.md](docs/HARDWARE.md)

## Current state
Run of groups A–F started 2026-12-02 (session branch ccr-bf9e0a06-m6wj7x, pushing to main).

## Goals (user's order)
1. Build in GitHub Actions and an install page (GitHub Pages) where the user flashes the device from Chrome on a Mac over USB, with no local installs. Then over-the-air updates if possible.
2. Voice with Claude: hold a button and talk. Chain speech-to-text → Claude API → text-to-speech via a middle server (Cloudflare Worker deployed from GitHub). Swedish. ElevenLabs is a possible speech service.
3. (Missing in the user's list – asked 2026-12-02; Hue was parked the same day.)
4. Later: local wake word (WakeNet9s).
5. Assistant with an animated face showing emotions, simple, in the spirit of EVE from WALL-E (must be an original design, see D-016).

Later ideas: ESP-Mosaico (ESP32-S31) in its own folder (F-013); show next/held piece from Bricks in 1 Player (F-014).

## Way of working
- The user does not code. The user tests on the hardware and describes or photographs what is shown. Every run that changes firmware ends with a short test script for the user: what to click, what should be seen.
- Everything is installed from the browser (Chrome on Mac, Web Serial). No local toolchains for the user.

## Publishing
- Firmware: built by GitHub Actions (ESP-IDF 5.5), published to GitHub Pages together with the install page (ESP Web Tools). Not set up yet (F-001, F-002).
- Middle server: Cloudflare Worker in `worker/`, deployed by Cloudflare Workers Builds from this repo. Not set up yet (F-007).
- Agent pushes directly to `main` (works, verified 2026-12-02). Automatic merge is not needed.

## Decisions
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

## One-time actions
| Action | Status | Why |
|---|---|---|
| Enable GitHub Pages with source "GitHub Actions" (Settings → Pages) | Pending (user) | The agent's API access to Pages is blocked; needed for the install page |
| Cloudflare account + connect repo with Workers Builds (root `worker/`) | Pending, group D | Worker updates itself from GitHub; no Cloudflare token in GitHub |
| API keys as Cloudflare secrets (Anthropic, speech service), plus a device key | Pending, group D | Keys never pass through the repo or the chat |
| Spending limit on the Anthropic and speech-service accounts | Pending, group D | Caps cost if the device key leaks |
| Workflow files: can the agent push `.github/workflows/`? | Unknown, check in group A | If refused, the user adds them once via github.com |

## Environment limitations (2026-12-02, cloud session)
- GitHub: repo contents read/write OK (admin). Actions API and Pages API are blocked through the session proxy, so the agent cannot read CI run status or enable Pages directly; check via commit status or ask the user.
- No access to the hardware: everything on the device is verified by the user.
- Docker, Node 22 and Python 3 exist in the container; a local ESP-IDF build (Docker image) is untested.

## Pending adaptation
None.

## Latest entries
- 2026-12-02: Repo set up per agent rules 1.14: AGENTS.md, HANDOFF.md, BACKLOG.md, docs/HARDWARE.md. Researched the board, factory firmware, wake word support and memory limits.
