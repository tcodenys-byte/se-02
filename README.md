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

| Hardware | Plugin |
|---|---|
| Mode switch PATCH / SEQ / SONG | same (SONG mode isn't emulated) |
| PATCH: `[A]-[C]`, `[USER]` + number keys, or VALUE | same. `-`/`+` keys step through patches |
| COMP, PLAY, TRANSPOSE, OCT-/OCT+ | same. Shift-click OCT± changes transpose. Right-click OCT± resets octave |
| `[COMP]+[PLAY]` patch setup | **SETUP** button |
| VALUE push = Write | click **WRITE** under VALUE, or **SAVE** |
| SEQ: NOTE / GATE / GLIDE / PRM / PERFORM | click a step to select it (shift adds more), then turn VALUE. Right-click toggles a step on/off. In NOTE mode, playing a MIDI key enters the note. In PRM mode, move any knob to record it into the selected steps |
| `■/▶` (MANUAL) | starts/stops the sequencer (follows host transport when SEQ SYNC = HOST) |

## Building

```
cmake -S . -B build            # fetches JUCE 8.0.4
cmake --build build --config Release --target SE02_VST3
```

`se02_render` is an offline tool (`se02_render patch.PRM out.wav [riff|lead|sweep|selfosc|env] [KEY=value ...]`)
for comparing the engine against hardware recordings.
