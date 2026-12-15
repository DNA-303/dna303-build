# DNA-303 (Ro-Mono 303, modified)

This is the complete corresponding source of DNA-303, a modified version of **Lemus ro-mono-303**
(https://github.com/lemus-dev/lemus, upstream tag `ro-mono-303-v0.2.8`; the 0.3.1 release at
https://github.com/lemus-dev/lemus/tree/ro-mono-303-v0.3.1 supplies the "model 2" sound changes merged in here).

Licence: **GNU AGPLv3** (see `LICENSE`). You may use, change and share it under the same licence.
If you give anyone the built plugin, you must also give them (or link them to) this source.

## What was changed from upstream (prominent modification notice)
- Devil Fish-style mods: extended envelope mod / accent / decay / sweep, VCA & VCF attack, filter FM, overdrive,
  drone, sub/morph oscillator, extra filter models (OTA/Moog/SEM/BP style), mod tray with hover help.
- 4-voice POLY mode, quality modes (ECO / NORMAL / HIGH / BOUNCE), oversampling, CPU optimisations.
- Sequencer extras: random patterns, LFO divisions, preset drag-and-drop, presets page, "who's controlling this?" tag.
- Skins (incl. cotton-candy gel), DNA-303 artwork and badge, footer oscilloscope, pixel UI (host/PixelUi.h).
- 0.3.1 "model 2" sound: knob/dial tapers, resonance whistle, accent sweep, VCA hiss, TM3 factory trim.
- POLY voice count (2-4) and pattern TIME division switches; RANDOM/WILD/SAFE and the other switches as host parameters; footer scope; glow effects.
- BP and SEM band-pass modes sweep about 30 Hz to 14 kHz; the 303 ladder is skipped while OTA/MOG/band-pass is selected.
- Update checks removed.
Original single-voice (mono) output with the old model stays bit-identical to the pre-merge DNA-303.

## ROMs
No ROM data is included or may be shipped. Everyone supplies their own TB-303 CPU ROM dump (see the bar above the panel in the
plugin; default folder `~/Library/Application Support/Lemus/ROMs` on Mac, `%APPDATA%\Lemus\ROMs` on Windows).

## Building
1. Get JUCE into `third_party/JUCE` (same as upstream: `git clone https://github.com/juce-framework/JUCE.git third_party/JUCE`).
2. macOS (needs Xcode command line tools and cmake): `LEMUS_MACHINES=tb303 tools/release/mac.sh`
   -> `dist/ro-mono-303-<version>-mac.pkg` (universal arm64+x86_64; AU, VST3 and standalone, chosen on the installer's Customize page).
3. Windows installer: push this folder to a GitHub repository and run the workflow
   "dna303-windows-installer" (Actions tab -> Run workflow). It builds VST3 + standalone and an Inno Setup `.exe`.
   Or locally on Windows with Visual Studio 2022 + Inno Setup: see `.github/workflows/dna303-windows-installer.yml`.

Machine names identify the original equipment and are trademarks of their owners; this project is not affiliated with or endorsed by them.
