# X3 Sim apps on CrossPoint: port status

The X3 Sim (`~/workspace/x3-simulator`) is an iOS reference model of 36 apps for the Xteink X3. This
fork brings them to the real device as CrossPoint activities under `src/activities/apps/`, reachable
from the home screen's **Apps** entry. The device is an ESP32-C3 at 160 MHz with about 380 KB of
usable RAM, no PSRAM, one 1-bit framebuffer (52 KB), fast partial refreshes of a few hundred
milliseconds and a 1-2 s full refresh. That rules some apps out and reshapes others.

## Conventions kept from the simulator

- Two rockers: the four front buttons are read by physical position (B1|B2 left rocker, B3|B4
  right rocker), bypassing CrossPoint's logical remap; the side keys are S1 (upper, OK) and S2
  (lower, Back). Holding S2 for 500 ms always returns to the home screen (`X3AppActivity`).
- Players are told apart by line style (solid, dashed, dotted, dash-dot) and dot fill, not colour.
- Scattered-point boards use reading-order cursor navigation (`axiom::navNext`).
- Setup rows: B1/B2 change the value, B3/B4 move between rows, S1 starts.

## Status by app

| App | Status | Notes |
| --- | --- | --- |
| Sudoku | **Ported** | Generator with uniqueness check runs on-device (Hard takes a few seconds, shown as "Generating…"). Game in progress saved to the SD card. Pencil pad, conflicts, digit strip. |
| 2048 | **Ported** | Best score saved. Tiles shaded by value; big digits are scaled glyphs. |
| Four Row | **Ported, optimised** | Bitboard engine kept. Transposition table shrunk from 1-32 MB to a 24 KB table allocated only during a Hard search; Medium is 4-ply (was 5); Hard is iterative deepening under 1.5 s (reaches roughly 7-9 ply on the C3 instead of ~19). |
| Mines | **Ported, reduced** | Easy/Medium/Hard boards, flags, chords, best times. The no-guess solver is not ported: its frontier enumeration is far too slow for the C3 and needs tens of KB of working memory. Boards are random with a safe first cell. |
| Shortest Route | **Ported, reduced** | Puzzle mode's exact solver (Held-Karp) needs 2^(n-2)·(n-2) floats, so the puzzle is capped at 10 dots on-device (18 in the simulator); if the 10 KB table cannot be allocated the result is shown without the comparison. Vs computer and pass-and-play up to 20 dots. |
| Outbid | **Ported** | Full computer model (fair-share ratios, softmax). |
| Enclosure | **Ported, reduced** | Fixed-capacity game state (24 points, 80 lines, 40 shapes) so it copies onto the heap for the AI. Hard looks two replies ahead for only the five best moves and four best replies (the simulator searches wider); expect 1-4 s of thinking on 18-24 points. Shapes: yours solid, the other side's outlined. |
| The Odds | **Ported** | Exact binomial, log-odds scoring, 200 played-out runs drawn instantly (no animation on e-ink). Puzzle, vs computer, pass-and-play. |
| Chess | Portable, not yet | Engine (alpha-beta, piece-square tables) fits; Hard's 4-ply search with quiescence must be time-boxed on the C3 and run on the main loop. |
| Checkers | Portable, not yet | Same as Chess; 5-6 ply Hard needs a time box. |
| Hearts / Spades | Portable with cuts | Rules and bots fit. The ~150 ms Monte Carlo refinement in Hearts must drop to a handful of samples or be removed; otherwise straightforward. |
| Cribbage | Portable, not yet | Rules, AI and the 11-page tutorial text fit in flash. |
| Dynasties | Portable, not yet | Card data and AI are small; the draft screens need a compact layout for 528 px. |
| Stacker | **Not viable as designed** | Needs 15 Hz partial refresh and sub-100 ms input latency. The X3 panel's fast refresh is ~300 ms, so pieces cannot fall smoothly; the Calm/turn-based variant the simulator already has for Bricks would be the model, but gravity-driven play is out. |
| Bricks | **Not viable** | Real-time ball physics at 15 Hz; only the "Calm" turn-based mode could be adapted, and it would still refresh the whole ball path every move. |
| Reading (daily plan) | Portable, next priority | Wi-Fi + HTTPS exist in CrossPoint (SecureNet, JsonSax). Needs: ESV/API.Bible requests, the 7-day offline cache on the SD card (480-verse ESV cap), four tracks, and the reader pagination (CrossPoint's text layout can be reused). This is the app Ryan wants on hardware most. |
| Bible (free browsing) | Portable, after Reading | Same network and text path as Reading; live-fetched chapters, no storage. |
| Verse / Memorize | Portable | Public-domain WEB verse library is a few KB; trivial once a text screen exists. |
| Bible Trivia | Portable | 758 questions ≈ 150 KB of flash as `const` data; fine (16 MB flash). |
| Letters / Learn / Math | Partly | Logic ports; the picture words use SF Symbols in the simulator and need small bitmaps drawn for the device. Memory match works as-is. |
| Weather | Portable with care | Wi-Fi fetch of Open-Meteo JSON through JsonSax (streaming parser, no big buffers); CrossPoint's scope discourages background network, so fetch only on open/refresh. |
| Photo Frame | Reduced | CrossPoint already renders BMP; JPEG decode exists (JPEGDEC) but full-screen dithering of photos needs the single framebuffer only, so it is feasible for BMP/JPEG up to panel size. Timed changes would need the auto-sleep rules relaxed. |
| Clock / Focus timer | Portable | RTC is available (`Rtc`); a ticking display must use partial refreshes once a minute (clock) or second (timer) and prevent auto-sleep. |
| Pixel Pad | Portable | 24×24 grid, trivial. |
| Pet | Portable | Sprite data is small; needs a wall-clock hook for hunger/sleep. |
| Stats / Settings | Fold into CrossPoint | Per-game bests live in `X3AppsStore`; a Stats screen can read it. Settings (text size, rotation) are CrossPoint's own. |
| Launcher reorder | Not needed | CrossPoint's home is its own; the Apps list order is fixed for now. |

## Verification done so far

- Builds green with `pio run -e default` (pioarduino core 6.1.19, as CI pins it). Whole image:
  RAM 21.2 % (69 KB of 320 KB static), flash 83.6 % of the 6.5 MB app partition. The apps
  directory adds about 91 KB of code and 2.8 KB of static RAM; everything per-game lives on the
  heap for as long as that activity is open.
- The pure engines (Sudoku generator with uniqueness, Enclosure rules and AI) were also compiled and
  exercised on the host: unique puzzles at all three levels, full AI-vs-AI games finish with faces
  claimed and a winner.
- Not yet run on hardware. Flash with the web installer, or after a full 16 MB backup
  (`docs/fix-bricked-xteink.md`):
  `esptool.py --chip esp32c3 --port <port> --baud 921600 write_flash 0x10000 .pio/build/default/firmware.bin`
  (`firmware.factory.bin` is the merged bootloader + partitions + app image for a blank chip).
- First things to check on the device: fast-refresh ghosting on the cursor brackets, Hard
  Sudoku generation time, Enclosure Hard think time at 24 points, and that holding S2 returns home
  from every screen.
