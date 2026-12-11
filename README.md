# COLOSSUS

**Benerator Audio · Colossus 1.0.0**: an audio effect that makes any sound huge, vast, wide, deep and heavy without
mud or mono collapse. Built for dark electronic, cinematic, witch house and trailer work.

One giant **SIZE** knob takes any source from untouched (0) to colossal (100). Seven more macros (**Width, Depth,
Weight, Density, Air, Motion, Mix**) drive eight processing modules (WEIGHT, THICKNESS, LOUDNESS, WIDTH, SPACE, TIME,
MOTION, IMPACT), and an always-on SAFETY stage keeps the result mono-compatible, loudness-matched and below the
ceiling. See [MANUAL.md](MANUAL.md) for the full user guide.

| | |
|---|---|
| Formats | VST3, AU, Standalone (macOS universal: arm64 + x86_64, macOS 11+) |
| Channels | stereo in/out, mono in → stereo out |
| Sample rates | 44.1 – 192 kHz, any buffer size (including 1-sample and odd sizes) |
| Latency | fixed and reported to the host: 192 samples (4.0 ms) at 48 kHz, ≤ 4.2 ms at every rate (oversampling + limiter look-ahead) |
| CPU | default preset ≈ 1.5 % of one Apple M4 Pro core at 48 kHz / 128; worst factory preset ≈ 5 % |
| Presets | 48 factory presets in 10 categories, user presets, A/B, undo/redo |
| Identity | manufacturer `Bnra`, plug-in `Clss`, bundle id `com.beneratoraudio.colossus` |

## Build

Requirements: Xcode command line tools, CMake ≥ 3.22 and Ninja (`brew install cmake ninja`; `ccache` optional).
JUCE 8.0.15 and Catch2 3.16.1 are fetched by CMake (FetchContent, pinned tags).

```bash
scripts/build.sh
```

Builds everything into `build/` (Release, universal plug-ins, ad-hoc signed). Only errors and warnings are printed; the
full log is `logs/build.log`. Pass target names to build less, e.g. `scripts/build.sh Colossus_VST3`.

The five factory impulse responses (Cathedral, Silo, Tunnel, Canyon, Void) are generated at build time by
`tools/IRGen` and embedded in the binary. No third-party samples or IRs are used.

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

Runs the offline-render test suite (Catch2, 86 test cases): DSP correctness for every module, block-size
invariance, latency, state round-trip, macro targets, the safety battery over every factory preset, realtime
allocation checks and UI snapshots (`build/ui-snapshots/`). Prints one line per failure; full log `logs/test.log`.
`scripts/test.sh "[space]"` runs one group.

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
  PluginEditor.*         scalable editor shell (aspect-locked, 60–200 %)
  Params/                X-macro parameter table, layout, smoothing engine (macro + mod offsets)
  DSP/Engine.*           the signal chain, control ticks, metering
  DSP/<Pillar>/          Weight, Thickness, Loudness, Width, Space, Time, Motion, Impact, Safety
  DSP/Macro/             macro layer (SIZE and the seven macros)
  DSP/Common, Analysis/  shared DSP (oversampling, pitch shifter, transient/tonal splitter)
  Presets/               factory presets, preset manager (user files, A/B), undo history
  UI/                    theme, controls, visualisers, main page, Advanced tabs, top bar
Tests/                   offline-render tests (Catch2) and the CPU benchmark
tools/IRGen/             build-time impulse response generator
scripts/                 build, test, install, validate, bench
```

`PROGRESS.md` tracks milestones and the final summary; `DECISIONS.md` records every design decision and deviation.
