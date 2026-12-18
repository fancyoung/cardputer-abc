# Changelog

All notable changes to the Cardputer-ABC firmware.

## v1.4.0 — 2026-12-18

### Added
- [Block ABC](docs/block-abc.md) renders 78 original voxel models, bilingual captions, and lyric actions from the 26 us-kid songs. The tools export ADV, Zero, Tab5 and Faces image sets, an offline player, and 720p videos.
- Packs with both `intro_ms=0` and `finale=hold_last` can show a word from the first beat and keep the final picture until the next selection or screen timeout. The ADV player restores the picture after a pause or volume overlay. Existing packs keep the handwriting intro and group finale.

### Fixed
- **Screen came up in portrait (rotated 90°) when built against M5GFX 0.3.0.** 0.3.0 moved the Cardputer panel's landscape orientation into `offset_rotation=1` (initial rotation 0), so the firmware's hard-coded `setRotation(1)` stacked to rotation 2. Setup now keeps the library default and only rotates if the screen reports portrait, which works on both 0.2.x and 0.3.0.
- **Keyboard could go dead if M5GFX 0.3.0 misdetected the board.** 0.3.0 only accepts ADV when the TCA8418 keyboard controller ACKs on I2C 0x34; after five unanswered tries it falls back to the original Cardputer, whose GPIO-matrix keyboard reader does nothing on ADV. Setup now sets `fallback_board` to ADV.
- **High-resolution word images were cropped to their top-left corner.** Full-screen images (word image, flip frames, pinned effect frame, game-mode prompt image) were drawn at native size at (0,0), so anything larger than 240×135 was clipped; the finale grid hard-coded a 0.48 scale that only fit 240×135 sources. All of them now go through `drawJpgFit()` — contain-fit into the target box, centered. Sources ≥2× the screen are downsampled in the DCT domain by TJpgDec, but decoding still scales with file size, so 240×135 assets remain the fastest for flip animation.

## v1.3.1 — 2026-07-19

A recovery fix: a card with no content used to leave the device with no way out.

### Fixed
- **Deadlock on a card with no content packs.** `no pack in /packs` dropped into a permanent error loop, so you could not reach the settings menu — which is the only way to enter USB drive mode, which is the only way to copy content onto the card without a card reader. The recovery path was locked behind the very error it recovers from. The error screen now offers **Press Enter → USB drive mode** whenever the SD card mounted successfully (a card that is merely *empty* is perfectly usable as a USB drive). Anyone starting with a blank card hits this.
- **Fatal errors were invisible in night mode** — the screen starts blacked out, so the error text and its new Enter prompt could not be seen. Fatal errors now force the backlight on.

### Changed
- **SD diagnostics are now trustworthy and reachable.** `SD.end()` detaches the SPI peripheral from the pins, so the post-failure `CMD0` probe was transmitting into the void and reading a constant `0x00` — a fabricated signal. The bus is now re-initialised before probing. `CMD0` results are spelled out (`0x01` card healthy → check formatting, must be FAT32; `0x00` card not driving the data line → dead card or not seated; `0xFF` no response at all → contacts/power/slot), and a MISO line test reports whether anything is holding the bus low. Because a USB-CDC port takes about a second to enumerate on the host — by which time the boot log is long gone — the diagnostics now repeat once per second on the error screen, so they can be read at any time.

### Notes
- **Content-pack format is unchanged** — the SD pack below is byte-identical in structure to v1.3.0.

## v1.3.0 — 2026-07-19

Game mode grows from one fixed prompt into five, and a long-standing intermittent
"no SD card" bug is fixed at the root.

### Fixed
- **Intermittent "no SD card" when a Cap LoRa-1262 is attached** — the LoRa SX1262 shares the SD card's SPI bus (SCK 40 / MISO 39 / MOSI 14) and is told apart only by chip-select. This firmware never initialises LoRa, so its NSS (GPIO 5) floated at boot; whenever it floated low the radio was selected and drove MISO during SD traffic, corrupting the card's replies. The pin is now driven **high** before the SPI bus is touched. Harmless when no LoRa cap is fitted. Full write-up: [`docs/sd-mount-lora-spi-conflict.md`](docs/sd-mount-lora-spi-conflict.md).
- **A single flaky SD mount no longer bricks the boot** — `SD.begin()` was tried once and, on failure, dropped straight into an infinite error loop. It now retries across 3 rounds × 4 speeds (25/16/10/4 MHz), calling `SD.end()` between attempts. A successful boot costs nothing extra; only failures spend time (~1 s worst case). Lower speeds are functionally fine (audio needs ~48 KB/s).
- **Streak counter was not a streak** — it only ever incremented on a correct answer and was never reset by a wrong one, so it silently counted cumulative correct answers. Now split into three independent counters shown top-right: **correct**, **wrong**, and a true **streak** that only advances on a first-try-clean answer and resets to 0 the moment a wrong key is pressed.

### Added
- **Five game prompt modes** (Settings → *game prompt*) — the prompt axis is now a table: **See+Hear** (letter shown + name spoken, the previous behaviour), **Hear only**, **Letter+Pic**, **Word+Pic**, **Word only**. The last two speak a word (e.g. "apple") and the child presses its **first letter**.
- **Cross-pack word images** — picture modes borrow illustrations from any pack that has them (e.g. `us-kid`) while audio always comes from the current pack, so a teaching pack without art still gets pictures. Audio never crosses packs (voice consistency); images may.
- **Capability probing** — at game start the firmware checks what the current card/pack can actually do (word audio? word images?) and hides prompt modes it cannot serve, silently falling back if a stored mode becomes unavailable after a card or pack swap.
- **SD diagnostics** — Settings → *SD info* now shows the speed the card actually mounted at, flagged `(degraded)` below 25 MHz (a direct signal of a marginal card or dirty contacts). Boot also logs each mount attempt over serial, and probes the card with a raw SPI `CMD0` if every attempt fails, to separate "card not responding at all" from "card responds but won't initialise".

### Changed
- **Hints are earned, not waited out** — in the letter-hidden modes the answer used to appear automatically after 4 s of silence, which rewarded waiting and undermined exactly the skill those modes train (listening, and letter-sound mapping). Silence now only re-plays the prompt; the letter is revealed after **2 wrong presses**, and the first wrong press shows a direction arrow only, without leaking the letter.
- **A wrong key is no longer spoken aloud** — the pressed key's name used to be read out. Temporarily disabled pending a rethink; the gentle "oops" cue and on-screen direction hint remain.

### Notes
- **Content-pack format is unchanged** — existing SD cards work as-is. The word-picture modes use art that shipped with `us-kid`; nothing needs regenerating.
- Game mode is still at its best on an atom pack such as `us-teach` (per-letter `10-name.wav` and word audio). On a song-only pack the word modes are correctly hidden rather than failing.

## v1.2.0 — 2026-06-27

Everything accumulated since v1.1.0: game mode, a second play mode, usage logging,
on-device WiFi + NTP, an SD-layout tidy-up, and a full power-management pass.

### Added
- **Game mode (L1)** — the device asks for a letter (big glyph + spoken name), the child finds the key. Correct → congrats sound + streak; wrong → the pressed key's name is spoken and a left/right hint appears (zero-penalty — a miss becomes a mini-lesson). Three visual skins (mole / shoot / drive), switch live with `◀ ▶`. Re-prompts **once** after 4 s of silence, then goes quiet (normal screen-off / deep-sleep take over). All attempts are logged. Optional sound pool: put `congrats-1..3.wav` / `wrong-1..2.wav` under `packs/_game/` (falls back to built-in tones). Works best with an atom pack (e.g. `us-teach`) that has per-letter `10-name.wav`.
- **Step mode** — press a letter to hear one segment at a time; pressing the same key advances (name → phonics → words → wrap). The Settings "mode" now cycles **Full → Step → Game**.
- **Usage log** — every keypress + timestamp is appended as JSONL to `/cardputer-abc/log.jsonl` on the SD card. Parents can run `tools/stats.py` for per-letter counts / reaction times / trends.
- **WiFi + NTP wall-clock** — configure WiFi on the device (on-screen keyboard, stored in NVS; multiple networks) and a "time sync" menu item. Log events get real timestamps once synced. *(Requires the `huge_app` partition to fit the WiFi stack.)*
- **State-aware screen-off** — backlight off after **3 min while playing** (audio continues — eye-care) or **30 s idle**. Anchored to the last keypress.
- **Deep sleep** after **15 min** idle (µA-level; wake with the power/reset button). No light sleep — it caused an I2S "pop" and dropped the USB-CDC port.
- **Battery indicator** — icon + fill ratio top-right, ⚡ while charging; precise % in Settings (last row).
- **Low-battery protection** — unplugged and below ~10% shows a banner; below ~3% (or after a 2-min grace) the device stops audio and deep-sleeps to prevent deep discharge.

### Changed
- **SD layout tidy-up** — app data (log, WiFi) now lives under `/cardputer-abc/`. Content packs are read from **`/cardputer-abc/packs/` first, falling back to `/packs/`** — **existing cards keep working unchanged**; moving packs under `/cardputer-abc/packs/` is optional.
- Build now uses the **`huge_app`** partition scheme (for the WiFi library).
- Default idle screen-off **60 s → 30 s**.

### Notes
- **Content-pack format is unchanged** — no need to regenerate or re-download SD packs. Keep them in `/packs/` or move them under `/cardputer-abc/packs/`.
- Charging detection is a **voltage heuristic** (Cardputer/ADV's ADC power path exposes no `isCharging()`); charging only works with the **power switch ON**, and while plugged in the ADC reads the charge rail, not the true cell voltage.

## v1.1.0

### Added
- **Night mode** (dark / audio-only) for eye-care and bedtime.
- Settings menu overhaul; **EN / 中文** UI; **FFT visualizers** for the music player.

## v1.0.0

- ABC teaching (per-letter phonics + stroke-by-stroke letters + word animations) + **10-channel audio player** + swappable **content packs** + **USB drive mode** + settings menu + standby face + idle power saving. On-device verified.
