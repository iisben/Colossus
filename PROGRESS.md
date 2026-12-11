# COLOSSUS — progress

**Status:** DONE — all milestones M1–M17 complete; Definition of Done (Section 11) met.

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
