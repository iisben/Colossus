# COLOSSUS: progress

**Status:** 1.0 done, all milestones M1–M17 complete. After 1.0: audit + 50 presets, then the
follow-up fixes, both below.

## Audit after 1.0 (December 2026)

**Scope.** Every source file, for real-time safety, numerical stability, parameter smoothing, state recall and
behaviour in a host; then 50 new factory presets. (docs/ARCHITECTURE.md did not exist yet;
README, DECISIONS and this file served instead. It was written right after the audit.)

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

**Left as is.** Engaging TIME cleared its granular ring with a memset on the audio thread (worst block measured 0.26 ms
at 192 kHz / 256); fixed since, see the follow-up fixes. FLAC user impulses were suspected but load through Core Audio
(test added).

**50 presets** (98 in all; listed in MANUAL.md). Built for real sessions: aux-send returns, tempo-locked movement,
mono-safe bass, transient-driven hits. Measured in `Tests/PresetLabTests.cpp` (hidden `[.presetlab]`) against the 1.0
library's ranges. On their own material: mono loss ≤ 2.6 dB (1.0 library: 2.5), limiter at most −0.3 dB, CPU 0.8–5.2
%. On all ten source materials: mono loss ≤ 2.9 dB, limiter at most −0.6 dB, no negative correlation. Tuned by
measurement and musical reasoning, not by ear. A listening pass in a DAW is still to do.

**Verification.** `scripts/test.sh`: 100 test cases, 5924 assertions, all pass, 0 warnings (the safety battery,
realtime-allocation and mono tests now cover 98 presets). `scripts/bench.sh`: default 1.6–1.7 %, presets 0.8–5.2 %, every
module at maximum 8.3 % (the 1.0 code on the same day: 1.6 / up to 5.1 / 7.9–8.0 %). `scripts/validate.sh`: pluginval
strictness 10 passes on the installed VST3 and AU; `auval -v aufx Clss Bnra` passes.

## Follow-up fixes

Writing `docs/ARCHITECTURE.md` turned up 14 more issues. They are fixed here, together with the one the audit had left
as is. The new regression tests are in `Tests/AuditTests.cpp`; each was seen to fail when the code it guards was broken on
purpose.

1. The recovery from a NaN inside the chain (audit, item 1) had no test. Now every stage is run on NaNs in turn.
2. CMake looked for `Tools/IRGen`, but the folder is `tools/IRGen`. On a case-sensitive disk the plug-in was built
   without its five factory impulses, and without an error. The path is correct now and a missing generator stops CMake.
3. `scripts/test.sh` and `scripts/bench.sh` failed on a fresh clone (no `logs/` folder), and `scripts/build.sh` needed
   ccache, which the README calls optional.
4. Synced S&H and Drift took other random values on every loop pass and every bounce. The values now belong to the song
   position. Occult Signal and Witchlight Arp, the two factory presets that use a synced S&H, therefore have a new
   pattern while the host plays. Their loudness over 160 s of drums and pad moved by no more than 0.15 dB.
5. Switching TIME or the convolution on cleared 8 and 37 MB of buffers on the audio thread (sizes at 192 kHz). Those
   buffers are now marked empty instead. At 192 kHz / 64 samples (0.33 ms per block) switching the convolution on costs
   0.003 ms instead of 0.16 ms, TIME 0.03 instead of 0.07 ms, SPACE with the convolution in use 0.06 instead of 0.22 ms.
6. The impact light could flash once when playback was prepared again after a hit.
7. Leftovers in the code: a second table of LFO note lengths, three unused values in the mod matrix, a plate level
   constant of 1.0 whose comment named a test that does not exist, and FLAC missing from the LOAD IR hint.
8. README, MANUAL and this file: what the Oversampling setting covers, where impulses are prepared, the number of
   macros and tests, the missing `docs/`.
9. Two pairs of parameters had the same name in a host's automation menu (found with Plug-in Bench while verifying).
   TIME's Density is now Grain Density and SPACE's Mod Depth is Reverb Mod, as the mod matrix already called them. The
   parameter IDs are the same, so sessions, presets and automation are not affected.
10. SPACE's delay replayed old echoes after Multitap. That mode left the second delay line standing still, so going back
    to Stereo or Ping-Pong played whatever the line still held, however old. Stepping through presets was enough:
    Quarter Echo Send, Countdown, Quarter Echo Send gave echoes at -12 dB after 20 s of silence. The unused line now
    runs on silence. Found while checking the fixes above; the test is in `Tests/SpaceTests.cpp`.
11. Switching SPACE off and on again replayed the convolution's old tail, however old, at nearly full level (-1 dB in
    the test). SIZE or Braam did the same where they switch SPACE on. SPACE stopped without marking the convolution as
    stopped, so it was not emptied on the way back. This was in from the start of the convolution (M12), and 18 presets
    use it.
12. Filters did the same, more quietly: a control moved away during music and back in silence let out a few
    milliseconds of old sound, mostly between -60 and -30 dB, up to -10 dB for Bass Mono after loud, wide material.
    Some filters stood still while their control was off (Bass Mono, Tilt, Loudness Comp, SAFETY's own switch, Ensemble,
    Distance, Decorrelation, Haas); they are now cleared or follow the signal. The plate's damping filter closed
    completely at very short decays (Decay, High Decay, Damping, Size); it now stays open by 1 Hz.
13. Distance's filter also clicked in the direct sound when the reverb came on while the delay ran (step 0.13 →
    0.00004) and when Distance was raised from 0 (0.041 → 0.0004).
14. Switches and layers that clicked, all of them since 1.0. Bass Mono, Mono Safe and Soft Clip switched from one sample
    to the next, Auto Gain took Loudness Comp away at once, and Braam's limits made SPACE's settings jump. They fade or
    glide now. A layer of THICKNESS (Doubler, Unison, +1 Oct, +7 Semis, Ensemble) or TIME's grain cloud that came in
    during playback recorded the middle of the sound as a step and played it one delay later. Its input fades in over
    10 ms now, except at the start of playback. Largest step with a 60 Hz tone (0.3 left, 0.15 right unless noted):

    | Switch | before | after |
    |---|---|---|
    | Bass Mono off | -23 dB | -83 dB |
    | Mono Safe off (side louder than mid) | -19 dB | -81 dB |
    | Soft Clip off (tone at 0.9) | -29 dB | -83 dB |
    | Auto Gain off, with Loudness Comp | -36 dB | -61 dB |
    | Doubler 0 → 40 / THICKNESS on with it | -28 / -24 dB | -80 / -77 dB |
    | Unison, +1 Oct, +7 Semis 0 → 40 | -35, -27, -27 dB | -86, -73, -79 dB |
    | TIME on with grains | -18 dB | -72 dB |
    | Braam on while SPACE runs | -32 dB | -65 dB |

    With a chord instead of the tone, the treble at the moment of the switch no longer rises above the steady sound.
15. Unison voices added during playback started right on top of the dry sound and took seconds to drift to their own
    delays (3 ms and more). Since the audit they restart when they come in, but did so before their delay was set.
16. The beginning of playback was wrong. The modules were reset before they knew their settings, so for the first 20 to
    250 ms they faded in and their settings glided while the dry signal passed. It happened on the first start of a fresh
    instance, when a host restored the settings after `prepareToPlay`, and when they had been changed while playback was
    stopped. Anything that begins with a hit, as an offline render may, came out wrong: the 100 % wet send presets let the
    dry hit through, the first 10 ms of Seance Radio and Occult Signal were some 20 dB too loud, and a reverb with 8
    lines answered 11 dB too weakly. The tail reported before the first block was too short in 83 presets. Now the engine
    settles right before the first sample, and every start with the same settings is the same to the last bit.
17. A host can stop the plug-in without preparing playback again (VST3 `setProcessing`, Audio Unit `Reset`). Colossus
    ignored that: old tails went on when playback started again, also into a bounce, and settings changed meanwhile glided
    in. Such a stop now leads to a clean start. Auto Gain keeps the level it has learned, except in an offline render. The
    search for leftovers found more that only `prepareToPlay` used to clear: the random generators of TIME's spectral
    engine and grain cloud, the delay's drift, and a change of impulse that was still under way. The LFOs and IMPACT also
    moved the settings of other modules from where they had stopped.

**Verification.** `scripts/test.sh`: 107 test cases, 6337 assertions, all pass, 0 warnings. 204 renders compared with
the audited code (every preset with the host stopped and playing, and everything on at four sample rates): bit-identical
but for the two presets in item 4 while the host plays. `scripts/bench.sh`: default 1.6 %, presets 0.8–5.1 %, every
module at maximum 8.3 %, as before. A fresh copy without `logs/` and without ccache, on a case-sensitive disk, builds
with 0 warnings and passes the suite. `scripts/validate.sh`: pluginval strictness 10 passes on the VST3 and the AU, and
so does auval. Plug-in Bench 1.1 (full run on the VST3, 39 checks): no failures. Two of its warnings stay. Memory that
grows while playback is prepared over and over is freed memory that macOS keeps for a while: over 2000 cycles the heap
stayed at 112 MB and the process levelled off. And mono output is refused because the plug-in is stereo out by design.

Items 10 to 13 came after that. With them, `scripts/test.sh` passes 110 test cases with 6423 assertions and 0 warnings.
Of 212 renders (every preset with the host stopped and playing, modules being switched on and off at four sample rates)
208 are bit-identical to the code before them, all presets among them. The other four switch the reverb while the
delay runs and differ from that moment on (the click of item 13). A search moved every parameter but the matrix's
routing away during music and back in silence, 5600 times with six different base settings. Nothing comes back above
-120 dB but tails that are still fading (delay, resonator, reverb). pluginval strictness 10 passes on the VST3 in the
build folder. auval only sees an installed Audio Unit and has not been run again.

Items 14 and 15 came next. With them, `scripts/test.sh` passes 112 test cases with 6478 assertions and 0 warnings. Of
the same 212 renders 208 are bit-identical to the code before these two items, all presets among them; the other four
switch TIME on while the sound runs. The search for old sound was repeated, 4276 changes in four rounds: nothing comes
back. pluginval strictness 10 passes again on the VST3 in the build folder. `scripts/bench.sh`: default 1.7 %, presets
0.8–5.2 %, every module at maximum 8.4 %, which is 0.1 points more than before.

A second search moved every parameter but the matrix's routing 5034 times during a steady 60 Hz tone (wide, mostly side,
loud). The controls of item 14 stay below -48 dB in every move, and nothing got louder. These still step above -40 dB:

- the reverb (-25 dB) or the delay (-30 dB) coming in, left alone on purpose (see DECISIONS);
- changes of the delay mode (-25 dB), of the reverb's algorithm, lines, matrix and shimmer mode, of TIME's window, mode
  and chord, and of WIDTH's decorrelation type (-27 dB or less);
- the convolution going out and WIDTH coming in (-35 dB or less);
- knobs thrown across their whole range: Root -16 dB, Air Shelf -21 dB, the others -29 dB or less.

Item 16 came next. With it, `scripts/test.sh` passes 119 test cases with 6751 assertions and 0 warnings.

- Three starts were compared with that of a fresh instance: settings restored after `prepareToPlay`, another preset
  played before, and a second start. All three are bit-identical in all 98 presets at 44.1, 48, 96 and 192 kHz, and so are
  1423 single settings (every parameter at several values, all modules on). Before, none was, and 96 to 98 presets were
  off by more than -40 dB in the first 0.3 s.
- The sound after the start has not changed. With 2 s of silence before the music, the level of 118 renders moved by
  0.001 dB (median) and 0.41 dB (worst). The old code moved as much between its own first and second start, because the
  reverb's random movement went on from wherever it was.
- The first block takes 0.08 ms at 48 kHz / 64 samples (median; before: 0.07 ms) and 0.22 ms at 192 kHz / 256 (0.18 ms),
  out of 1.33 ms. It does not allocate.
- 38 deliberate breaks, one at a time, covering every part of the change: each makes a test fail.
- pluginval strictness 10 passes on the VST3 in the build folder. `scripts/bench.sh`: default 1.7 %, presets 0.8–5.2 %,
  every module at maximum 8.4 %, as before. auval came after item 17.

Item 17 came after that. `scripts/test.sh` now passes 121 test cases with 6814 assertions and 0 warnings.

- An instance that has played other settings and was then stopped by the host starts like a fresh one, to the last bit:
  half of the presets, and 1423 single settings (offline, so that Auto Gain starts over too). Before, all 98 presets went
  on sounding after the stop, with a peak of -10 dB in the middle case.
- Starts after `prepareToPlay` have not changed: 118 renders each at 48 and 96 kHz are bit-identical to the code before.
- 15 deliberate breaks, one at a time: 14 make a test fail. The other one, a ramp that is over before any sound reaches
  it, does not change a bit of the output.
- pluginval strictness 10 passes on the VST3 in the build folder, and a full run of Plug-in Bench has no failures. It
  warns that memory grows by 2.5 MB each time playback is prepared again. This is not a leak: over 49 preparations the
  memory in use stays at 112.2 MB, and macOS keeps what was freed. The committed code does the same.
- `scripts/bench.sh`: default 1.7 %, presets 0.8 to 5.3 %, everything at maximum 8.4 %, as before.

On 12 December 2026 this build was installed with `scripts/validate.sh --no-build`: pluginval strictness 10 passes on the
installed VST3 and Audio Unit, and auval passes. A small host also sent the installed Audio Unit a real `Reset` after two
seconds of noise. In the silence that followed, the version installed before went on at -11 dB, the new one is silent
(-140 dB).

Which hosts send the call, and when, is known from their developers' lists and forums only: Logic when playback starts
or jumps, Ableton Live when it stops. It has not been tried in a DAW.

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
block-size invariance (1/odd sizes), the safety battery over all 48 presets + default at SIZE 0/25/50/75/100
(peak <= ceiling, no NaN/DC/runaway, tails < -90 dBFS within 2x decay, silence -> silence), mono compatibility,
zero audio-thread allocations, UI build/scale/snapshots. SIZE 100 on the test pad: RT60 9.5 s, correlation 0.39,
mono loss 1.6 dB, loudness +0.1 dB, pre-limiter peak -3.3 dBFS. `scripts/validate.sh`: pluginval 1.0.4 strictness 10
PASSES on VST3 and AU (and on the x86_64 slice under Rosetta); `auval -v aufx Clss Bnra` PASSES.

**CPU** (`scripts/bench.sh`, Apple M4 Pro, 48 kHz / 128, one core): default preset 1.5 %; factory presets 0.7–4.8 %
(worst: Braam Colossus 4.8 %); every module at maximum with 4x oversampling 7.5 %. Target was < 15 %.

**Known limitations.**
- Macro curves and presets were tuned against objective measurements (RT60, correlation, mono loss, loudness,
  peaks), not by ear; a listening pass may refine the voicing.
- Harmonizer layers have no formant preservation (added later, see "Sound quality" below).
- Factory presets live in Colossus' own browser; hosts see one program (pluginval notes "current program -1" on AU).
- Ad-hoc signed, not notarized: on another Mac, Gatekeeper must be told to allow it.
- The UI was verified with offscreen snapshots, synthetic pointer tests and pluginval's editor tests, not hands-on in
  a DAW (text entry, popup menus, the file chooser and host-driven resizing have not been tried in a live window). CPU was measured
  on Apple Silicon only (Intel slice validated under Rosetta, not benchmarked).
- TIME textures and Doppler are wet-only and not latency-compensated (by design); user IRs up to 60 s / 2 ch.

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

## Sound quality (12 December 2026, branch `quality-strong`)

Every effect was rebuilt or reworked to stand next to good commercial plug-ins: harmonizer and shimmer, hall and plate,
convolution and its five spaces, limiter, saturation/exciter/distortion, bass, multiband and parallel compression, blur,
freeze and grains. The factory presets were adjusted to match. New controls: *Keep Formants* and the *Iron* curve.

- Measurements, before and after: [docs/QUALITY.md](docs/QUALITY.md). Decisions: DECISIONS.md, "Sound quality".
- Verified: 145 test cases pass; pluginval strictness 10 and a full Plug-in Bench run pass on the VST3 in the build
  folder. Default preset 2.0 % of one core, worst preset 8.5 %, latency 9.0 ms at 48 kHz.
- Added the same day: four recorded spaces (Covered Slip, Yarn Store, Submarine, Shelter) from the Sonic Palimpsest
  library, CC BY 4.0, prepared by `tools/Spaces/prepare_spaces.py`; the Impulse menu has headings. 147 test cases pass.
- Eight presets in a new category, *Recorded Spaces* (two per place; 106 presets in all), 2.9 to 7.2 % of one core.
- Installed on 12 December 2026 (VST3, AU, Standalone); pluginval strictness 10 passes on the installed VST3 and AU, and
  `auval -v aufx Clss Bnra` passes. The version before is kept in `Backup/` (outside git).
- 13 December 2026: the clicks that switches and lists still made during playback are fixed (reverb algorithm, lines
  and matrix, delay mode, TIME's window and blur mode, the resonator chord, the decorrelator type, WIDTH, reverb,
  delay and convolution coming on). Measured as the largest second difference of a steady 60 Hz tone: the worst went
  from -6.6 dB (WIDTH on, loud tone) and -19 dB (TIME's window) to -56 dB or quieter everywhere; see
  [docs/QUALITY.md](docs/QUALITY.md), section 10. The search is a hidden test (`[.clicksearch]`,
  Tests/ClickSearchTests.cpp), the result a permanent one ("Lists and switches change without a step"). CPU is
  unchanged within the run-to-run spread (default preset 2.2 %, worst preset 9.0 %, stress case 15.1 %).
  Installed the same day (VST3, AU, Standalone); pluginval strictness 10 passes on the installed VST3 and AU, and
  `auval -v aufx Clss Bnra` passes.
- 14 December 2026: the standalone app was dropped (VST3 and AU only), the build made portable, and a GitHub Actions
  workflow builds on macOS, Windows and Linux. Published to GitHub (iisben/Colossus) with a release page.
- 14 December 2026, 1.0.1: a Windows user reported dropouts in FL Studio. The sanitizers found the grain reader
  reading one row past its interpolation table when a fractional position rounded up to 1 in single precision (rare,
  harmless on the Mac, garbage on Windows). Fixed; a new test steps through every preset while audio plays.
- 14 December 2026, 1.0.2: a new preset name or impulse file (with no knob moving) now marks the project as changed
  in VST3 hosts, so the host's save prompt, autosave and crash recovery keep it. A test replays a crash from an
  autosave. Audio Unit hosts are not told (JUCE has no way to); they keep it at the next save or knob change.
- Open: a listening pass (nobody has heard it yet) and a session in a DAW; the Windows and Linux builds have not been
  tried in a DAW by us.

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
- [x] Sound quality: all effects reworked (listening pass open)


---

The four recorded spaces (Covered Slip, Yarn Store, Submarine, Shelter) are adapted from the
[Sonic Palimpsest Impulse Response Library](https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/),
© 2022 Sonic Palimpsest team, University of Kent, licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
The changes made to them are listed in `Assets/Spaces/LICENSE.txt`. The authors do not endorse this plug-in.
