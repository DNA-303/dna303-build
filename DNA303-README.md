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
- 0.6.0 (the big update): ECO mode control-rate speed-up; seamless quality/POLY switching; fixes for late note starts, stuck ARP notes,
  ignored all-notes-off, ghost drones, sustain stealing, LFO sync phase and micro-tuning drift. DIST breaks up hard at the top, new OD/FUZZ/AMP
  curves (old presets keep their sound). New reverbs: valve-driven spring, Holmes-style plate, Lexicon-style hall, Taj Mahal ambient.
  Delay grit that grows smoothly with feedback (PT2399/monotron style). Bigger hover notes incl. reverb sources and random buttons.
  Project NOTES (LED pop-out, atom icon), vector helix, full-size preset names. Small knobs regrouped on one even grid (OSC/VCF, ENV/ATTACK/AMP,
  LFO 1+2, pitch, delay). New skins MONO 79, POLY 82 and SILVERBOX with photo knobs, switches and LEDs; FAUXNET repainted; dark SILVERBOX drawer.
- 0.6.1: no clicks when switching MONO/POLY (a 5 ms fade, notes held back, not lost) or turning DLY TIME (tape-style glide); AUX VCA left out of
  random patches; DLY INTENSITY knob replaces MUTATE (level-compensated); a subtle howl at full feedback, gentler grit; arp RANDOM +1/+2 and
  PENDULUM, two voices while the arp runs; knobs regrouped (OSC with pitch mods, VCF, ENV/ATTACK/AMP, LFO 1+2, DELAY); every switch one length
  on an even row; REVERB in the bar with an R.MIX knob, EXPORT MIDI in the drawer; NOTES beside EXTENDED VOICE CONTROLS; MORE TIPS and HISTORY
  help pages; 19 new presets incl. drums; COBALT deep-water, PLEXI (the real board under clear plexi), FAUXNET after Monet, WALDO, ACID,
  COTTON CANDY, POLY 82 and SILVERBOX refinements.
  Also: LFO 3, an aux LFO (MODS > MODULATION) to PITCH, FM, ENV LOOP, VCA, VCO shape, SUB, or LFO 1 / LFO 2 RATE; DECLICK, a per-patch
  switch in the bar that rounds the LFOs' hard corners and heals sudden steps; an R.MIX knob beside S.SPR / U.SPR; the bar's status line removed.
- 0.6.2: PROB, a small knob beside RANDOM / WILD / SAFE: the chance the internal sequencer skips each note (0 = off). Preset arrows wrap within
  a label (no dead end); R.MIX responds; ARP 2 NOTE sounds its chord on the last step of each run.
- 0.6.3: DECLICK now also softens the 303 VCA's built-in click at note start (opens over 0.7 ms); the user wavetable display
  follows the LFOs moving it; new skins POP SHOP (flat poster colours) and 808 (charcoal, orange caps, red/orange/yellow/white
  keys); FAUXNET's face is Monet's Poppy Field (1873, public domain).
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
