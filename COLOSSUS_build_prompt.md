# COLOSSUS — build a plugin that makes any sound gigantic

## 0. AUTONOMY RULES — READ FIRST, FOLLOW ALWAYS

I will be away from the computer for a long time. You are running **fully autonomous**.

- **Never stop to ask me a question.** When something is ambiguous, pick the most sensible professional option, write it down in `DECISIONS.md` (one line: decision + why), and keep going.
- **Never stop because something is hard.** If an approach fails 3 times, switch to a simpler approach that still meets the goal, log it in `DECISIONS.md`, continue.
- **Work through every milestone in Section 9 in order until the Definition of Done (Section 11) is met.** Do not end your turn early with "next steps" — do the next steps.
- Keep a running `PROGRESS.md`: checklist of milestones, ticked as completed, with the current status at the top, so I can see where things stand when I return.
- **Commit to git after every milestone** with a clear message. Never force-push, never rewrite history.
- If CMake or Ninja is missing, install with Homebrew. (Xcode and its command line tools are assumed already installed — do not run `xcode-select --install`, it opens a GUI dialog.) Fetch JUCE with CMake `FetchContent` pinned to a specific stable JUCE 8 tag.
- **Token/time efficiency:** redirect build and test output to log files and show only errors/warnings and summaries (e.g. `cmake --build build 2>&1 | tee build.log | grep -E "error|warning" | head -50`). Never read JUCE's own source unless debugging a JUCE-specific failure. Don't re-read files you just wrote. Keep `PROGRESS.md` and `DECISIONS.md` short (one line per item).
- Plugin identity: company name "Benerator Audio" (change later if needed), manufacturer code `Bnra`, plugin code `Clss`, bundle id `com.beneratoraudio.colossus`. These must stay fixed for the whole project.
- Do **not** download sample libraries or impulse responses from the web (licensing). Generate any impulse responses algorithmically (see 4.6).
- Do not delete anything outside this project folder.

---

## 1. WHAT WE ARE BUILDING

**COLOSSUS** — an audio effect plugin whose single purpose is to make any input (synths, pads, vocals, drums, guitars, cinematic hits) sound **huge, vast, wide, deep and heavy**, without turning to mud or collapsing in mono.

Musical context: dark electronic, cinematic, witch house, trailer music. Default presets should lean dark, epic and cinematic.

Core philosophy — the **8 pillars of hugeness**, each a processing module:

1. **WIDTH** (left/right)
2. **SPACE** (depth, room size)
3. **WEIGHT** (low end)
4. **THICKNESS** (density)
5. **LOUDNESS** (dynamics)
6. **TIME** (stretch / freeze / vastness)
7. **MOTION** (movement)
8. **IMPACT** (cinematic design)
…plus a **SAFETY** stage that keeps everything clean, mono-compatible, and level-matched.

---

## 2. TECH STACK (fixed — do not change)

- C++20, **JUCE 8** (via CMake FetchContent, pinned tag), CMake + Ninja or Xcode generator
- Formats: **VST3, AU, Standalone**
- macOS **universal binary** (arm64 + x86_64), minimum macOS 11
- Stereo in / stereo out; also accept mono in → stereo out
- Sample rates 44.1k–192k, any buffer size, including 1-sample and odd sizes
- `juce::dsp` where it helps; hand-written DSP for the reverb, decorrelation, and spectral engines
- Parameters via `AudioProcessorValueTreeState`, all automatable, all smoothed (no zipper noise)
- Unit tests with Catch2 (or JUCE UnitTest) running offline renders

---

## 3. SIGNAL CHAIN (default order)

```
Input trim
 → Transient / tonal splitter (shared analysis used by several modules)
 → WEIGHT
 → THICKNESS
 → LOUDNESS
 → WIDTH
 → SPACE (reverb + delay + shimmer)
 → TIME (spectral freeze / stretch blur / granular cloud)
 → MOTION
 → (+ IMPACT sub-drop generator summed here; IMPACT's detector reads the input and modulates SPACE)
 → SAFETY (bass mono, tone tilt, loudness comp, auto-gain, phase-aligned dry/wet, limiter)
 → Output
```

Each module has its own on/off and mix. **Latency rule:** keep the reported plugin latency small and fixed (target ≤ 10 ms, from oversampling/lookahead only) and compensate the dry path by exactly that amount. Modules whose output is a smeared, wet-only texture (TIME module, reverb, granular) are **not** latency-compensated — their inherent delay is part of the effect and must never be reported to the host. Latency must not change when modules are toggled (report the worst case of the low-latency stages).

**Default state:** on first load only WIDTH, SPACE (FDN), WEIGHT (psychoacoustic bass) and SAFETY are enabled; TIME, convolution, granular, harmonizer and IMPACT default off (CPU).

---

## 4. MODULES — WHAT TO IMPLEMENT

### 4.1 WEIGHT (low end)
- **Psychoacoustic bass (missing fundamental, MaxxBass-style):** low-pass isolate the bass band → nonlinear harmonic generator (selectable: full-wave rectifier, half-wave, polynomial waveshaper, feedback multiplier) → band-pass the generated harmonics → blend back. Controls: Frequency, Harmonics amount, Harmonic decay/character.
- **Sub-harmonic synthesizer (dbx 120-style):** pitch-track the bass band (zero-crossing/flip-flop octave divider style, robust and low-latency), generate an octave below, envelope-follow the input.
- **Sub sine reinforcement:** a clean sine locked to the tracked fundamental, envelope-followed.
- **Loudness-contour compensation (Fletcher–Munson-ish):** optional low/high shelf boost that scales inversely with input level.

### 4.2 THICKNESS (density)
- **Micro-pitch doubler:** L and R pitch-shifted ±(0–25) cents with short independent delays (5–30 ms) — the classic H910 widening trick. Use a smooth delay-line pitch shifter with crossfaded grains.
- **Ensemble (Dimension-D-style):** BBD-style chorus — multiple modulated delay lines with anti-phase LFOs between channels, gentle BBD-style low-pass and companding saturation, 4 mode presets + continuous "Depth". It must widen without obvious seasick wobble.
- **Unison spreader:** 2–8 modulated delay voices with detune spread and pan spread.
- **Octave / harmonizer layer:** add −2, −1, +1 octave and +7 semitone layers (individual levels). Formant-preserving option if feasible; otherwise log the decision.
- **Multiband saturation:** 3 bands, each with tape / tube / hard-ish curves, oversampled 4×.
- **Exciter (Aphex-style):** high-pass the side-chain → generate harmonics → blend back as "Air".
- **Parallel distortion:** blended distorted copy with its own tone filter.

### 4.3 LOUDNESS (dynamics)
- **OTT-style multiband upward + downward compression:** 3 bands (crossovers adjustable, Linkwitz-Riley), each band has simultaneous downward compression above threshold and upward compression below. Controls: Depth, Time, Upward %, Downward %, per-band output.
- **Parallel ("New York") compression:** heavy compressor blended under dry.
- **Transient shaper:** Attack and Sustain, using the shared transient/tonal splitter.
- **"Smile" tilt EQ:** single knob that lifts lows and highs / scoops mids.

### 4.4 WIDTH (stereo)
- **Mid/Side width:** 0–200%, mid and side gain.
- **Frequency-dependent width:** separate Low Width and High Width with an adjustable crossover.
- **Haas widener:** 0–40 ms delay on one side, with optional micro-detune ("Detuned Haas").
- **Decorrelator — two engines, selectable:**
  - **Velvet-noise decorrelation (VND):** convolve each channel with a different sparse velvet-noise sequence (~20–40 ms, ~30 impulses, log-distributed impulses toward the start, segmented decay envelope). Regenerate with a seed parameter.
  - **Allpass cascade decorrelation:** randomized-phase allpass cascade, different per channel (Schroeder pseudo-stereo idea).
- **Transient protection:** detect transients and reduce decorrelation during attacks so drums don't smear (as in the 2024 DAFx open stereo-widener design).
- **Mono-to-stereo mode** for mono sources.

### 4.5 SPACE (reverb, delay, shimmer)
- **Main reverb: Feedback Delay Network (FDN)**, 8 or 16 delay lines with mutually prime lengths, Householder or Hadamard feedback matrix (selectable), **frequency-dependent decay** (Jot-style per-line attenuation filters: separate Low/Mid/High decay multipliers), tonal correction filter, input diffusion (allpass chain), **modulated delay lengths** (slow random wobble, Lexicon-style) to kill metallic ringing.
- **Alternate algorithm: Dattorro plate** (pre-delay → bandwidth LPF → 4 input diffusers → figure-8 tank with modulated allpasses).
- **Early reflections:** tapped delay line with size-scaled tap patterns (image-source-inspired), separate level.
- **Pre-delay** 0–500 ms (tempo-syncable).
- **Size** 0.1 – "infinite" (decay up to 60 s+), **Damping/Air absorption** (HF roll-off that grows with size/distance).
- **Distance control:** one knob that moves the source back by coordinating direct-to-reverb ratio, HF roll-off, early-reflection level and pre-delay together.
- **Shimmer:** pitch shifters **inside the reverb feedback loop**. Modes: Single (+12 default), Dual (up + down in parallel), Reverse-grain (smoother). Shimmer amount = how much shifted signal feeds back.
- **Freeze:** recirculate the reverb with input muted and decay = infinite (click-free engage/disengage).
- **Ducking:** sidechain the reverb (and delay) from the dry input — reverb blooms in gaps. Amount, Release.
- **Gate:** optional 80s-style gated tail.
- **Swell / reverse-style bloom:** an envelope on the wet signal that lets the tail swell in.
- **Delay:** stereo / ping-pong / multitap, tempo-synced, feeding into reverb optionally, with filtering and modulation in the feedback loop.

### 4.6 Convolution (optional engine inside SPACE)
- Partitioned FFT convolution (`juce::dsp::Convolution` is fine, it runs on a background loader thread). **Generate impulse responses algorithmically in a build-time tool** (a small CMake target that writes WAVs, embedded via `juce_add_binary_data`) — not at plugin startup — e.g. "Cathedral", "Silo", "Tunnel", "Canyon", "Void" — by shaping stereo decorrelated noise with frequency-dependent exponential decays and early-reflection patterns. Also allow users to load their own IR file.

### 4.7 TIME (vastness)
- **Spectral freeze:** STFT, capture a frame (or average a short region), resynthesize continuously with per-frame random phase; click-free crossfade on/off.
- **PaulStretch-style blur:** large-window STFT with **phase randomization** to turn input into an endless smeared cloud ("Blur" amount + "Window size"). Also offer a **multi-resolution (NessStretch-style)** option: different window sizes per frequency band (big windows for lows, small for highs).
- **Granular cloud:** grains from a rolling buffer, random position/pitch/pan, density, size, spray, reverse probability.
- **Resonator bank:** tuned comb/resonator bank (root note + chord or scale) for huge metallic/stone body resonance.

### 4.8 MOTION
- Slow auto-pan / rotation (Leslie-style with optional Doppler pitch), width "breathing" LFO, and 2 free LFOs + 1 envelope follower routable to: reverb size, width, filter, shimmer amount, grain density, etc. Keep the modulation matrix simple (source → destination → amount, up to 8 slots).

### 4.9 IMPACT (cinematic)
IMPACT is a **control + generator** module, not a serial stage: its transient detector runs at the input, it modulates SPACE parameters, and its generated sub drop is summed just before SAFETY.
- **Impact enhancer:** on detected transients, trigger (a) a **sub drop** (pitched sine sweeping downward, length + start/end pitch) and (b) a **tail boost** (momentary increase of the reverb send/size in SPACE).
- **Braam mode:** a preset-style switch that sets octave-down layer + parallel distortion + long dark tail in one move.
- **Post-hit contrast:** briefly duck the wet signal for a few ms *at* each detected hit (no lookahead — true pre-hit ducking would need extra latency, so don't do it).

### 4.10 SAFETY (always last)
- **Bass mono** below an adjustable crossover (default 120 Hz).
- **Phase-aligned global Dry/Wet** (latency-compensated dry path).
- **Auto-gain / level match** toggle (so "bigger" is judged fairly, not just louder) using a short-term loudness estimate.
- **Output soft clipper + true-peak-ish limiter** (oversampled), ceiling control.
- **Oversampling** on all nonlinear stages (2×/4×, selectable; 4× offline). At 88.2 kHz and above, cap at 2×; at 176.4 kHz and above, no oversampling.
- **DC blocker**, denormal protection everywhere.
- **Correlation meter** feeding the UI; optional **"Mono Safe" switch** that automatically limits side energy when correlation goes negative.

---

## 5. THE MACRO LAYER (most important for usability)

The front panel is driven by **macro knobs**, each mapping to many underlying parameters with hand-tuned curves:

| Macro | What it drives |
|---|---|
| **SIZE** (the giant center knob) | Everything together: reverb size/decay, pre-delay, ER spacing, width, density, weight, slight shimmer — 0 = untouched, 100 = colossal |
| **WIDTH** | M/S width, decorrelation amount, Haas, micro-pitch |
| **DEPTH** | Distance, DRR, air absorption, pre-delay |
| **WEIGHT** | Psychoacoustic bass, sub synth, low shelf |
| **DENSITY** | OTT depth, ensemble, unison, saturation |
| **AIR** | Exciter, high shelf, shimmer level |
| **MOTION** | LFO depths, rotation, modulation |
| **MIX** | Global dry/wet |

**How macros interact with Advanced parameters:** each Advanced parameter is the base value; macros add an offset on top (via a mapping curve), clamped to the parameter's range. Moving an Advanced control never moves a macro, and vice versa.

The SIZE knob alone must already sound impressive and safe on any source at every position. Tune the curves with **objective targets, not open-ended listening** (you can't hear): at SIZE 100 on the test pad, RT60 ≈ 8–12 s, correlation 0.1–0.5, mono fold-down loss ≤ 3 dB, output within ±1.5 dB of input loudness when auto-gain is on, no clipping before the limiter. **Cap tuning at 3 render-measure-adjust passes**, then move on.

An **Advanced** view exposes every module's parameters (tabbed per pillar).

---

## 6. UI

- Dark, cinematic, premium look: near-black background, subtle grain, one accent color (deep red or cold violet), crisp typography. Fully vector, **resizable** (aspect-locked), retina-sharp.
- Front page: the giant SIZE knob center stage, 7 smaller macro knobs around/below it, a live **stereo vectorscope / goniometer**, **correlation meter**, input/output meters, small **spectrum** view.
- Advanced page: tabs for WIDTH · SPACE · WEIGHT · THICKNESS · LOUDNESS · TIME · MOTION · IMPACT · SAFETY · MOD.
- Preset browser with categories, A/B compare, undo/redo.
- All UI ↔ audio communication lock-free; meters via atomics/FIFO.

---

## 7. PRESETS

Create **at least 40 factory presets**, organised by category: Pads, Vocals, Drums, Bass, Guitars, Cinematic Hits, Ambient/Drones, Witch House, Trailer, Utility (subtle widen, mono-safe widen, etc.). Names should be evocative and dark (e.g. "Cathedral of Ash", "Leviathan Sub", "Void Choir"). Every preset must pass the safety checks in Section 8.

---

## 8. QUALITY + TESTING (do this — don't skip)

Realtime safety:
- No allocations, locks, file I/O or logging on the audio thread. Pre-allocate everything in `prepareToPlay` for the max sample rate/block size.
- All parameter changes smoothed; module on/off and freeze crossfaded (no clicks).
- Handle sample-rate changes, block-size changes, bypass, and state save/restore correctly.

Automated tests (offline renders, run in CI-style script `./scripts/test.sh`):
- Silence in → output below −90 dBFS within 2× the set decay time (cap the test at 30 s; skip for Freeze and sizes > 20 s); no NaN/Inf ever.
- Impulse, sine sweep, noise, and a synthesised drum loop + pad (each ≤ 4 s plus tail) through **every preset**, plus the default preset at SIZE 0/25/50/75/100: check peak ≤ ceiling, no NaN/Inf, no DC, no runaway feedback (energy must stay bounded with Freeze off). Test output must be a one-line-per-failure summary, not full logs.
- **Mono compatibility:** mono fold-down level loss stays within a sane limit (target ≤ 3 dB on the default preset at SIZE 100) and bass below the mono crossover has correlation ≈ 1.
- Latency reported equals measured latency (impulse test, dry/wet null test at 0% processing).
- State round-trip: save → load → identical output.

Validation:
- Run **pluginval** (download the macOS release from GitHub into `tools/`) at strictness level 10 on VST3 and AU — must pass.
- Run `auval -v aufx Clss Bnra` on the AU after installing it to `~/Library/Audio/Plug-Ins/Components` (run `killall -9 AudioComponentRegistrar` first so macOS rescans) — must pass.
- Builds are ad-hoc signed only (no notarization, no Apple developer account needed).

Performance:
- Measure CPU in a benchmark harness at 48 kHz / 128 samples. Target: default preset < 15% of one Apple Silicon core; worst case preset documented. Use SIMD / `juce::FloatVectorOperations` where it matters.

---

## 9. MILESTONES (do them in order, commit after each)

1. Project skeleton: CMake, JUCE fetched, VST3/AU/Standalone build, empty passthrough, test script, git init, `PROGRESS.md`, `DECISIONS.md`.
2. Parameter system + smoothing + state save/load + latency-compensated dry/wet + SAFETY stage.
3. WIDTH module (incl. VND + allpass decorrelators, transient protection).
4. SPACE module: FDN reverb, early reflections, pre-delay, damping, distance, ducking.
5. Shimmer, Freeze, Dattorro plate, gate, swell, delay.
6. WEIGHT module.
7. THICKNESS module.
8. LOUDNESS module.
9. TIME module (spectral freeze, PaulStretch-style blur, granular, resonator).
10. MOTION + modulation matrix.
11. IMPACT module.
12. Convolution engine + generated IRs.
13. Macro layer + curve tuning (render, measure, adjust — iterate).
14. UI: front page, advanced tabs, meters, preset browser.
15. Factory presets.
16. Full test pass, pluginval, auval, CPU optimisation.
17. Docs: `README.md` (build/install), `MANUAL.md` (every control explained in plain language), install script that copies builds into `~/Library/Audio/Plug-Ins/VST3` and `.../Components`.

---

## 10. CODE QUALITY

- One class per DSP module in `Source/DSP/<Pillar>/`, each independently testable with `prepare / process / reset`.
- Comments that cite the algorithm (e.g. "Jot FDN with Householder matrix", "velvet-noise decorrelator after Alary/Välimäki").
- No dead code, no compiler warnings at `-Wall -Wextra`.

---

## 11. DEFINITION OF DONE

All of these true:
- [ ] VST3, AU, Standalone build as universal binaries and are installed to the user plug-in folders.
- [ ] pluginval (level 10) and auval pass.
- [ ] All automated tests in Section 8 pass.
- [ ] All 8 pillars + SAFETY implemented as specified (or deviations logged in `DECISIONS.md` with reasons).
- [ ] Macro layer tuned; SIZE alone sounds huge and safe on pads, vocals, drums, bass.
- [ ] 40+ presets.
- [ ] UI complete and resizable.
- [ ] `README.md`, `MANUAL.md`, `PROGRESS.md`, `DECISIONS.md` up to date.

When done, write a final summary at the top of `PROGRESS.md`: what was built, test results, CPU numbers, known limitations, and the 3 best presets to try first.
