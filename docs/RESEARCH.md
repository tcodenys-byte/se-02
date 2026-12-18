# SE-02 emulation: research notes and calibration decisions

Developed by **byte**. This file records what the hardware is known to do, where each fact came from,
and the number chosen in the code (`Source/engine/Engine.cpp`) for each one. Where a number is a
judgement call rather than a measurement, it says so, so it can be adjusted against a real unit.

## Architecture (confirmed)

| Fact | Source | Implementation |
|---|---|---|
| 3 discrete analog VCOs; waveforms tri, "narrow triangle" (sharktooth, OSC1/2), saw, square, wide pulse, narrow pulse; OSC3 has reverse saw instead of shark | Roland manual, v1.11 user guide, MusicTech | `oscNaive()`, PolyBLEP, 4x oversampled |
| VCOs are auto-tuned. CPU measures 9 points and interpolates correction 500x/s, so drift is very small | Studio Electronics design page (Tim Caswell) | drift is ±1.2 cents with tiny static offsets |
| Oscillators bleed slightly into the path at zero level | Sound On Sound (Gordon Reid) | `kBleed = 0.0025` |
| Mixer/VCF/VCA run hotter than a Model D at full mix ("warmth and grit") | Studio Electronics | `kMixDrive`, tanh ladder input, audio-taper mixer pots |
| 24 dB ladder, similar to Minimoog, bass loss with emphasis, "fizzy"/wispy top, whistling self-oscillation | SOS, Sonic State, MusicTech, KVR users | TPT ladder, tanh input + per-stage saturation, only partial bass compensation |
| Lowest cutoff and lowest self-oscillation are both about 50 Hz | SOS | `kCutoffMinHz = 50`, knob spans 8.7 octaves |
| Key track 0 / 33 / 67 / 100 % | manual | switches add 1/3 and 2/3 |
| Feedback is a post-VCA, pre-delay tap back into the filter, taken from the Boomstar (later revisions use a diode circuit) | SOS, Roland, SE | AC-coupled, diode-style limiter, 1.6x into the mixer. Howls in the upper third of the knob |
| VCA based on the Model D, dual gain stage, overdrives gently | SE, Roland | tanh with slight asymmetry |
| Envelopes ADS with REL switch (OFF / 1,2 / 2), MTRIG, invert, LFO-or-gate amp trigger | manual | `controlTick()` |
| Envelopes are digital, updated every 2 ms (PIC24), shaped from scope captures of a Model D at every dial marking | SE | 500 Hz control clock with RC smoothing (0.7 ms) |
| Envelope max time is about 14 s, and the fastest attack/release click | SOS | `kAttackNodes`, `kDecayNodes` |
| Glide: EXP (Model 55 style) or LIN (Model D style) | SE | one-pole vs linear ramp |
| LFO is digital with 9 waves (S&H, sine, tri, saw, ramp, sq1, sq2 wide, sq3 narrow, random), FREE / KEY / 1X modes, MIDI sync | manual, user guide | base rate. Random is slewed |
| MWHL switch: F (strong), H (weak), OFF. H is gentle compared with the Minimoog's over-sensitive vibrato | SOS | F = 7 semitones / 2.5 oct, H = 1 semitone / 0.8 oct |
| WHL MIX blends LFO with one XMOD source (A = O2→filter, B = O3→O2, C = O3→PW) | SE, manual | wheel adds to the selected XMOD amount |
| PWM LFO (firmware 1.10): triangle, rate/depth 0–127, pulse waves only | Roland v1.10 addendum | `COM_PWM_RATE` / `COM_PWM_DEPTH` |
| Velocity goes to filter contour only (no velocity to VCA) | MusicRadar, Sunshine Jones | `COM_DYNAMICS` |
| OSC2 in LO range gets no keyboard CV and FINE becomes coarse (v1.11) | v1.11 user guide | ±24 semitones |
| OSC3 LO does not go very slow (reviewers complain) | SOS, MusicTech, Mix | LO = 6 octaves below 8' |
| Delay is mono, digital, simple. Ranges from short "room" to long, and runs away at high regen | Elektronauts, MusicRadar, user guide | 3 ms – 1.2 s (exp), regen up to 1.06 with soft clip, 6.5 kHz loop LPF |

## PRM file format

Plain text, CRLF, `KEY(value);`. Knobs are 8-bit (0–255). Switches store the position index
**counted from the bottom of the panel switch** (index 0 is the lowest position). This reading is the
only one consistent with every patch we have:

* `LFO_MODE 0` = FREE (bottom), `LFO_SYNC 0` = Ø, `FLT_GATE 0` = GATE, `FLT_NORM 1` = NORM
* `CTRL_GLIDE_TYPE`: 0 OFF, 1 EXP, 2 LIN
* `FLT_REL`: 0 OFF, 1 "1,2", 2 "2"
* `LFO_OSC_SEL` / `LFO_FLT`: 0 OFF, 1 H, 2 F
* `OSC_XMOD`: 0 C, 1 B, 2 A
* `OSC_RANGE`: 0 LO … 5 2' (knob, counter-clockwise first). `OSC_WAVEFORM` likewise.
* `OSC_FINE1` = **OSC 2** fine, `OSC_FINE2` = **OSC 3** fine (OSC1 TUNE is master tune and is not
  stored, per the manual). Range is about ±8 semitones. The "Sultan Sweep" factory patch has
  FINE1=239 and FINE2=245, which come out as a fifth and a slightly detuned fifth.

## Firmware

`SE02_UPD.BIN` (v1.11) is a compressed image for the controller MCU. Its strings include the PRM
key names, but the sound engine is analog, so there are no audio DSP curves in it to extract.

## Calibration knobs worth checking against a real unit

`Engine.cpp` top section: `kContourOct`, `kKeytrackRef`, `kCutoffSpanOct`, emphasis curve
(`4.4 * x^1.2`), envelope node tables, delay time range, LFO rate range (0.04–80 Hz), feedback gain.
Rendering the same PRM on hardware and with `se02_render` gives a direct A/B comparison.

## Sources

* Roland SE-02 Owner's Manual (supplied) and v1.10 Additional Functions PDF
* Studio Electronics SE-02 product/design page (Tim Caswell)
* Gordon Reid, *Sound On Sound*, Roland SE-02 review
* MusicRadar, MusicTech, Tape Op, Sonic State, Ask.Audio reviews
* Sunshine Jones, *A User's Guide to the Roland/Studio Electronics SE-02* (v1.11) and "missing manual"
* Moog Minimoog Model D specifications (contour width 0–4 oct, attack 1 ms–10 s, decay 4 ms–35 s)
* Elektronauts, KVR, Gearspace and Audiofanzine owner threads

## Calibration against factory demos (round 1)

Seven factory patches (A-19 Thumbtacker, C-72 S&H 2, A-74 Franked Out, A-84 HarmonicRipple,
B-100 DA Lead 3, B-104 4th Banger, A-125 Sweepertrain) were rendered with the notes transcribed from
Roland's demo recordings and compared band by band, both on average and frame by frame per note.

* **LFO rate**: measured 46 -> 0.46 Hz, 59 -> 0.69 Hz, 109 -> 2.77 Hz, so `f = 0.134 * 1200^knob`
  (0.13-160 Hz). The first guess was ~3x too slow.
* **Filter**: knob 0 = 200 Hz at C2, ~7.5 oct span, contour 6.5 oct, emphasis max 4.4, output
  coupling 35 Hz. Band error dropped from 11.6 dB to 4.8 dB.
* **Envelopes** run at ~0.5x the times printed on the panel legend.
* **Bug fixed**: in KEY/1X mode the LFO now draws fresh random values at every restart
  (S&H 2 was silent before).

Known residual: Thumbtacker's filter sweep starts falling sooner on hardware than in the emulation.
Dry single-note recordings (no delay) from a real unit would pin down envelope timing further.

## Calibration round 2 (14 factory patches)

New hardware reference pairs: A-21 Snoop Up Jump, B-28 Muteboy, B-32 Synth Soaker, A-38 Mr Gone Bass,
B-40 DA Lead 2, A-89 Overlook, C-89 SE-02 Kick 2, C-95 The Kicker (C-35 Infected excluded: demo is
too heavily processed to transcribe reliably).

* **Absolute cutoff anchor.** The Kicker plays the filter's self-oscillation only (oscillators off,
  emphasis full, no keytrack). The hardware ping starts near 500 Hz and settles at ~61 Hz, so
  cutoff knob 67/255 is ~60 Hz. Round 1's 200 Hz base was far too high; the new mapping is 8 Hz at 0
  spanning 11.3 octaves, with a much deeper contour (13.5 oct at full).
* **Brightness comes from drive, not from cutoff.** With the lower cutoff, the other patches only
  match when the mixer (x3) and VCA (x6) stages saturate hard - consistent with users describing the
  SE-02 as "hot" and "gritty" next to a Model D.
* **Decay curve refit.** Decay 23 ~ 60 ms (kick ping), decay 120 ~ 230 ms (Thumbtacker's sweep),
  14 s at max.
* **Emphasis** raised to 5.6 so self-oscillation is strong and stable at the kick's level.
* Result: 4.04 dB mean band error over 14 pairs (round-1 code scored 6.9 on the same set).
  Remaining outliers: C-89 / C-95 top octaves (demo has extra click/air), A-84 above 10 kHz.

## Calibration round 3 (23 factory patches)

Added: B-17 Greg Pluck 2, A-57 Outbound, C-58 Noise Patrol, B-2 Polite Pluck, A-3 Little BigMan,
A-4 Sweetdreams, A-6 She Says Bass, C-14 Saw Hit, B-14 Zeow Pluck. Excluded from the fit: C-1 Sweep
Drone (the demo sweeps the cutoff by hand; brightness rises ~60 dB over 15 s with static patch data)
and A-9 80's Invert 1 (heavy feedback + cross-mod, demo pitch ambiguous - still an outlier at mid bands).

* The round-2 settings generalised well: 4.14 dB on the 23-pair set before refitting.
* Refit: cutoff span 12.8 oct (mid-knob brighter), keytrack reference lowered to note 12 (low notes
  less dark), contour 10.5 oct. 3.44 dB best; 3.50 dB chosen with base 7 Hz so the kick's settled
  ping stays ~70 Hz (hardware 61 Hz) instead of drifting to 85 Hz.

## Round 4: the INVERT switch and VCA overdrive (80's Invert 1)

* Every reference patch with the filter envelope set to INVERT (A-84, B-17, A-9, C-1, C-35) was among
  the worst matches. The engine subtracted the envelope from the cutoff (closing the filter below the
  knob setting). The hardware instead sits *open* by part of the contour amount and the envelope pulls
  it closed: cutoff + contour * (0.6 - env). C-1 Sweep Drone, previously written off as a hand sweep,
  is actually this: its long decay slowly releases the inverted envelope, so the sound opens over
  ~15 s with the patch untouched. It now matches within a few dB.
* A-9 80's Invert 1 was still ~20 dB too bright above 1 kHz. Tracking it down: the waveform made no
  difference, so the treble came from the 6x VCA overdrive re-adding harmonics after the filter. The
  hardware's output stage is far cleaner. VCA drive 6 -> 3 and mixer drive 3 -> 1.5.
* Same-patch check: A-84 HarmonicRipple and B-17 Greg Pluck 2 are the identical patch (fine tune
  191 vs 190), so their two demos are two independent tests of the inverted envelope.
* Result: 25 pairs (all INVERT patches now included), 3.80 dB mean; A-9 from ~12 dB to ~3.4 dB.
