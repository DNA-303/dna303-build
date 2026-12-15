# DNA-303 quick start

A Devil Fish-style TB-303 emulation, built on the lemusdev.org Ro-Mono 303. Free software (GNU AGPLv3).

## Install
- **Mac:** run the installer, then open your DAW. AU and VST3 are installed.
- **Windows:** run the installer, then open your DAW (VST3).
- Load **DNA-303** as an instrument. Ableton: it will be under Instruments (AU on Mac, VST3 on Windows).
- Put the sequencer's CPU ROM in the ROM folder (About box > "Show ROM folder"). It is not included. Without it the voice still plays from MIDI; only the built-in pattern sequencer needs it.

## Play
- Play it from MIDI like a mono synth. Switch **MONO / POLY** (top, right of the logo); **COUNT** picks 2, 3 or 4 voices in POLY.
- **FILTER** (top, right of the logo): 303 (the original diode ladder), OTA, or MOG. The row of switches below it sets QUALITY (E N H B = eco, normal, high, bounce), SUB, filter mode (LP / BP / SEM), slope and more.
- **DRONE** holds the last note, on every voice in POLY.
- Hover any control for a one-line explanation.

## Patterns
- **RANDOM / WILD / SAFE** (lower left of the panel) write a new pattern into the selected pattern. Shift-click undoes.
- **DIV** (under the tempo knob) runs the pattern at 1/2, 2/3, 1, 3/2 or 2 times the tempo.
- **EXPORT MIDI** (bottom bar) saves the selected pattern as a .mid file: accent = loud, slide = legato, tie = long note. Drag it into any DAW to play other synths with it.

## Sounds
- **RANDOM PATCH** (bottom bar, green) makes a completely new random sound. It never gives silence. It leaves volume, tuning, tempo and the pattern alone.
- **MODS** opens the extra voice controls drawer. The six big knobs' rims turn through the rainbow as you move them off their starting position.

## Presets
- Click the preset name in the bottom bar (or **BROWSE**) to open the preset page. Click a preset to load it.
- Drag a preset onto a label (BASS, LEAD, ACID...) to file it. **NEXT / PREVIOUS** then only visit presets with the same label as the one you are on: on a PAD, NEXT gives pads until the last one. Pick another label to move on.
- **+ / \*** on a row marks a favourite. **FAVES** shows only those. **A-Z / BY LABEL** changes the order. **RANDOM** loads a random preset from what the page shows.
- Presets live in `~/Library/Application Support/Lemus/Presets/tb303` (Mac) or `%APPDATA%\Lemus\Presets\tb303` (Windows). You can also drag a .ro303 file onto the plugin window.

## Automation
RANDOM, WILD, SAFE, RANDOM PATCH, DRONE and DIV are host parameters, so you can map them to a MIDI controller or automate them.

## Source, presets and updates
Source code, presets and updates: the Dropbox link in the About box (MENU > About). When there is a new version, an **UPDATE** button appears next to MENU; hover it to see what changed.
