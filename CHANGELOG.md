# Changelog

All notable changes to the Cardputer-ABC firmware.

## v1.2.0 — 2026-06-27 · Power management & battery

### Added
- **State-aware screen-off**: backlight turns off after **3 min while playing** (audio keeps going — eye-care) or **30 s when idle**. Anchored to the last keypress.
- **Deep sleep** after **15 min** with no keypress (µA-level; wake by pressing the power/reset button). No light sleep — it caused an I2S "pop" on this codec and dropped the USB-CDC port.
- **Battery indicator**: small icon + fill ratio, top-right, with a ⚡ while charging. Precise % is shown in the Settings menu (last row).
- **Low-battery protection**: unplugged and below ~10% shows a persistent on-screen banner; below ~3% (or after a 2-min grace) the device stops audio and deep-sleeps to **prevent deep discharge** (a Li-ion cell that hits <3.0 V can lock out and refuse to charge).

### Changed
- Default idle screen-off **60 s → 30 s**.

### Notes
- **No SD content-pack change** — the `/packs` and `/audio` layout and format are unchanged; existing SD packs work as-is. Only the firmware needs re-flashing.
- Charging detection is a **voltage heuristic** — on Cardputer/ADV the ADC-based power path exposes no `isCharging()`, so "charging" is inferred from battery voltage. Charge only works with the **power switch ON**; the ADC reads the charge rail (not the true cell voltage) while plugged in.

## v1.1.0

### Added
- **Night mode** (dark / audio-only) for eye-care and bedtime.
- Settings menu overhaul; **EN / 中文** UI; **FFT visualizers** for the music player.

## v1.0.0

- ABC teaching (per-letter phonics + stroke-by-stroke letters + word animations) + **10-channel audio player** + swappable **content packs** + **USB drive mode** + settings menu + standby face + idle power saving. On-device verified.
