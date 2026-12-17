# SE-02 (VST3)

A software emulation of the Roland / Studio Electronics SE-02 three-VCO analog monosynth, by **byte**.
For personal, non-commercial use only. The SE-02 name and design belong to their owners.

![panel](docs/panel.png)

## What's in it

* **Voice:** 3 VCOs (LO, 32'–2'; tri, sharktooth/ramp, saw, square, wide and narrow pulse), hard sync,
  ENV1→OSC2, OSC3 keyboard on/off, 3 XMOD paths (O2→filter, O3→O2 FM, O3→PW), mixer with
  **feedback** and noise, self-oscillating 24 dB ladder, ADS envelopes with REL / MTRIG / INVERT /
  LFO-gate, glide (EXP/LIN), 9-wave LFO (free/key/1X, host sync), WHL MIX with F/H/OFF routing,
  hidden PWM LFO, and a mono digital delay (host sync).
* **Sound:** the analog core runs 4x oversampled at 44.1/48 kHz. Envelopes run on a 500 Hz clock
  like the hardware's PIC24, and each stage of gain staging is calibrated from published
  measurements. See [docs/RESEARCH.md](docs/RESEARCH.md).
* **Presets:** loads and saves hardware **.PRM** patch files. Hardware backups (`SE02_PATCHxx.PRM`)
  load directly.
* **Panel:** every knob, switch and button sits where it does on the hardware. MIDI CCs follow the
  hardware CC chart.
* **Sequencer:** 16 steps with note, gate (10–100 or tie), glide and one PRM motion per step.
  Scale, shuffle, direction, first/last step, tempo, key trigger / transpose, and internal or host sync.

## Install (Windows)

1. Download `SE-02-Windows-x64.zip` from the latest **Actions** run (or a Release).
2. Copy `SE-02.vst3` to `C:\Program Files\Common Files\VST3\`.
3. Put your `.PRM` patches in `Documents\byte\SE-02\User` (or `Bank A`, `Bank B`, `Bank C`).
   Use **SETUP → RESCAN** after adding files.

## Using the panel

### Holding buttons (hardware combinations)
The hardware uses "hold X and press Y" combinations. In the plugin:

* **Right-click** a button to latch it as *held* (dark ring). Right-click it again to release it.
* Left-clicking and holding the mouse button also counts as held. The mouse wheel turns VALUE meanwhile.
* Releasing a held button that took part in no combination counts as an ordinary press, as on the hardware.
* **VALUE**: drag or scroll to turn it. Left-click or right-click without turning to **push** it (WRITE).
* **EXIT** (used to cancel write/clear/setup): press **Esc**, or click the 3-digit display.

Example: *Clear Pattern* = right-click NOTE, click GATE, right-click NOTE again to release (SEQ SETUP is now on),
then click step [9] and push VALUE twice.

### PATCH mode
| Hardware | What it does |
|---|---|
| `[A]`-`[C]`, `[USER]`, then `[0]`-`[9]` or VALUE | select a patch. Press `[A]` again to get bank **D** (A blinks) |
| `[COMP]` | compare the edited patch with the saved one |
| `[PLAY]` | `[5]`-`[16]` become a one-octave keyboard |
| `[OCT-]` / `[OCT+]` | ±3 octaves (lit, slow blink, fast blink). Both at once = reset |
| hold `[TRANSPOSE]` + `[OCT±]` or VALUE | transpose ±12. Hold TRANSPOSE + OCT- + OCT+ = reset. Tap TRANSPOSE = on/off |
| `[COMP]` + `[PLAY]` | **PATCH SETUP**: `[1]` bend, `[2]` mod wheel, `[3]` AT>LFO, `[4]` AT>cutoff, `[5]` contour/velocity, `[6]` volume, `[7]` PWM rate, `[8]` PWM depth, **`[9]` Clear Patch** (push VALUE, push again) |
| push VALUE | **Patch Write**: choose a USER slot (number keys or VALUE), push, push again to confirm |
| hold `[TRANSPOSE]` + push VALUE | pitch calibration (re-centres VCO drift) |
| `[MANUAL]` | manual mode (sound = panel) |

### SEQ mode
| Hardware | What it does |
|---|---|
| no function lit: `[0]`-`[9]` or VALUE | select pattern 1-128 (while playing, it switches when the current pattern ends) |
| `[■/▶]` | play / stop |
| `[NOTE]`: tap step | note on/off. Hold step + VALUE (or play a key) = note. Hold NOTE + VALUE = note for all lit steps |
| `[GATE]`: hold step + VALUE | gate 10-100, then **TIE**. Hold GATE + VALUE = all lit steps |
| `[GLIDE]`: tap step | glide on/off |
| `[PRM]`: hold step + move a knob/switch | record one parameter motion. Hold PRM + step = erase that step. Hold PRM + VALUE = erase all |
| `[PERFORM]` + step | `[1]`-`[6]` scale, `[8]` shuffle, `[9]`-`[12]` direction, `[14]` first, `[15]` last, `[16]` tempo (VALUE) |
| `[PERFORM]` + `[NOTE]` | **STEP NOTE**: play notes to fill steps 1→16. VALUE moves. A step press deletes it and jumps there |
| `[PERFORM]` + `[■/▶]` | **realtime recording** with metronome. VALUE = metronome OFF/n-1..n-5. Step press deletes that step. Knob moves are recorded |
| `[NOTE]` + `[GATE]` | **SEQ SETUP**: `[1]` destination, `[2]` sync (Int / host), `[3]` key trigger (OFF/On/trn), **`[9]` Clear Pattern** |
| push VALUE | **Pattern Write** (saved together with the current patch) |

### SONG mode
| Hardware | What it does |
|---|---|
| `[1]`-`[16]` | select song. `[■/▶]` plays/stops |
| `[EDIT]` | edit: VALUE picks the part, `[0]`-`[9]` set its pattern |
| `[PTN]` (blinks) | `[0]`-`[9]` set repeats (1-100) |
| `[PATCH]` | bank + number for the part's patch, or `[MANUAL]` for manual sound |
| `[INS]` / `[DEL]` | insert / delete a part |
| `[EDIT]` + `[PTN]` | **SONG SETUP**: `[1]` destination, `[2]` sync, `[3]` tempo 40-400, `[4]` key trigger, `[5]` loop, **`[9]` Clear Song** |
| push VALUE | **Song Write**: choose `[1]`-`[16]`, push, push |

### PRESETS browser
**PRESETS** (bottom bar) opens a browser under the panel. Every folder inside `Documents\byte\SE-02`
is listed, including sub-folders you make yourself, plus the built-in FACTORY set. Click a patch to load it.
Arrow keys browse, PgUp/PgDn change folder, and the search box filters. New files show up automatically.

### SYSTEM / power-on functions → **SETUP** button
MIDI channel (ONn / 1-16), sync (P-S / Int / host), MIDI key trigger, **Factory Reset** (hold `[1]`),
**Backup** (hold `[2]`), **Restore** (hold `[3]`). Patterns, songs and system settings are kept globally in
`Documents/byte/SE-02/Memory.xml`, like the hardware's memory, so every instance and project shares them.

Not applicable in software: firmware update, CV/gate jacks (PATCH SETUP `[15]`/`[16]`), chain mode, auto-off, MIDI out/thru.

## Building

```
cmake -S . -B build            # fetches JUCE 8.0.4
cmake --build build --config Release --target SE02_VST3
```

`se02_render` is an offline tool (`se02_render patch.PRM out.wav [riff|lead|sweep|selfosc|env] [KEY=value ...]`)
for comparing the engine against hardware recordings.
