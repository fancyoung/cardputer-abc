# Changelog

All notable changes to the Cardputer-ABC firmware.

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
