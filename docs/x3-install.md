# X3 apps build: what is in it and how to install it

This fork of CrossPoint adds an **Apps** entry to the home screen with 30 apps ported from the
X3 Sim (plus a few written for the device). Everything else in CrossPoint (EPUB reading, library,
Wi-Fi transfer, sleep screens) is unchanged.

## What is included

### Scripture
| App | What it does | Needs |
| --- | --- | --- |
| Daily reading | Four tracks (Old Testament, New Testament, Psalms, Proverbs), a chapter a day, each with its own bookmark. Opening the app fetches today's four chapters and the next five days' (24 chapters) onto the SD card whenever any are missing, joining saved Wi-Fi by itself; the menu's first item does the same on demand (S2, then S1). Chapters outside that window are dropped from the card. With the NIV selected nothing is stored (YouVersion's terms forbid keeping licensed text): chapters load when opened. | Wi-Fi + an ESV API token (free at api.esv.org) **or** a YouVersion app key (free at platform.youversion.com, gives the public-domain Berean Standard Bible) |
| Bible | Read any chapter: book and chapter pickers, recent passages, text size. Fetched live, not stored. Translation switch in the menu: ESV, NIV (via YouVersion; accept Biblica's licence once in the YouVersion Platform portal) or BSB. Verse numbers are small superscripts and section headings bold. | ESV token for the ESV; YouVersion key for NIV or BSB |
| Verse of the day | A built-in verse for each day (World English Bible, 38 verses) with favourites. With a YouVersion key: today's YouVersion verse (in the chosen translation, NIV when selected) and its art, fetched through the weserv image proxy as a baseline JPEG already cropped to 480x800 (the original is a progressive JPEG, which the device can only decode at one-eighth size), which can be put on the sleep screen; "Refresh sleep screen daily" does that automatically whenever the device goes to sleep. B4 puts the current built-in verse on the sleep screen as text (works offline). | Optional YouVersion key |
| Bible Trivia | 758 multiple-choice questions in six sections, three difficulties, rounds of ten, no repeats until a section is used up, review of missed questions, "Read it" opens the Bible at the reference. | Nothing (Bible lookup needs a key) |
| Memorize | Rebuild a verse from shuffled word chunks; hints and undo; scored out of 100. | Nothing |

### Games against the device
Chess (three levels, undo, promotion), Checkers (American rules, forced jumps, multi-jumps),
Bridge (natural bidding: 1NT 15-17, five-card majors, weak twos, 2C strong, limit raises,
overcalls; you play dummy's cards when you declare; duplicate-style scoring with rotating
vulnerability; 4, 8 or 16 deals), Hearts, Spades (Nil, Blind Nil, bags), Wizard (60 cards,
exact-bid scoring), Four Row, Shortest Route, Outbid, Enclosure, The Odds.

### Solitaire and puzzles
Klondike (draw 1 or 3), Spider (1, 2 or 4 suits), FreeCell (classic numbered deals; the eight
unwinnable ones are skipped), Memory (pairs of playing cards, one or two players), Sudoku,
Mines, 2048.

**Winning deals only** is on by default in Klondike and Spider. The device cannot solve a deal,
so a solver on the Mac (`tools/x3apps/solitaire_deals.cpp`) searched deals and the winnable deal
numbers are compiled in: 300 for Klondike draw 1, 300 for draw 3, 300 each for 1- and 2-suit
Spider, 40 for 4-suit Spider (few fall to the search in its budget). Turn the option off for
random deals.

### Everything else
| App | Notes |
| --- | --- |
| Weather | US ZIP code; current conditions, next hours, 7-day outlook from Open-Meteo (no key). The last forecast is kept on the SD card. |
| Photo frame | Full-screen slideshow of BMP, JPEG and PNG files in `/Photos` on the SD card (JPEGs should be baseline, not progressive: the device decodes progressive files at one-eighth size and they come out blurry; `sips` on the Mac writes baseline), on a timer (off to 1 hour), in order or shuffled, fill or fit. Keeps the device awake while open. CrossPoint's own sleep screen can also show a random image from `/sleep` each time it sleeps (Settings > Sleep screen > Custom). |
| Letters | Alphabet browser with sounds and words, a three-choice quiz weighted toward missed letters, capital/small memory match. |
| Learn | Count & Match, Shapes & Patterns, Story Order; three levels; stickers for finished rounds. |
| Math | Twelve kinds of sums, three levels, rounds of ten, best round saved per kind. |
| Words | 46 vocabulary flash cards with Again / Good / Easy spaced repetition. |
| Stats | Wins, losses, bests and progress for everything, with a reset. |

### Not ported (would not work on this hardware)
Stacker and Bricks need a ~15 Hz refresh; the X3 panel's fast refresh is about 300 ms.
Cribbage and Dynasties are portable but not done yet.

### Controls
The apps use the buttons the same way stock CrossPoint does. First rocker: Back | Select (whichever
order you set in CrossPoint's Settings, the hint strip follows it). Second rocker: Left | Right,
which is up/down in lists and on boards. The two side keys are each app's own pair (previous/next
chapter, page, cursor along a row of cards); they never select. **Holding Back for half a second
returns to the home screen** from any app.

### Keys and settings
- ESV token / YouVersion key: easiest is a text file. Make `x3keys.txt` on the computer with
  lines `esv=<token>` and/or `youversion=<app key>` (optionally `translation=esv|niv|bsb`), put it at the top level of the SD card
  (File Transfer or card reader), then open Apps on the X3: the keys are taken in and the file
  is deleted. They can also be typed in the Bible, Daily reading or Verse menus with the
  on-screen keyboard. Stored in `/.crosspoint/x3apps.json` on the SD card (plain text, like
  CrossPoint's own Wi-Fi store). The X3 has no microphone and no Bluetooth keyboard support.
- Wi-Fi: the apps use the networks saved in CrossPoint; when none is connected they open the
  usual Wi-Fi picker first.
- "Reset saved games" at the bottom of the Apps list clears bests and saved solitaire games.

## Installing on the X3

You need the built firmware (`firmware.bin`, about 5.9 MB) and the X3's magnetic pogo cable.
The X3 has no USB-C port: the pogo connector is a USB connection, and only the **4-pin** cable
(5V, GND, D+, D-) carries data; a 2-pin cable only charges, and a charging light proves nothing.
The X3 must be awake on its home screen to show up as a serial port. Two ways:

### A. From this Mac with esptool (recommended)
1. Back up the stock firmware once, so you can always go back (16 MB):
   ```
   brew install esptool        # Homebrew Python refuses pip3 install; esptool 5.x
   esptool --chip esp32c3 --port /dev/cu.usbmodem* --baud 921600 read-flash 0x0 0x1000000 ~/x3-stock-backup.bin
   ```
   (Wake the X3 first, snap the pogo cable on, then `ls /dev/cu.*` lists the port. If nothing
   appears with the device awake, the cable is charge-only. A few X3 units are USB-locked and
   never expose a serial port; CrossPoint's SD installer route covers those for official builds only.)
   The backup takes 3-4 minutes; use `--baud 460800` if 921600 stalls.
2. Flash the app partition:
   ```
   esptool --chip esp32c3 --port /dev/cu.usbmodem* --baud 921600 write-flash 0x10000 ~/Downloads/crosspoint-x3-apps/firmware.bin
   ```
   If the device never had CrossPoint (stock Xteink firmware), flash the merged factory image instead so the bootloader and partition table match:
   ```
   esptool --chip esp32c3 --port /dev/cu.usbmodem* --baud 921600 write-flash 0x0 ~/Downloads/crosspoint-x3-apps/firmware.factory.bin
   ```
3. Unplug and reboot. The home screen shows **Apps** as the third entry.

### B. From a browser, no Python
Wake the X3, attach the 4-pin pogo cable, open https://espressif.github.io/esptool-js/ in Chrome or Edge, click Connect
and pick its serial port, set the flash address to `0x10000`, choose `firmware.bin`, and press
Program. (CrossPoint's built-in OTA only installs official GitHub releases, so it cannot pick up
this fork's build.)

### Rebuilding from source
```
cd ~/workspace/crosspoint-reader        # branch feat/x3-apps
git submodule update --init --recursive
~/.cache/pio-venv313/bin/pio run -e default      # pioarduino core 6.1.19, Python 3.13
```
The image lands in `.pio/build/default/firmware.bin`. CI pins pioarduino 6.1.19; newer 6.2.x
cores fail to link this project.

### After flashing
- Put photos in `/Photos` and sleep images in `/sleep` on the SD card.
- Drop `x3keys.txt` on the card (see Keys and settings) or type the keys once in any Bible app menu.
- In Verse of the day, turn on "Refresh sleep screen daily" if you want the verse art each day; it
  sets Settings > Sleep screen to Custom for you.
- Keep the stock backup file somewhere safe. If anything goes wrong, `write-flash 0x0 ~/x3-stock-backup.bin` restores the device.

## Verification done
- Builds green: RAM 21 %, flash 90 % of the 6.5 MB app partition.
- Engines exercised on the Mac with the same code the device runs: Hearts and Spades (300 bot
  hands each), Wizard (40 games), Bridge (300 deals, 65 % of contracts made, every call and play
  legal), Chess and Checkers (engine self-play), Klondike/Spider/FreeCell (rules, save strings,
  deal #1 of FreeCell matches the classic layout), Sudoku, Enclosure.
- Not yet run on the hardware. First things to check: fast-refresh ghosting on cursor rings,
  Hard-level think times (Chess Hard is capped at 4 s a move, Enclosure Hard a few seconds),
  Wi-Fi fetches in the Bible apps, and hold-S2 from every screen.
