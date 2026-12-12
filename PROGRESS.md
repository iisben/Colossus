# COLOSSUS — progress

**Status:** DONE — all milestones M1–M17 complete; Definition of Done (Section 11) met. After 1.0: audit + 50 presets, below.

## Audit after 1.0 (December 2026)

**Scope.** Every source file, for real-time safety, numerical stability, parameter smoothing, state recall and
behaviour in a host; then 50 new factory presets. (The brief named docs/ARCHITECTURE.md, which does not exist; README,
DECISIONS and this file served instead.)

**Fixed, most severe first.** Regression tests are in `Tests/AuditTests.cpp`. Items 1–4 and the three
measured clicks in item 7 were confirmed by running them against a build of the 1.0 code; the rest were found by
reading the code.
1. One NaN / Inf sample from the host became permanent full-scale DC: it lived on in the reverb and delay feedback,
   and the soft clipper turns NaN into the ceiling. Input is now sanitised; a non-finite value that escapes a module
   resets the signal state and fades back in over 10 ms. 1.0: output 19.7 dB away from a clean render, for good.
2. A reopened session played through the previous impulse response until a background load finished. The impulse is
   now built inside setStateInformation.
3. Loading a preset, A/B or undo changed Bypass and Oversampling (and so the reported latency) mid-session.
4. Tempo-synced LFOs ran free instead of following the song position (0.52 and 0.23 cycles off after a jump).
5. Preset name, user impulse path and editor scale were tree properties written from several threads (a data race on
   save). They now live in `StateProps` behind one lock; old sessions still load.
6. Non-finite or out-of-range parameter values from a host went straight into the DSP; now sanitised.
7. Switches and automation that clicked now crossfade or glide: saturation curve (step 0.069 → 0.0003), shimmer
   direction (0.87 → 0.0017), Velvet Length (0.0084 → 0.00003), dual shimmer, psycho-bass device, rotary. Modules that
   re-engage no longer replay old audio, and engaging IMPACT mid-passage no longer fires a false hit.
8. IMPACT's sample counter overflowed (signed) after ~3 h at 192 kHz, 12 h at 48 kHz.
9. TIME's spectral engines spiked at high rates (a whole frame in one block): work is now spread and staggered
   (worst block 0.38 ms at 192 kHz / 256, budget 1.33 ms). Convolution could free a kernel on the audio thread when
   IRs were switched quickly, clicked on a cold kernel and accepted kernels built for another sample rate.
10. A missing user impulse failed silently (now "(not found)"); the root note rejected note names like "F#2".

**Left as is.** Engaging TIME clears its granular ring with a memset on the audio thread (worst block measured 0.26 ms
at 192 kHz / 256). FLAC user impulses were suspected but load through Core Audio (test added).

**50 presets** (98 in all; listed in MANUAL.md). Built for real sessions: aux-send returns, tempo-locked movement,
mono-safe bass, transient-driven hits. Measured in `Tests/PresetLabTests.cpp` (hidden `[.presetlab]`) against the 1.0
library's ranges. On their own material: mono loss ≤ 2.6 dB (1.0 library: 2.5), limiter at most −0.3 dB, CPU 0.8–5.2
%. On all ten source materials: mono loss ≤ 2.9 dB, limiter at most −0.6 dB, no negative correlation. Tuned by
measurement and musical reasoning, not by ear. A listening pass in a DAW is still to do.

**Verification.** `scripts/test.sh`: 100 test cases, 5924 assertions, all pass, 0 warnings (the safety battery,
realtime-allocation and mono tests now cover 98 presets). `scripts/bench.sh`: default 1.6–1.7 %, presets 0.8–5.2 %, every
module at maximum 8.3 % (the 1.0 code on the same day: 1.6 / up to 5.1 / 7.9–8.0 %). `scripts/validate.sh`: pluginval
strictness 10 passes on the installed VST3 and AU; `auval -v aufx Clss Bnra` passes.

## Final summary

**What was built.** COLOSSUS 1.0.0 (Benerator Audio, `Bnra`/`Clss`, `com.beneratoraudio.colossus`): a JUCE 8.0.15
effect (VST3, AU, Standalone; universal arm64 + x86_64, macOS 11+, ad-hoc signed, installed by `scripts/install.sh`)
with eight pillars plus SAFETY. WEIGHT (psycho-bass, sub synth, sub sine, contour), THICKNESS (doubler, ensemble,
unison, harmonizer, 3-band oversampled saturation, exciter, distortion), LOUDNESS (OTT, NY comp, transient shaper,
smile), WIDTH (M/S, frequency-dependent width, mono-safe Haas, velvet/all-pass decorrelators with transient guard),
SPACE (8/16-line FDN and Dattorro plate, ERs, distance, in-loop shimmer, freeze, ducking, gate, swell, delay,
partitioned convolution with 5 build-time generated IRs + user IRs), TIME (PaulStretch/MultiRes blur, spectral
freeze, granular cloud, resonator bank), MOTION (auto-pan/rotary + Doppler, breathing, filter, 2 LFOs + envelope,
8-slot matrix), IMPACT (hit detector, sub drop, tail boost, contrast, Braam) and SAFETY (bass mono, mono-safe, tilt,
K-weighted auto-gain, phase-aligned mix, oversampled soft clip + look-ahead limiter). A bipolar SIZE macro and 7
macros drive it all; a scalable vector UI (see "UI redesign" below: the monument, six macro pillars, stereo-field
sun, spectrum range, level columns, nine module pages + MOD, preset browser, A/B, undo/redo); 48 factory presets in
10 categories. README.md and MANUAL.md document it.

**Test results.** `scripts/test.sh`: 88 test cases, 2440 assertions (after the UI redesign), all pass, 0 compiler warnings (-Wall -Wextra).
Covers every module, latency (reported == measured, 4.0 ms at 48 kHz, fixed), dry/wet null, state round-trip,
block-size invariance (1/odd sizes), the Section 8 battery over all 48 presets + default at SIZE 0/25/50/75/100
(peak <= ceiling, no NaN/DC/runaway, tails < -90 dBFS within 2x decay, silence -> silence), mono compatibility,
zero audio-thread allocations, UI build/scale/snapshots. SIZE 100 on the test pad: RT60 9.5 s, correlation 0.39,
mono loss 1.6 dB, loudness +0.1 dB, pre-limiter peak -3.3 dBFS. `scripts/validate.sh`: pluginval 1.0.4 strictness 10
PASSES on VST3 and AU (and on the x86_64 slice under Rosetta); `auval -v aufx Clss Bnra` PASSES.

**CPU** (`scripts/bench.sh`, Apple M4 Pro, 48 kHz / 128, one core): default preset 1.5 %; factory presets 0.7–4.8 %
(worst: Braam Colossus 4.8 %); every module at maximum with 4x oversampling 7.5 %. Target was < 15 %.

**Known limitations.**
- Macro curves and presets were tuned against objective measurements (RT60, correlation, mono loss, loudness,
  peaks), not by ear; a listening pass may refine the voicing.
- Harmonizer layers have no formant preservation.
- Factory presets live in Colossus' own browser; hosts see one program (pluginval notes "current program -1" on AU).
- Ad-hoc signed, not notarized: on another Mac, Gatekeeper must be told to allow it.
- The UI was verified with offscreen snapshots, synthetic pointer tests and pluginval's editor tests, not hands-on in
  a DAW (text entry, popup menus, the file chooser and host-driven resizing have not been tried in a live window). CPU was measured
  on Apple Silicon only (Intel slice validated under Rosetta, not benchmarked).
- TIME textures and Doppler are wet-only and not latency-compensated (by design, per spec); user IRs up to 60 s / 2 ch.

**Three presets to try first.** *Cathedral of Ash* (Pads: SIZE-driven dark cathedral with convolution and a touch
of shimmer), *Void Choir* (Vocals: ducked hall + ping-pong delay, the words stay clear), *Braam Colossus* (Trailer:
one hit or held note becomes a trailer braam with sub drop and the Void IR).

## UI redesign: "Colossus 01 by iisben" (after M17)

The M14 editor (violet card dashboard, 1120 x 700, knobs and tabs) was replaced by a concept-driven interface: the
window is a building site in elevation, SIZE is the height of a black twin-slab monument dragged up from the ground,
the six macros are stone pillars, every other mark is a meter, and the nine modules are foundation stones in signal
order that open full parameter pages. No knobs; 1440 x 900, resizable 70-200 %. Design notes are in DECISIONS.md
("UI: Colossus 01 by iisben"), the user guide in MANUAL.md. DSP, parameters, presets and plug-in identity are
untouched; the only non-UI change is `formatValue` printing whole numbers for zero-decimal parameters.

- Files: `Source/UI/` Theme, Controls, Telemetry, Monument, Gauges, Foundation, Modules, ModulePage, PresetBrowser,
  TopBar; `PluginEditor`; `Tests/UITests.cpp`. Removed: MainPage, AdvancedPage, Visualizers.
- Verified: `scripts/build.sh` (VST3, AU, Standalone) with 0 warnings; `scripts/test.sh` 88 test cases, 2440
  assertions, all pass (UI tests: a snapshot of every view at several scales, a control for every parameter, synthetic
  pointer drags / resets / toggles and their undo steps); pluginval 1.0.4 strictness 10 passes on the VST3 in the build
  folder; an animated frame paints in about 1.7 ms at 1x and 6-7 ms at 2x (CoreGraphics, M4 Pro).
- Installed with `scripts/validate.sh`: pluginval strictness 10 passes on the installed VST3 and AU, and
  `auval -v aufx Clss Bnra` passes.
- Not done: no hands-on session in a DAW.

## Milestones

- [x] M1 Project skeleton (CMake, JUCE 8.0.15, Catch2, scripts, git)
- [x] M2 Parameters, smoothing, state, latency-compensated dry/wet, SAFETY
- [x] M3 WIDTH
- [x] M4 SPACE core (FDN, ER, pre-delay, damping, distance, ducking)
- [x] M5 Shimmer, Freeze, Dattorro plate, gate, swell, delay
- [x] M6 WEIGHT
- [x] M7 THICKNESS
- [x] M8 LOUDNESS
- [x] M9 TIME
- [x] M10 MOTION + mod matrix
- [x] M11 IMPACT
- [x] M12 Convolution + generated IRs
- [x] M13 Macro layer + tuning
- [x] M14 UI
- [x] M15 Factory presets
- [x] M16 Full test pass, pluginval, auval, CPU
- [x] M17 Docs + install script
- [x] UI redesign (Colossus 01 by iisben)
