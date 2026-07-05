# Changelog

All notable changes to the Cardputer-ABC firmware.

## v1.2.0 — 2026-06-27

Everything accumulated since v1.1.0: a second play mode, usage logging, on-device
WiFi + NTP, an SD-layout tidy-up, and a full power-management pass.

### Added
- **Step mode** — press a letter to hear one segment at a time; pressing the same key advances (name → phonics → words → wrap). The Settings "mode" now cycles **Full → Step**.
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
- **Game mode is NOT in this release** — a working L1 prototype exists on a side branch but has not been merged.

## v1.1.0

### Added
- **Night mode** (dark / audio-only) for eye-care and bedtime.
- Settings menu overhaul; **EN / 中文** UI; **FFT visualizers** for the music player.

## v1.0.0

- ABC teaching (per-letter phonics + stroke-by-stroke letters + word animations) + **10-channel audio player** + swappable **content packs** + **USB drive mode** + settings menu + standby face + idle power saving. On-device verified.
