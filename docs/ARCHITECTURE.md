# COLOSSUS: Architecture

How the code is put together: the order audio passes through it, which thread runs what, how a parameter reaches the
DSP, what is saved where, what happens to a NaN, and how it is all tested. Checked against the code of 12 December 2026:
the audit after 1.0 (commit `6c2db3b`) and the [follow-up fixes](../PROGRESS.md#follow-up-fixes).

| Read | for |
|---|---|
| [README](../README.md) | build, install and test commands, folder layout |
| [MANUAL](../MANUAL.md) | what each module does; every parameter with its ID, range and default |
| [DECISIONS](../DECISIONS.md) | why each choice was made. It is a log, so later entries win: the [audit section](../DECISIONS.md#audit-after-10) replaces the older lines on LFO sync, impulse loading and kernel pick-up |
| [PROGRESS](../PROGRESS.md) | milestones, measurements and [what the audit fixed](../PROGRESS.md#audit-after-10-december-2026) |

```
ColossusAudioProcessor                   Source/PluginProcessor.*
  apvts          the parameters          Source/Params/ParamDefs.h, ParamLayout.*
  props          the other saved state   Source/Presets/StateProps.h
  history        undo / redo             Source/Presets/UndoHistory.*
  presets        presets, A/B            Source/Presets/PresetManager.*, FactoryPresets.*
  meters         audio → editor data     Source/Shared/Meters.h
  paramEngine    effective values        Source/Params/ParamEngine.*
  engine         the signal chain        Source/DSP/Engine.*
    macros         SIZE and six more     Source/DSP/Macro/MacroLayer.*
    modMatrix      LFOs, envelope        Source/DSP/Motion/ModMatrix.*
    nine modules                         Source/DSP/<Module>/
  irLoader       one background thread for impulse responses

ColossusAudioProcessorEditor             Source/PluginEditor.*, Source/UI/
```

## 1. Signal chain

`Engine` owns every module and always runs them in this order:

```
host input (mono is copied to both channels; NaN / Inf samples become 0)
  │
  ├─────────────────────────► bypass delay (full latency) ─────────────┐
  ▼                                                                    │
clamp to ±1000, × Input                                                │
  ├─► input meters, envelope, loudness, transient analysis             │
  ├─► dry delay (THICKNESS latency) ───────┐                           │
  ▼                                        │                           │
WEIGHT → THICKNESS → LOUDNESS → WIDTH      │                           │
  → SPACE → TIME → MOTION → IMPACT         │                           │
  ▼                                        │                           │
SAFETY, wet part                           │                           │
  ▼                                        │                           │
Output × (dry + Mix × (wet − dry)) ◄───────┘                           │
  ▼                                                                    │
SAFETY, output part                                                    │
  ▼                                                                    ▼
fade-in after a recovery (section 5) ───────────────────────► bypass crossfade ─► host, output meters
```

- **SAFETY is split in two.** The wet part (DC blocker, Bass Mono, Mono Safe, Tilt, Auto Gain, Loudness Comp) follows
  the `sf_on` switch. The output part (soft clip, true-peak limiter with 4 ms look-ahead, clamp to the ceiling) runs on the dry/wet
  mix and cannot be switched off; only the soft clip has a switch, `sf_clip`.
- **Bypass comes after all of it.** A bypassed instance passes the host's input, delayed by the reported latency, while
  the chain keeps running underneath. The host's bypass (`processBlockBypassed`) and the `bypass` parameter share this
  path and its 20 ms crossfade.
- **IMPACT is not a serial stage.** It detects hits in the transient analysis, adds a sub drop to the wet signal just
  before SAFETY, and sends SPACE two control values per tick: a send/decay boost and a wet duck (`SpaceImpactControl`).
- **Braam is not DSP.** `Engine::applyBraam()` puts floors and ceilings on eight THICKNESS and SPACE parameters, and
  Braam engages both modules. The limits glide in and out like the values they bound.
- **The transient analysis runs once**, on the trimmed input. LOUDNESS, WIDTH, SPACE and IMPACT read it delayed by the
  THICKNESS latency, so it lines up with the audio they receive.

### Chunks and control ticks

`Engine::process()` cuts every host block into chunks of at most 32 samples (`dsp::kTick`) and runs `controlTick()`
every 32 samples. The count carries over between host blocks, so the output does not depend on the host's block size.
A tick first works out the effective value of every parameter (section 3), then calls each module's
`updateControl()`. Level changes are ramped across the tick (`dsp::Ramp`).

### How playback starts

`Engine::reset()` makes a start sound as if the settings had always been in place. It snaps the parameter smoothers,
runs one control tick so that every module knows its settings, and then resets the modules. Their fades and ramps land
on the targets, so the first sample is processed like any later one.

It runs twice: at the end of `prepareToPlay`, because a host may ask for the tail before anything plays, and right
before the first block, because some hosts restore the state after `prepareToPlay` and the tempo only comes with the
audio.

Some hosts stop or jump without preparing again. They send VST3 `setProcessing (false)` or an Audio Unit `Reset`, which
JUCE passes on as `AudioProcessor::reset()`, on any thread. `Engine::restart()` only sets a flag, and the next block is
then treated as a first one. One thing outlives such a stop: the level that Auto Gain has learned, unless the host
renders offline. A bounce must not depend on what was played before it.

A module's `reset()` therefore has to

- clear every filter and delay line, and start its oscillators and random generators over;
- put every fade and ramp at its target;
- forget what `updateControl()` keeps from earlier ticks, above all the filter designs. These are renewed only when a
  setting has moved far enough, so one left from before would change the next start slightly;
- not allocate. It also runs on the audio thread.

The tests tagged `[start]` in `AuditTests` compare starts bit by bit, whatever the instance did before.

### When a module runs

A macro can engage a module whose own switch is off:

| Module | Engaged by |
|---|---|
| WEIGHT | `w_on`, SIZE above 40, Weight above 0 |
| THICKNESS | `t_on`, Width, Density or Air above 0, Braam |
| LOUDNESS | `l_on`, Density above 0 |
| WIDTH | `wd_on`, SIZE above 40, Width above 0 |
| SPACE, reverb | `s_on`, SIZE above 40, Depth above 0, Braam |
| SPACE, convolution | `c_on` while the reverb is engaged |
| SPACE, delay | `d_on` |
| TIME | `tm_on` |
| MOTION and the mod matrix | `mo_on`, Motion above 0 |
| IMPACT | `im_on` (Braam needs `im_on` and `im_braam`) |
| SAFETY, wet part | `sf_on` |

The rules live in `MacroLayer::apply()` and `Engine::controlTick()`. `moduleByMacro()` in `Source/UI/Modules.cpp`
repeats them for the editor's MACRO label, so change both together.

WEIGHT to MOTION fade in and out over 20 to 30 ms (`dsp::Enabler`). Once faded out they skip their processing, and they
start from cleared state when engaged again. That happens on the audio thread, so two very large buffers are not
overwritten but marked as empty: TIME's grain rings and the convolution's input history (8 MB and 37 MB at 192 kHz)
count what was recorded since the last reset and never read past it. All other delay lines are cleared; at 192 kHz that
takes about 0.06 ms for the reverb and 0.03 ms for the delay (Apple M4 Pro).

The same rule holds for the parts of a module. A filter or delay line that is out of the path, because its control is at
zero or its mode is not in use, is cleared or keeps running. If it stood still, the sound it held would come out later.
A part with its own stop mark (`revIdle`, `dlyIdle`, `convIdle` in SPACE) needs it set when the whole module stops too.

A delay line that starts empty in the middle of a sound records a step and plays it one delay later, when the fade-in of
its level is long over. A THICKNESS layer that comes in, and TIME when it is switched on, therefore fade their input in
over 10 ms as well (`kFeedFadeMs`), except in the first chunk after `reset()`: a hit at the start of playback reaches
them in full. The reverb and the delay have no such fade. It would take the attack off a hit they are switched on for.

THICKNESS, while off, still delays the audio by its own latency. SAFETY's wet part fades like the modules, and its
loudness meter keeps running while it is off. IMPACT has no fade: when switched off it stops detecting hits, and its sub
drop ramps out within one tick.

### Latency and dry/wet

Only two stages report latency: the nonlinear part of THICKNESS (linear-phase saturation bands and oversampling) and
SAFETY's output part (oversampling plus look-ahead). Both delays are there whatever is switched on, and `OversampledStage` pads the lower factors to the
latency of the highest one. The total therefore depends on the sample rate alone. `prepareToPlay` reports it.

| Sample rate | 44.1 kHz | 48 kHz | 88.2 kHz | 96 kHz | 176.4 kHz | 192 kHz |
|---|---|---|---|---|---|---|
| Latency, samples | 406 | 432 | 671 | 722 | 1147 | 1248 |
| Latency, ms | 9.21 | 9.00 | 7.61 | 7.52 | 6.50 | 6.50 |
| Highest oversampling | 4× | 4× | 2× | 2× | off | off |

- The dry signal is tapped after the Input trim and delayed by the THICKNESS latency, so at the mix point it lines up
  with the wet signal and partial Mix settings do not comb. While LOUDNESS splits the wet signal into bands, the dry
  signal goes through the same all-pass phase (`LoudnessModule::alignDry()`). Both then pass through the limiter together.
- The `os_mode` parameter sets the factor of SAFETY's output part only. THICKNESS always uses the highest factor for
  the rate, and an offline render uses the highest for both.
- The reverb, delay, TIME textures and rotary Doppler are wet effects. Their delay is not reported. The convolution has none of
  its own: the first block of an impulse runs in direct form. The harmonizer layers of THICKNESS come 37 ms after the
  direct sound.

### Tail

`getTailLengthSeconds()` returns `min (120, 2 × (SPACE tail + TIME tail) + 1)` seconds, updated in `prepareToPlay` and at
every tick. SPACE's tail is the longest of its reverb, convolution and delay. Either module counts 120 s while it runs
with its freeze on.

### Who does what inside the modules

| Module | Building blocks in `Source/DSP/` |
|---|---|
| WEIGHT | `Weight/BassVoices` (up to eight bass partials, each with its own generator; the old whole-band method carries the attack until a voice has settled) |
| THICKNESS | `Common/PitchShifter.h` (doubler, unison), `Common/SpectralShifter` (harmonizer), `Thickness/ThicknessNL` (saturation models, exciter, distortion) |
| LOUDNESS | `Loudness/LevelDetector.h` (one per band and side-chain) |
| SPACE | `Space/EarlyReflections.h`, `Space/LateReverb` (one engine with two voices, hall and plate; shimmer uses `SpectralShifter`), `Space/StereoDelay`, `Space/ConvolutionReverb` |
| TIME | `Time/SpectralEngine` (blur, freeze), `Time/GranularCloud`, `Time/ResonatorBank`; the first two share `Time/AttackDetector.h` |
| SAFETY | `Common/OversampledStage.h` (soft clip), `Safety/TruePeakLimiter` |

Each header starts with a description of the method. FFT tables are large and never change, so all modules and all
instances share one set (`Common/SharedFft.h`). It allocates when a size is first asked for, in `prepare()` only.

## 2. Threads

| Thread | Runs |
|---|---|
| Audio | `processBlock` / `processBlockBypassed` → `Engine::process()`: ticks, DSP, metering, picking up new kernels |
| Message | the editor (30 Hz timer), `PresetManager`, `UndoHistory`, `setUserImpulse()`, the processor's 10 Hz timer |
| Host, not audio | `prepareToPlay` (audio stopped), `getStateInformation`, `setStateInformation` |
| IR loader | a one-thread `juce::ThreadPool` that decodes impulse responses and builds their kernels |

The rule for the audio thread: no locks, no allocation, no freeing, no file access. What crosses between threads:

| Data | Direction | Mechanism |
|---|---|---|
| Parameter values | host, editor → audio | the APVTS raw atomics, read once per tick |
| Effective parameter values | audio → editor | one atomic per parameter (`ParamEngine::uiNormalised`, Float parameters only) |
| Levels, correlation, gain reduction, hit flash | audio → editor | atomics in `Meters` |
| Output samples for the scope and spectrum | audio → editor | two single-producer, single-consumer `StereoFifo`s in `Meters`; a full one drops samples |
| Convolution kernels | loader, host → audio → message | atomic pointers, below |
| Tail length, offline flag, session rate, "user impulse failed" flag | various | atomics in `Engine` and the processor |
| Preset name, user impulse path, editor scale | message ↔ host | the `StateProps` lock |
| "The host has stopped or jumped" | host → audio | an atomic flag in `Engine`, taken by the next block |
| Which impulse was requested last | message, host, loader | `irLock` in the processor |

`StateProps` exists because the message thread changes these three values while a host may be saving the state on
another thread, and an APVTS state copy protects only the parameters. Its lock is a leaf: nothing else is called while
it is held. `loadImpulse()` and `impulseChanged()` read `StateProps` before they take `irLock`, so the two locks never
nest.

### Building an impulse response

`IRLibrary` decodes a factory impulse or the user's file, and `ConvolutionReverb::buildKernel()` turns it into a kernel:
resampled to the session rate, capped at 12 s, normalised in energy and split into partition spectra. Both allocate, so
they run off the audio thread. `ColossusAudioProcessor::loadImpulse()` has three modes:

| Mode | Called from | Builds on | Hands over with |
|---|---|---|---|
| `install` | `prepareToPlay`, audio stopped | the calling thread | `installNow()`, in place at once |
| `now` | `setStateInformation` | the calling thread, before it returns | `submit()` |
| `background` | the 10 Hz timer, when `c_ir` or the user file changed | the loader thread | `submit()` |

Nothing is built while `c_on` is off; the timer queues the build within 100 ms of it being switched on. Each request
takes a number (`irGeneration`), and a finished build is handed over only if no newer request exists. A slow build can
therefore never replace a later choice.

### Handing over and retiring kernels

```
build thread      audio thread, ConvolutionReverb::runBlock()           message thread, 10 Hz

submit() ──► pending ──► warm ──► cur ──► old ──► retired ────────────► collectGarbage() deletes it
                        1 block  50 ms fade │       ▲
                                            ▼       │
                                            parked[4]  while `retired` is taken
```

1. `submit()` swaps the kernel into the atomic `pending` pointer. A kernel still waiting there was never used and is
   deleted on the submitting thread.
2. `runBlock()` runs once per convolution block (512, 1024 or 2048 samples by sample rate). It takes `pending` only
   when no other change is in progress and a slot for a retired kernel is free.
3. The new kernel warms for one block, so that its first tail sum is spread over many calls, then fades in over 50 ms.
   `reset()` skips all this: the convolution starts from silence there, so a warming or waiting kernel is used at once.
4. The replaced kernel goes to the atomic `retired` pointer. If that is still occupied, it waits in one of four
   `parked` slots and moves on at a later block. A kernel built for another sample rate takes the same way out.
5. The processor's timer deletes whatever it finds in `retired`.

Because step 2 waits for a free slot, step 4 always has one, and the audio thread never deletes a kernel. The `delete`
at the end of `retire()` is a fallback that asserts in debug builds.

## 3. Parameter pipeline

### One table

[`Source/Params/ParamDefs.h`](../Source/Params/ParamDefs.h) declares all 224 parameters, one `X(...)` line each
(the eight matrix slots share a helper macro). It generates `enum class P`, the `kParamSpecs[]` array and, through
`createParameterLayout()`, the APVTS. The module pages are built from it too (section 6). Keys are frozen: sessions,
presets and host automation refer to them. Choices are saved by index, so a choice list must not be reordered.

To add a parameter, add its line and read it in the module's `updateControl()`. The host layout, smoothing, presets,
undo and the row on the module's page follow. The reference table in the MANUAL does not: the repository holds no
script for it.

### Each control tick

```
Engine::controlTick()
  1  MacroLayer::apply()     macro offsets
  2  ModMatrix::apply()      modulation offsets
  3  applyBraam()            floors and ceilings, only when Braam switches on or off
  4  ParamEngine::update()   effective value of every parameter
  5  updateControl()         each module reads params.get / on / choice
```

Macros read host values. The mod matrix and Braam run before step 4, so they read the previous tick's effective values.

For a Float parameter, step 4 works on the normalised value, which is the position from 0 to 1 along the parameter's
own curve:

```
host value ─► sanitise ─► normalise ─► + macro offset ─► clamp ─► smooth
                                       ─► + modulation offset ─► clamp ─► plain value for the DSP
```

- **Sanitise**: NaN or Inf becomes the default, anything out of range is clamped. A non-finite offset counts as 0.
- **Clamp**: to 0..1, then to Braam's floor and ceiling. The second clamp uses limits that pass through the same filter
  as the value, so Braam does not jump.
- **Smooth**: a one-pole filter with a 30 ms time constant. Seven parameters that re-pitch delay lines take 250 ms:
  `s_size`, `s_decay`, `s_predelay`, `d_time`, `t_dbl_delay`, `wd_haas` and `wd_decor_len`.
- Modulation is added after the smoother, so LFO shapes arrive intact.
- Switches, choices and integers skip the offsets and the smoother and take effect at the next tick.

The host value itself never moves. Macros and modulation only add offsets to it.

### Macros

`MacroLayer` holds 45 mappings from seven macros (SIZE, Width, Depth, Weight, Density, Air, Motion) to module
parameters. Mix is not one of them; it is the global dry/wet. With `n()` for a normalised value, `m` for the macro's
position from 0 to 1 and `m0` for its neutral point (0.4 for SIZE, 0 for the others):

```
above neutral         offset = (n(target at 100 %) − n(default)) × u^upCurve      u = (m − m0) / (1 − m0)
SIZE below neutral    offset = (n(neutral value) − n(host value)) × d^downCurve   d = (m0 − m) / m0
```

- At 40 SIZE adds nothing: the settings play as set.
- Above 40 it adds the same offset whatever the parameter is set to.
- Below 40 it pulls 12 of its 15 parameters from where the user set them towards a neutral value, which they reach at
  0: no reverb, pre-delay or decorrelation, width 100 %.

Offsets from several macros to one parameter add up.

### Modulation and tempo sync

`ModMatrix` runs LFO 1, LFO 2 and an envelope follower through eight slots to 23 destinations: offset = source ×
amount × Mod Depth. While MOTION is not engaged the offsets are zero. The order of `kDest` in `ModMatrix.cpp` must
match `COLOSSUS_MOD_DSTS` in `ParamDefs.h`. The lengths of the note divisions are in `ParamLayout.cpp`
(`noteDivisionBeats()`, `lfoDivisionBeats()`), in the order of `COLOSSUS_DIVS` and `COLOSSUS_LFO_DIVS`; a test compares
them with the names.

An LFO with sync on follows the host's song position, given in quarter notes (ppq):

- **Transport running**: the phase is the fractional part of `ppq / cycle length`. The engine advances the block's ppq
  to every tick, so the LFO stays on the grid through loops, jumps and offline renders.
- **Transport stopped, or no position from the host**: it runs freely at the rate the tempo gives, and locks on again
  when the transport starts.

S&H and Drift follow the position too. Each cycle of the song has its own random value, computed from the cycle number
(`dsp::indexedRandom()`), so every loop pass and every bounce repeats the same movement. Running freely, they draw from
a seeded generator instead, which starts over with playback.

## 4. State and presets

| | Session, saved by the host | User preset file | Factory preset | Undo step, A/B slot |
|---|---|---|---|---|
| Parameters | all | all but `bypass`, `os_mode` | those listed, the rest default | all but `bypass`, `os_mode` |
| Preset name | yes | yes | yes | yes |
| User impulse path | yes | yes | cleared on load | yes |
| Editor scale | yes | no | no | no |
| Held as | the APVTS tree (`COLOSSUS`) as XML | XML, plain values | C++ table, plain values | memory only, normalised values |

**Session parameters.** `bypass` and `os_mode` belong to the session, not to the sound
(`UndoHistory::isSessionParameter()`). Presets, A/B and undo all go through `UndoHistory::apply()`, which skips them,
so none of these can change them.

**Session state.** `getStateInformation()` copies the APVTS tree, adds the `StateProps` values and the plug-in version
as properties, and writes XML. `setStateInformation()` restores the tree and the `StateProps` values. If that changes
the impulse, it builds and submits the kernel before it returns, so the new impulse does not wait for the timer. It
plays from the first sample if playback has not started yet, otherwise after the normal warm-up and fade. Before the
first `prepareToPlay` it leaves this to `prepareToPlay`.

**Presets.** `PresetManager` lists the factory presets by category, then the user's files.

- Factory presets are the table in [`FactoryPresets.cpp`](../Source/Presets/FactoryPresets.cpp): name, category and
  `{key, plain value}` pairs. See the [list in the MANUAL](../MANUAL.md#factory-presets).
- User presets are `.colossuspreset` files in `~/Library/Audio/Presets/Benerator Audio/Colossus`. A parameter missing
  from a file loads as its default.
- After a preset load the impulse comes through the 10 Hz timer and the loader thread, unlike a session load.

**Undo.** `UndoHistory` keeps up to 200 snapshots instead of single parameter writes, so host automation alone never
adds a step. A step is a mouse drag or click that changed something, a wheel movement, or a discrete action: preset
load, A/B switch, impulse load, typed value, reset, menu choice. A/B is two more snapshots in `PresetManager`; B starts
as a copy of A, so the first switch changes nothing and adds no step. None of this is saved with the session.

## 5. Non-finite values

A single NaN in a reverb or delay feedback path would stay there for good. Four checks guard against it:

1. **Parameters.** `ParamEngine` sanitises host values and offsets (section 3).
2. **Host samples.** `Engine::processChunk()` turns NaN and Inf into 0 before anything else, the bypass path included.
   It then clamps the processed path to ±1000 (+60 dBFS), so that no finite extreme can overflow a filter or detector.
3. **Wet check.** After SAFETY's wet part, a chunk with any non-finite sample is replaced by silence before it reaches
   the mix. It has to happen there: the output part would turn Inf into a full-scale burst, and the soft clipper turns
   NaN into a steady level at the ceiling.
4. **Output check**, after SAFETY's output part.

If check 3 or 4 fails, `recoverFromNonFinite()`:

- mutes the chunk, at most 32 samples;
- calls `resetDsp()`, which resets every module. Parameter smoothers and the dry and bypass delays are left alone; the
  delays only ever hold sanitised input;
- fades the whole output, dry signal included, back in over 10 ms.

`resetDsp()` runs at most once every 0.25 s, so a setting that keeps producing NaN cannot overload the CPU. Bad chunks
inside that window are still muted. A bypassed instance is not affected, because the bypass crossfade comes last.

`AuditTests` covers all four checks. For 3 and 4 it runs one stage of a live engine on NaNs (`EngineTestAccess`, a
friend of `Engine`) and checks that:

- the output mutes once, is back to normal after about 11 ms, and stays finite throughout;
- the first reset leaves no NaN behind, whichever stage held it. A module that gains a filter or a delay line and does
  not clear it in `reset()` should fail here;
- a stage that keeps producing NaN causes no more than one reset per 0.25 s and no allocation, and a bypassed instance
  passes its input unchanged.

`Engine::getNonFiniteEvents()` counts the muted chunks for these tests. Clearing everything takes about 0.04 ms at
48 kHz and 0.14 ms at 192 kHz (Apple M4 Pro, hidden `[.bench]` test).

## 6. UI

```
ColossusAudioProcessorEditor     30 Hz timer, undo gestures, status-line hints
  Root                           fixed 1440 × 900 canvas
    TopBar                       presets, save, A/B, undo, power
    Monument       ┐             SIZE, six macro pillars, Mix, Freeze, the meters drawn as scenery
    ModulePages    │ one shown   ten pages: the nine modules and MOD
    PresetBrowser  ┘             categories and presets
    LevelColumn × 2              IN and OUT, in every view
    Foundation                   the modules in chain order, MOD, the status line
```

- **Scaling.** `Root` is laid out once at 1440 × 900 and scaled by one transform, 70 to 200 %, with a fixed aspect
  ratio. The scale is kept in `StateProps`.
- **Data.** The timer calls `Telemetry::tick()`, the only reader of the two FIFOs, which updates the stereo-field,
  spectrum and level models. Then the visible views tick. The meters repaint only when what they show has changed.
- **Module pages.** The table in `Source/UI/Modules.cpp` gives each module its name, power switch and parameter groups.
  `ModulePage` builds one card per section and one row per parameter from `ParamDefs.h` (the mod matrix has its own
  card), and is created when first opened. A bright tick on a bar marks the effective value when macros or modulation
  move it.
- **Controls.** `ParamControl` holds the shared behaviour: relative drag, Shift for fine steps, wheel, double-click or
  Alt-click to reset. Monument, pillars, bars and number fields are all `ParamControl`s.
- **Undo gestures.** The editor listens to every child: mouse down opens a gesture, mouse up closes it, and a wheel
  gesture closes after 400 ms without movement. A change made outside a press opens its own step.

The visual concept is described in
[DECISIONS](../DECISIONS.md#ui-colossus-01-by-iisben-replaces-the-m14-editor).

## 7. Build, tests and scripts

CMake collects all of `Source/` in one interface library, `ColossusCore`, and compiles it into two products: the
plug-in (VST3 and AU, universal; the standalone app was dropped in December 2026) and `ColossusTests` (Catch2, the Mac's own architecture). The tests
therefore drive the real `ColossusAudioProcessor`, offline. `tools/IRGen` generates the five computed impulse responses
during the build, and they are embedded as binary data.

| In `Tests/` | Covers |
|---|---|
| `TestHelpers.h`, `TestMain.cpp` | signal generators, `render()`, measurements; a `main` that starts JUCE's message manager |
| `CoreTests` | latency, dry null, state round trip, block sizes, sample rates, limiter, bypass, mono input |
| `WeightTests`, `ThicknessTests`, `LoudnessTests`, `WidthTests`, `SpaceTests`, `TimeTests`, `MotionTests`, `ImpactTests` | one file per module; the mod matrix is in `MotionTests` |
| `ConvolutionTests`, `MacroTests` | kernels, swaps and factory impulses; macro targets and SIZE 0 |
| `PresetTests` | the safety battery: every factory preset, and the default at five SIZE settings, on five signals |
| `RealtimeTests` | no allocation on the audio thread from the first block on, for every factory preset and with every module on; mono compatibility |
| `QualityTests` | floors for the sound of each effect, tagged `[quality]`: distortion, flutter, decay times, true peak and so on. The measurements behind them are in [QUALITY](QUALITY.md) |
| `AuditTests` | regressions from the audit: bad input, recovery from a NaN, session parameters, state recall, synced LFOs, click-free switches, modules and filters restarting empty, starts that depend on the settings alone |
| `UITests` | PNGs of every view in `build/ui-snapshots/`, a control for every parameter, simulated mouse input, undo steps |

`RealtimeTests` counts calls to `operator new` on the rendering thread. It does not see locks, frees or plain `malloc`.

Hidden tests run only when named by tag, and mostly print measurements:

| Tag | Measures |
|---|---|
| `[.bench]` | CPU for the default, every factory preset and a stress case; the worst single block while TIME and the convolution are being switched; the time a NaN recovery takes |
| `[.presetlab]` | loudness, mono loss, tone, decay and CPU per factory preset. `COLOSSUS_LAB=Abyss,Tide` filters by name, `COLOSSUS_LAB=#48` starts at index 48, `COLOSSUS_LAB_SRC=Drums` uses one source for all |
| `[.presetinfo]` | the main effective SPACE and WIDTH values, and the tail, of every factory preset |
| `[.uibench]` | time to paint a frame of the monument; `UIBENCH_SCALE` sets the scale |
| `[.info]` | latency at each sample rate (the table in section 1) |

| In `scripts/` | Does |
|---|---|
| `build.sh [targets]` | configures `build/` once, then builds everything or the named targets. Prints errors and warnings; the rest is in `logs/build.log` |
| `test.sh [spec]` | builds and runs the tests, all visible ones or a Catch2 spec such as `"[space]"`. Log: `logs/test.log` |
| `bench.sh` | builds and runs `[.bench]`. Table: `logs/bench.txt` |
| `install.sh [--no-build]` | builds the three formats and copies them into the current user's plug-in and application folders |
| `validate.sh [--no-build]` | runs `install.sh`, then pluginval at strictness 10 on the installed VST3 and AU, then `auval` |

Usage and requirements are in the [README](../README.md#build).


---

The four recorded spaces (Covered Slip, Yarn Store, Submarine, Shelter) are adapted from the
[Sonic Palimpsest Impulse Response Library](https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/),
© 2022 Sonic Palimpsest team, University of Kent, licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
The changes made to them are listed in `Assets/Spaces/LICENSE.txt`. The authors do not endorse this plug-in.
