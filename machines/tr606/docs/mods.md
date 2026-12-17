# TR-606 mods (hyperreal.org Drumatix page)

Mod knobs added to the plugin, from http://machines.hyperreal.org/manufacturers/Roland/TR-606/info/drumantix/mods.html.
Each sits in the circuit where the hardware mod goes, and its zero is the unit as it left the factory.

| Knob (parameter id) | Where | What it does |
|---|---|---|
| BASS DRUM FAT (`bd_fat`) | `core/netlists/bd.cir`, IC5A's bridged T | `bassdrum.txt`: R59 680k gains up to 680k in series and R58 3.3k falls to 3.3k/(1+fat), so f stays at 60 Hz and Q goes 7.2 to 14.4; the kick rings longer (-40 dB at 175 ms, 245 ms at fat 0.5, 320 ms at 1) and peaks about 4 dB higher at 1 |
