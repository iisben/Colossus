# COLOSSUS

**Colossus 01 by iisben** (Benerator Audio · version 1.0.0): an audio effect that makes any sound huge, vast, wide,
deep and heavy without mud or mono collapse. Built for dark electronic, cinematic, witch house and trailer work.

One control, **SIZE**, takes any source from untouched (0) to colossal (100). Seven more macros (**Width, Depth,
Weight, Density, Air, Motion, Mix**) drive eight processing modules (WEIGHT, THICKNESS, LOUDNESS, WIDTH, SPACE, TIME,
MOTION, IMPACT), and an always-on SAFETY stage keeps the result mono-compatible, loudness-matched and below the
ceiling. See [MANUAL.md](MANUAL.md) for the full user guide.

**The interface is the idea.** There are no knobs. The window is a building site drawn as one architectural
elevation: SIZE is the height of a black monument you drag up out of the ground (at 0 it is no taller than the human
figure beside it, at 100 it leaves the frame), the six macros are stone pillars you raise, and every other mark is a
meter: the sun's rays behind the monument are the stereo field, the mountain range at its foot is the spectrum, the
columns at the window's edges are the levels. The nine modules lie under it as foundation stones in signal order;
each opens a page with every one of its parameters. 1440 × 900 by default, vector-drawn, resizable 70–200 %.

| | |
|---|---|
| Formats | VST3, AU, Standalone (macOS universal: arm64 + x86_64, macOS 11+) |
| Channels | stereo in/out, mono in → stereo out |
| Sample rates | 44.1 – 192 kHz, any buffer size (including 1-sample and odd sizes) |
| Latency | fixed and reported to the host: 432 samples (9.0 ms) at 48 kHz, ≤ 9.2 ms at every rate (linear-phase bands, oversampling, limiter look-ahead) |
| CPU | default preset ≈ 2.0 % of one Apple M4 Pro core at 48 kHz / 128; worst factory preset ≈ 8.5 % |
| Presets | 106 factory presets in 11 categories, user presets, A/B, undo/redo |
| Window | 1440 × 900 (opens smaller on small screens), resizable 70–200 %, aspect-locked |
| Identity | manufacturer `Bnra`, plug-in `Clss`, bundle id `com.beneratoraudio.colossus` |

## Build

Requirements: Xcode command line tools, CMake ≥ 3.22 and Ninja (`brew install cmake ninja`; `ccache` optional).
JUCE 8.0.15 and Catch2 3.16.1 are fetched by CMake (FetchContent, pinned tags).

```bash
scripts/build.sh
```

Builds everything into `build/` (Release, universal plug-ins, ad-hoc signed). Only errors and warnings are printed; the
full log is `logs/build.log`. Pass target names to build less, e.g. `scripts/build.sh Colossus_VST3`.

Nine impulse responses are embedded in the binary. Five (Cathedral, Silo, Tunnel, Canyon, Void) are generated at build
time by `tools/IRGen`. Four (Covered Slip, Yarn Store, Submarine, Shelter) are recordings in `Assets/Spaces`, adapted from
the [Sonic Palimpsest Impulse Response library](https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/), © 2022
Sonic Palimpsest team, University of Kent, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
`tools/Spaces/prepare_spaces.py` makes them from the original download; the build does not need it. **The credit has to
stay** in the manual and in the tooltip of the Impulse menu (`Assets/Spaces/LICENSE.txt`).

## Install

```bash
scripts/install.sh
```

Copies `Colossus.vst3` to `~/Library/Audio/Plug-Ins/VST3`, `Colossus.component` to
`~/Library/Audio/Plug-Ins/Components` and `Colossus.app` to `~/Applications`, then restarts the Audio Unit registrar
so hosts pick up the new build. Only Colossus' own bundles are replaced. User presets live in
`~/Library/Audio/Presets/Benerator Audio/Colossus`.

## Test and validate

```bash
scripts/test.sh
```

Runs the offline-render test suite (Catch2, over 140 test cases): DSP correctness for every module, block-size
invariance, latency, state round-trip, macro targets, the safety battery over every factory preset, realtime
allocation checks, and the UI: a snapshot of every view (`build/ui-snapshots/`), a control for every parameter,
synthetic pointer drags / clicks with their undo steps, and the paint cost of a frame. Prints one line per failure;
full log `logs/test.log`. `scripts/test.sh "[space]"` runs one group, `"[ui]"` the interface tests.

```bash
scripts/validate.sh
```

Installs, then runs [pluginval](https://github.com/Tracktion/pluginval) at strictness 10 on the installed VST3 and AU,
then `auval -v aufx Clss Bnra`. pluginval's macOS release is downloaded into `tools/pluginval` on first use.

```bash
scripts/bench.sh
```

CPU benchmark at 48 kHz / 128 samples: the default preset, every factory preset and an every-module-maxed stress
case. Table in `logs/bench.txt`.

## Project layout

```
Source/
  PluginProcessor.*      APVTS, state, IR loading, presets/undo wiring
  PluginEditor.*         editor shell: one 1440 x 900 canvas scaled as a whole (aspect-locked, 70–200 %), views, hints, undo gestures
  Params/                X-macro parameter table, layout, smoothing engine (macro + mod offsets)
  DSP/Engine.*           the signal chain, control ticks, metering
  DSP/<Pillar>/          Weight, Thickness, Loudness, Width, Space, Time, Motion, Impact, Safety
  DSP/Macro/             macro layer (SIZE, Width, Depth, Weight, Density, Air, Motion; Mix is the engine's dry/wet)
  DSP/Common, Analysis/  shared DSP (oversampling, polyphonic pitch shifter, FFT tables, transient/tonal splitter)
  Presets/               factory presets, preset manager (user files, A/B), undo history
  UI/                    theme, controls (pillars, bars), telemetry models, the monument, level columns,
                         foundation (signal chain), module pages, preset browser, top bar
Tests/                   offline-render tests (Catch2) and the CPU benchmark
tools/IRGen/             build-time impulse response generator
tools/Render/            renders audio files with any settings (target ColossusRender)
scripts/                 build, test, install, validate, bench
docs/QUALITY.md          sound quality of each effect: what was measured, before and after, and what is open
docs/ARCHITECTURE.md     how the code fits together: signal chain, threads, parameters, state, NaN handling, tests
```

`PROGRESS.md` tracks milestones and the final summary; `DECISIONS.md` records every design decision and why it was taken.
