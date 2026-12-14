# Decisions log (one line each: the decision, then why)

- JUCE pinned to tag 8.0.15, the latest JUCE 8 release at build time: it supports the newest SDK and Xcode 27.
- Catch2 v3.16.1 via FetchContent for the tests; its compact reporter gives one line per failure.
- Build with Apple clang (/usr/bin/clang++) not Homebrew clang on PATH: Apple's toolchain is needed for universal AU/VST3 bundles.
- Shared sources in an INTERFACE library compiled into both plug-in and test tool (Pamplejuce pattern), so the tests drive the real processor.
- Test tool is native-arch only; plug-ins are universal (arm64+x86_64); that halves the test build time.
- Bundles are ad-hoc signed by a POST_BUILD `codesign -s -` step; a Developer ID signature comes with the release build.
- Git commits use repo-local identity "Benerator Audio", as no global git identity is configured.
- All ~220 parameters declared once in an X-macro (Source/Params/ParamDefs.h), so the enum, the parameter table and the APVTS layout can never drift apart.
- Control rate = 32-sample ticks independent of host block size; floats smoothed in the normalised domain + per-sample ramps: no zipper noise, and the output is identical for any block size.
- Macro/mod offsets are added in the normalised domain and clamped (ParamEngine), so the base parameters are never moved.
- Bass mono = LR4 high-pass on the side channel only (mid untouched); this keeps the global dry/wet phase-coherent (a full LR split would put an all-pass on the wet).
- Mono Safe limits side gain so side energy never exceeds mid energy (correlation >= 0): 80 ms detector, 20 ms down / 300 ms up.
- "Loudness comp" interpreted as equal-loudness compensation: when auto-gain turns the wet down it adds proportional low/high shelf lift; it is a control of its own, apart from auto-gain.
- Auto-gain matches wet K-weighted loudness (1 s integrator) to the input, -18..+12 dB, adapts only while input is present so tails keep their gain.
- Output stage: knee soft-clipper (linear to ceiling-5 dB, asymptote ceiling+1 dB) then 1.5 ms look-ahead limiter (min-hold + release + box-average) inside the oversampled section, then a hard ceiling clamp; this guarantees peak <= ceiling.
- Oversampled sections pad lower factors to the highest allowed factor's latency and switch factor via a warm-up + 10 ms crossfade, so the latency never changes at run time.
- Output gain applies after the dry/wet mix (both paths) and before the limiter; dry path is taken after input trim.
- Host bypass is a real parameter with latency-compensated crossfade; processBlockBypassed also delays by the latency.
- WIDTH injects all added width (Haas, decorrelation) into the SIDE channel only, so the mono fold-down (L+R) is mathematically unchanged (verified by a mid-null test).
- Decorrelated signal = difference of two filters (two velvet sequences sharing a cancelling first tap, or two random all-pass cascades): no panned direct copy, and the all-pass version leaves the bass untouched.
- Haas offered in two modes: Mono-safe (delayed mid into side, default) and Classic (delay right channel, not mono-safe).
- Frequency-dependent width uses a complementary 2nd-order split of the side (exact sum when low = high width).
- Shared transient splitter = fast/slow envelope ratio (SPL-style); analysis frames stored in a ring and read latency-aligned by later stages.
- FDN base lengths are 16 primes (1249..4703 samples @48k, 26-98 ms) scaled continuously by size; exact co-primality is lost under fractional scaling and modulation anyway, which already break up the modes.
- Jot attenuation uses two cascaded first-order low shelves and two high shelves per line: steeper than one stage, yet |H| never exceeds the largest band gain (2nd-order splits can exceed 1 and blow up); plus a guard when both low and high multipliers exceed the mid.
- FDN input/output vectors use disjoint line subsets (not Hadamard rows): a Hadamard row would collapse onto a single line after one pass.
- Late-field level normalised by sqrt(N(1-g^2)/2) (equal wet power for stationary input at any decay) times a gentle (RT60/2)^0.12 bloom.
- Distance knob: dry -55 %, wet late +60 %, ER +50 %, pre-delay -70 %, direct-path HF roll-off to ~4.4 kHz, air absorption on the wet.
- SPACE mix law: dry stays at unity up to 50 % (min(1, 2(1-m))), wet reaches unity at 50 % (min(1, 2m)): a reverb-style mix.
- Changing FDN line count or matrix fades the wet out (10 ms), rebuilds, fades in; the rebuilt engine lets its input in over 10 ms (lines filled with a sound that started at once returned that step one line length later).
- Plate tank sizes scale with Size (0.35–1.5x), decay per stage from RT60 (applied 4x per figure-8 trip); damping pole solved so the band at hiX decays with RT60 x hiMult.
- FDN <-> plate change crossfades both engines (equal power, 120 ms); the incoming engine starts from silence with its input fading in over 10 ms. Equal-power blends (this one, convolution against the late field) use sine and cosine, not square roots: sqrt has a vertical tangent at 0, and the end of such a fade clicked.
- Dual shimmer in the FDN shifts a second orthogonal subspace down instead of averaging up+down (averaging lost 3 dB per pass; summing would be expansive at LF).
- Reverb level normalisation uses the un-frozen loop gain (freeze must not change the level).
- Freeze ramps over 100 ms at control rate; early reflections are muted while frozen.
- s_on = reverb on, d_on = delay on; SPACE is active if either is, sharing the SPACE mix (delay echoes are part of the wet bus).
- Ping-pong takes the mono sum into the left line (classic); multitap = 4 taps at 1/4..4/4 of the time, alternately panned.
- Delay loop filters sit on the line input (first repeat filtered too); soft saturator 2*tanh(x/2) is non-expansive.
- Gate keyed by the dry input (0.5/50 ms follower), hold, 1 ms open / 30 ms close; affects the reverb only.
- Swell = onset-retriggered rise (floor 1-2s, 0.25–4 s smoothstep) on the reverb wet; onsets = attack ratio >6 dB or entry after a gap.
- Ducking applies to reverb and delay echoes together.
- WEIGHT is not oversampled: harmonics generated from a <=250 Hz band are >80 dB down before Nyquist; band-pass after the generator removes the rest.
- Polynomial and feedback-multiplier generators run on the envelope-normalised bass (level-independent harmonic balance, Chebyshev Tk -> exact k-th harmonic).
- Sub octave = tracked bass x flip-flop square toggled at hysteresis-confirmed zero crossings (dbx 120 principle), low-passed at 0.7x range.
- Sub sine = PLL oscillator (period from zero crossings, phase corrected 50 %/cycle, LR4 group delay compensated) x bass envelope; -1 Oct via phase/2 with a wrap bit.
- Loudness contour: +9 dB @100 Hz / +4.5 dB @10 kHz shelves at full amount, scaled by input level (full below -48 dBFS, none above -12 dBFS).
- All WEIGHT generators work on the mid and add equally to L/R (low end stays mono).
- JUCE Oversampling's integer-latency option adds a dispersive Thiran delay (4x impulse smeared); we round latency up with an exact integer delay at the oversampled rate instead (2 half-band stages leave exactly 0.5 base sample).
- THICKNESS nonlinear stage (saturation, exciter, distortion) is always oversampled at the max factor for the rate; its latency is always in the path (matched pass-through delay when the module is off).
- Pitch shifter: two sin^2 heads with SOLA-style correlation-aligned restarts (search <= 20 ms), so steady tones no longer cancel at splices.
- Harmonizer (-2/-1/+1 oct, +7) has no formant preservation (time budget; layers are filtered: low layers LP + 30 Hz HP, high layers HP 150 Hz).
- Ensemble: one BBD-like line, two anti-phase taps (L = A-0.4B, R = B-0.4A) so pitch wobble cancels in mono; 4 modes (rate/depth/centre) + depth 0.4-1.6x.
- Unison voices are static-detune shifters (spread pre-delays 3-18 ms), panned alternately L/R so detune is symmetric across the field.
- Band saturation adds w*(s*f(g x) - x); output scale s keeps a -10 dBFS-peak band at its level; w = min(1, 4*amount) so zero drive is transparent.
- Parallel distortion copy is level-matched to its input by envelope followers before blending.
- OTT bands: LR4 tree with the low band all-passed at x2 (bands sum to AP(x1)AP(x2)); dry gets the same all-passes, so l_mix never combs. On/off fades to the untouched input.
- OTT gain computer: stereo-linked RMS per band; downward up to 10:1 above -28 dB, upward up to 4:1 below -40 dB, max +18 dB, upward faded out below -75 dB (no noise-floor pumping). Time knob scales attack/release 0.1x-10x.
- NY compression: threshold -12..-42 dB, ratio 4..20 (Squash), static make-up 0.4*|T|*(1-1/R), blended at up to 70 %.
- Transient shaper gain = 12 dB * (attack * transient + sustain * sustain) from the shared splitter, 1 ms smoothing.
- Smile: +6 dB low shelf @100 Hz, -3 dB bell @1.2 kHz, +6 dB high shelf @7 kHz at 100 %.
- TIME sits after SPACE as a wet texture bus; equal-power mix (dry cos, texture sin); textures not latency-compensated, module adds 0 latency.
- Spectral engine: Hann/Hann STFT, 75 % overlap, random phase per bin/frame, L/R phase spread 0.75 (corr ~0.3); magnitude = mean of L/R power (keeps side content).
- Spectral frame work split into 6 steps over successive 32-sample calls (no big FFT burst in one tick); min window 1024, max 65536 (Colossal at 176.4/192 kHz is capped at 2^16).
- Window sizes Small..Colossal = 2^11..2^15 at 48 kHz (scaled with rate). MultiRes: 3 bands split at 250 Hz / 2.5 kHz, windows x2 / x1 / x1/4, bands not delay-aligned (cloud blooms low-last).
- Smear = per-bin peak hold with 60 dB release 0.1..30 s; the power average lengthens with the hold (coef 2/sqrt(frames), 0.15..0.5) so steady inputs keep their level (+0.6 dB at max).
- Spectral freeze captures the held spectrum and cross-fades (~250 ms) to it; while frozen the spectral level goes to 100 % even if Blur is lower.
- Window/mode changes: spectral texture fades out 40 ms, reconfigures on a control-tick boundary, rebuilds from silence with its input fading back in over 40 ms (a sound that started at once put a step into the first frame, heard one window later).
- Granular: 5 s stereo ring, 48 voices, Hann grains, jittered onsets, each grain reads L or R at random, pitch range clamped -36..+24 st, dense clouds normalised by sqrt(0.375*overlap).
- Resonator: per-note feedback combs (L/R -/+1.5 cents), loop low-pass relative to pitch (brightness), phase-delay tuning compensation, soft clip in loop; Dark Cluster = 0,1,6,7; Phrygian = full mode (7 notes).
- Modulation offsets are added after parameter smoothing (base + macro are smoothed; LFO/env shapes pass intact); floors/ceilings bound both.
- Mod matrix is part of MOTION (inactive when mo_on is off); offset = source x amount x Mod Depth in the normalised domain (100 %/100 % = full range).
- LFOs run at control rate (32 samples) with a 4 ms slew (square/S&H never click); free-running phase; sync uses host BPM only (no PPQ phase lock).
- Envelope source: 5 ms peak detector -> dB -> 0..1 between Sensitivity floor (-24..-60 dB) and -6 dBFS -> attack/release smoothing on that value.
- MOTION order: filter (SVF, tap cross-fade per type, per-sample cutoff interpolation) -> breathing (side gain only, mono sum untouched) -> Doppler -> pan -> rotary rear colour.
- Rotary = auto-pan path + rear darkening/-3 dB + optional Doppler d = dd(1 - cos), dd = min(5 ms, 0.017/w) -> ~30 cents swing; Doppler delay is unreported wet delay.
- IMPACT detector reads the shared analysis through the latency-aligned view: sub drop / boost / duck line up with the hit in the wet path, never before it.
- Hit = fast-envelope rise over 10 ms > 15..6 dB (Sensitivity) AND absolute jump > -20..-45 dBFS; re-arm under 3 dB rise; >= 60 ms apart (fades/swells do not fire).
- Sub drop: sine, log-pitch curve Start->End ((1-t)^2 exponent, fastest at first), 3 ms attack, (1-t)^1.5 decay, -6 dBFS peak at 100 % scaled by hit strength, 15 Hz HP; phase-continuous retriggers.
- Tail boost pushes SPACE input gain (x2) and decay (x1.6) at a hit, relaxing with a 0.4 s time constant (per control tick).
- Contrast ducks only SPACE's reverb/delay wet (not the direct hit), up to -20 dB, hold = release = half the Contrast Time.
- Braam = floors/ceilings via ParamEngine (-1 Oct >= 70 %, distortion >= 45 %, drive >= 60 %, tone <= 1.4 kHz, decay >= 9 s, size >= 75, space mix >= 35 %, high decay <= 0.35x) and forces THICKNESS + reverb on while engaged.
- Own UPOLS convolution instead of juce::dsp::Convolution: deterministic synchronous load at prepare (offline renders/tests), block-size-invariant output, tail sums spread across calls.
- Convolution block B = 512/1024/2048 by rate (~10.7 ms); B is taken out of SPACE's pre-delay (extra delay only when pre-delay < B); wet-only, never reported.
- c_level blends convolution against the algorithmic late field (equal power): 0 = algorithmic only, 100 = convolution only; ER stay on their own control.
- IRs: 48 kHz 16-bit stereo (TPDF dither), 5-10 s, ~6.5 MB embedded (~31 MB universal VST3); resampled with 4-point Lagrange at kernel build; capped at 12 s; energy-normalised.
- IR loading: synchronous at prepareToPlay, otherwise a 10 Hz message-thread timer queues a build on a 1-thread pool; IRs load only while c_on is set; user IR path lives in the state tree ("userIR").
- Kernel pick-up computes the new kernel's full tail once (one-off CPU spike per IR change); old kernels are deleted on the message thread.
- Macros: normalised-domain offsets on Advanced bases (bases never move); offsets from several macros sum per target; ParamEngine clamps + smooths.
- SIZE is bipolar around its default 40: below, SIZE-driven params glide from their base to neutral (send 0, width 100 %, decor/psycho-bass/distance 0) so SIZE 0 = untouched (-44 dB residual); above, fixed curves to "colossal".
- A macro above its neutral point engages the modules it drives (THICKNESS/LOUDNESS/MOTION are off by default, so DENSITY/AIR/MOTION would otherwise be dead).
- Macro tuning measured at steady state (10 s sources, 4 s settle): auto-gain needs ~3 s after a 10 s reverb builds up. Targets met on pass 2 of 3.
- Module tests pin m_size = 40 (macro neutral).
- Undo/redo = own gesture-level snapshot history (mouse down/up, wheel idle 400 ms, preset load, A/B), not APVTS UndoManager, so host automation never floods it.
- User presets: XML (.colossuspreset, plain values) in ~/Library/Audio/Presets/Benerator Audio/Colossus; missing params load as defaults.
- Factory presets are C++ tables of plain values (unlisted = default), so they survive parameter additions and are testable; categories as planned, 48 presets at 1.0, 98 after the audit (see below).
- Engine::reset applies macro offsets + Braam limits before snapping smoothers: presets/renders start at their effective values (no start-up glide).
- Preset safety battery: tail deadline = 2 x decay from the reported tail ((tail - 1) / 2), floored at 0.5 s, capped 30 s, skipped for Freeze / decay > 20 s; runs 6-8 presets in parallel threads, one line per failure.
- Realtime test counts allocations by replacing global operator new for the test binary (armed per thread around processBlock); plain malloc is not hooked (macOS malloc_logger is read-only), JUCE containers allocate through new.
- Validation runs on the installed bundles (an AU is only visible to macOS once installed): validate.sh = install.sh, then pluginval 1.0.4 level 10 on VST3 + AU, then auval.
- pluginval's AU "Current program is -1" warning is left as is: a single program is JUCE's default; exposing 98 host programs risks hosts calling setCurrentProgram over restored sessions. Presets live in our own browser.
- (Standalone dropped in December 2026: only VST3 and AU are built.) Standalone used to install to ~/Applications (no admin rights); install only ever replaces Colossus' own bundles (rsync --delete scoped to the bundle).
- CPU harness: 8 s of drums+pad per preset after a warm-up (1 s at first, 12.5 s since the follow-up fixes), single thread, % = processing time / audio time; numbers in README/MANUAL are from an M4 Pro.
- MANUAL's parameter reference is generated from ParamDefs.h (one table per module), so it matches the host-visible IDs, ranges and defaults.

## UI: "Colossus 01 by iisben" (replaces the M14 editor)

- Concept "the site": the window is one architectural elevation. A black twin-slab monument stands on a ground line; a 20 px human figure beside it is the dry sound. The plug-in's promise (any sound, huge) is the picture: SIZE = the monument's height (0 = no taller than the figure, 100 = it leaves the frame).
- No knobs anywhere. Length is magnitude: SIZE and the six macros are slabs dragged up from the ground (monument, pillars), every module parameter is a bar, trims are draggable numbers. One gesture grammar: relative drag, Shift = fine, double-click / Alt-click = reset, double-click a value = type it.
- Each macro has its own visible effect on the monument, so the picture can be read back: WIDTH parts the slabs (the fissure), DEPTH pales the stone and raises haze, WEIGHT broadens the base, DENSITY packs the strata, AIR lights the top (beam, motes), MOTION drifts the mist, MIX fades the stone to a dashed outline, FREEZE turns the scene ice-blue, an IMPACT hit sends a ring along the ground.
- Every decorative element is a meter: the sun's rays = stereo field (polar, 61 rays; up = mono, fan = wide), mountain range = output spectrum (+4.5 dB/oct tilt, peak-hold ridge), fissure brightness = signal energy, edge columns = IN / OUT levels with limiter GR and auto-gain. Red appears only for clip, limiter reduction and negative correlation (the wide rays turn red from correlation < 0, not merely for being wide: a decorrelated reverb is wide but not out of phase).
- Palette: near-black basalt, bone text, one amber accent ("the light"), ice-blue reserved for FREEZE, red reserved for alarms. System faces only (DIN Condensed for display, DIN Alternate for labels, Avenir Next for running text); no bundled or downloaded fonts.
- Canvas 1440 x 900 scaled as a whole by an affine transform (aspect-locked 1.6, 70-200 %); opens at 100 % or as large as the primary display allows; the scale is stored in the state tree ("uiScale").
- Navigation = the signal chain: nine foundation stones in processing order (verified against Engine.cpp) + MOD. Power mark on the stone switches the module, the stone body opens its page; a "MACRO" tag shows a module that is off but kept processing by a macro (mirrors MacroLayer / Engine).
- Module pages are generated from the X-macro table (sections = cards; packed tallest-first into four columns so the largest module, SPACE with 47 parameters, fits without scrolling). The IN / OUT columns and a miniature stereo field + spectrum stay visible on every page.
- Effective values (macros + modulation) are a bright tick on each bar, read from per-param atomics in ParamEngine. A marker that would strike through a row's name or value is cut to two ticks above and below the text.
- Hints live in a status line (what is under the pointer; the value while dragging) instead of floating tooltips.
- Preset browser is a sheet over the site (categories with counts + a grid); loading keeps it open for auditioning.
- Undo steps: drags and clicks are bracketed by the editor's mouse listener (mouse down .. up); changes that happen outside a press (double-click reset, typed value, menu choice, wheel) open their own step in the control. Toggles act on mouse-up so the "before" snapshot is taken first.
- Paint cost: the sky, the level columns' backdrop, the monument's stone (everything that depends only on the macros) and the stretched mist bands are cached images at device resolution (capped at 2x); a frame draws only what the signal moves (fissure, rays, range, mist, motes). Nothing repaints while the meters are unchanged (silence costs no CPU). Measured with CoreGraphics on an M4 Pro: about 1.7 ms per animated frame at 1x, 6-7 ms at 2x (was 12 / 31 ms before caching); a whole-window repaint about 6 ms.
- Image draws with a global opacity and ARGB cross-fades were measured to be several times slower in CoreGraphics than opaque blits or mask fills, so the signal-driven light is drawn as small gradient fills and the mist as single-channel masks.
- The plug-in identity is unchanged (company "Benerator Audio", codes Bnra / Clss, bundle id, preset folder): only the interface carries the "COLOSSUS 01 / iisben" branding, so existing sessions and presets keep loading.

## Audit (after 1.0)

- Non-finite host input becomes silence before it touches any state, and input is clamped to ±1000; one NaN used to live forever in the reverb / delay feedback and the soft clipper turned it into full-scale DC.
- A NaN / Inf that still escapes a module mutes that chunk, clears all signal state (allocation-free Engine::resetDsp) and fades back in over 10 ms; resets are rate-limited (0.25 s) so a pathological setting cannot become a CPU storm.
- ParamEngine sanitises every raw value (non-finite → default, then clamp to range) and ignores non-finite macro / mod offsets: hosts and automation can send anything.
- Bypass and oversampling are session parameters: presets, A/B and undo neither store nor recall them (a preset load used to un-bypass the plug-in or change latency mid-session).
- Preset name, user IR path and editor scale live in StateProps (one lock, written into the tree at save time), not as APVTS state properties touched from several threads.
- setStateInformation builds the session's impulse before it returns: a reopened session used to play through the previous IR until a background load finished. A user IR that cannot be loaded shows "(not found)" instead of failing silently.
- Synced LFOs follow the host's ppq position while the transport runs (free-running when stopped), so loops, jumps and offline bounces stay on the grid.
- Every switch that used to step crossfades instead: saturation curve (20 ms per band), shimmer forward / reverse (20 ms smoothstep), dual shimmer (50 ms), psycho-bass device, rotary on / off (30 ms), Velvet sequence regeneration (waits for the previous fade so a gliding length steps through complete fades). A switch that arrives mid-fade waits for the fade to finish.
- Modules and voices that re-engage start from clean state (no audio from before they were switched off), and IMPACT keeps its level history current while idle so engaging it mid-passage cannot fire a false hit. Its hit counter saturates (it overflowed after ~3 h at 192 kHz).
- SpectralEngine: one shared Hann table, band weights computed only inside the blur zones, frame work spread over H/8 sub-steps with a per-engine stagger (0, 1/3, 2/3): worst block 0.21 ms at 48 kHz / 64 and 0.38 ms at 192 kHz / 256 (budget 1.33 ms).
- Convolution: a new kernel warms in a spare slot for one block before its crossfade (no cold-start click); kernels built for another sample rate are rejected; a pending kernel is only picked up when a retire slot is free, so the audio thread never frees memory.
- PitchShifter splice search step scales with the rate (2 samples at 44.1 / 48 kHz, 8 at 192 kHz), so a restart costs the same at every rate.
- The root-note field understands note names ("C3", "F#2", "Bb0"; middle C = 60 = C3).
- 50 presets added (4–6 per category): designed for real sessions (send returns, tempo-locked movement, mono-safe low end, transient-driven hits), then checked in a measurement lab (Tests/PresetLabTests.cpp, hidden [.presetlab]) against the ranges of the 1.0 library: loudness change, limiter reduction, mono loss, correlation (overall and < 100 Hz), seven-band tonal change, RT60, tail, direct-to-reverb ratio, movement and CPU; also on every other source material for robustness. Tuned in three passes.

## Follow-up fixes (after the audit)

- The impulse generator is not optional: CMake stops if `tools/IRGen` is missing. It used to be skipped without a word, so a build on a case-sensitive disk (the path said `Tools/`) had no factory impulses.
- Very large buffers that must restart empty are marked empty instead of cleared, because the restart happens on the audio thread: TIME's grain rings (8 MB at 192 kHz) and the convolution's input history (37 MB) count what was stored since reset() and never read past it. Every other line is still cleared, the delay's included (as large as TIME's rings): at 192 kHz / 64 samples (0.33 ms per block) the block that switches the delay on takes 0.04 ms, the reverb 0.07 ms.
- Locked to the song, S&H and Drift compute their random values from the cycle number (SplitMix64) instead of drawing them one after another, so every loop pass and bounce repeats them. Running freely they keep the seeded generator. Two factory presets therefore have a new random pattern while the host plays (Occult Signal, Witchlight Arp).
- One table of LFO note lengths (`lfoDivisionBeats`), compared with the names in a test; the mod matrix had its own copy.
- The recovery from a NaN is tested through `EngineTestAccess`, a friend of Engine that only the test binary defines, so the plug-in contains no test hook.
- Parameter names are unique across all modules (tested), because hosts list them in one menu. Where a name was taken twice, the parameter now has the name the mod matrix uses for it: Grain Density, Reverb Mod.
- Multitap uses one of the delay's two lines. The other runs on silence through its loop filters instead of standing still, so a later mode change finds it empty. Clearing it at the change would mean a 4 MB memset on the audio thread (at 192 kHz).
- A filter that drops out of the path is never left standing, or it lets out what it held when its control returns. SAFETY's wet part, WIDTH's Haas and decorrelation high-passes and THICKNESS's ensemble filters are cleared. SPACE's direct low-pass follows the signal instead: starting from zero in the middle of music would make a step, and for the same reason the reverb's restart no longer clears it.
- A THICKNESS layer that comes in during playback, and TIME when it is switched on, fade their input in over 10 ms (`kFeedFadeMs`), besides the fade of their level. Their delay lines start empty, so they would otherwise record the middle of a sound as a step and play it one delay later, when the level is already up. Right after reset() there is no such fade: a hit at the start of playback must reach them in full. The reverb and the delay do without it on purpose, because it would take the attack off a hit they are switched on for. What remains there is a faint step in the first echo or reflection, some 25 dB below a steady low tone (15 dB if the tone is mostly side signal).
- SAFETY's switches crossfade over 30 ms. Mono Safe follows the gain it needs even while it is off, so it comes in at the right value. Loudness Comp follows the auto-gain in every case: when Auto Gain is switched off it glides out with it.
- Braam's floors and ceilings glide with the smoothing time of the value they bound. They were applied after the smoother, so switching Braam made SPACE's size and decay jump.
- A unison voice that is added starts at its own delay. Its restart (new in the audit) came before its settings were applied: it began right on top of the dry sound and needed some seconds to drift to its place.
- A start of playback settles right before the first block, not only in prepareToPlay: some hosts restore the state in between, and the tempo only comes with the audio. `Engine::reset()` runs one control tick so that the modules know their settings, then resets them onto these. prepareToPlay does the same, because a host may ask for the tail before anything plays.
- A module's reset() also forgets its filter designs and restarts its oscillators. Filters are only redesigned when a setting has moved by more than a threshold, so a design from earlier settings could stay. The difference was small (-43 dB at most, at 192 kHz), but with nothing left over two starts can be compared bit by bit, and that test finds any module that keeps something.
- When a host stops or jumps without preparing again (VST3 setProcessing (false), Audio Unit Reset), the next block starts like any other start: tails, echoes and frozen sound are gone, and settings changed meanwhile are in place. Apple and Steinberg describe the call as the moment to clear delay lines and reverbs, and without it the old tail could end up at the beginning of a bounce. Auto Gain keeps what it has learned, because hosts may send the call at every press of Play and some presets would otherwise begin up to 4.6 dB too loud each time. In an offline render it starts over, so that a bounce can be repeated.
- The impulse that prepareToPlay builds is installed only if no newer one was requested meanwhile, as with the other two ways of loading. It now replaces a waiting kernel, which may be the newer one when the host restores the state on another thread.
- The plate's damping filter never closes below 1 Hz. At very short decays its pole came out as exactly 1 in single precision, and the closed filter held its last value until the settings changed back. No factory preset gets there; where the limit applies, the difference stays 40 dB below the reverb.
- The CPU benchmark warms up for 12.5 s: until its 12 s input history is full, the convolution sums fewer partitions, and a short warm-up would understate the load of a long session.

## Sound quality (branch `quality-strong`, December 2026)

Measurements, before and after, are in [docs/QUALITY.md](docs/QUALITY.md). The decisions behind them:

- Old sessions and presets may sound different. Parameter IDs, ranges and saved values keep their meaning; the sound behind them does not have to be identical.
- The latency grew from 4 to 9 ms at 48 kHz: 2.5 ms for linear-phase saturation bands, 2.5 ms for a look-ahead long enough to hold the gain still within a cycle of a low note. It stays fixed and below 10 ms.
- "Iron" was added at the end of the three saturation curve lists. Saved sessions store the index and are not affected; host automation stores a 0-1 position, so automation of these three choices lands on a different curve.
- One spectral pitch shifter serves the harmonizer and the shimmer. Doubler and unison keep the delay-line method: for a few cents it has less delay and sounds the same.
- Hall and plate are one engine. The two had grown apart (decay times, freeze, shimmer), and the plate needed the same scattering matrix to lose its ringing.
- Shimmer turns part of the loop into its shifted copy at equal energy. The tail is therefore as long as Decay says; presets that relied on the old, shorter tails got shorter decays.
- Bass: partials are tracked one by one and the old whole-band method carries only the attack. A pure tracker would start late; the old method alone makes products between the notes.
- Compression: the level is averaged over windows that cancel the ripple of a low note. Plain longer attack times would also have lowered the distortion, but let the hits through.
- Blur: only partials that are clearly tonal keep their phase; the side-to-side angle of these is limited to a quarter turn, so that a mono sum never cancels them.
- The five computed spaces stay, and four recorded ones were added (Sonic Palimpsest, University of Kent, CC BY 4.0). The licence needs a credit: manual, README, `Assets/Spaces/LICENSE.txt` and the tooltip of the Impulse menu.
- The recorded spaces come after "User" in the list, because sessions store the number. The menu shows them first, under headings. Host automation stores a 0-1 position, so automation of Impulse lands on a different space.
- The prepared recordings are in the repository (4.5 MB); the original download (31 MB) is not. Its address and checksum are in the licence file, and `tools/Spaces/prepare_spaces.py` repeats every step from it.
- True stereo from two recordings of one place instead of a mirrored copy: the two are independent (correlation 0.1), as two positions in a real room are. Where a place had only one good recording, it was left out.
- Recording noise is replaced by a falling tail instead of being faded out: a fade shortens the decay, and the noise would be heard behind every quiet passage.
- High Decay makes up for only half the energy that the highs lose. Full compensation made a darker setting start brighter.
- FFT tables are shared by all modules and instances. Making them anew in every `prepare()` cost 2.5 MB that macOS did not take back each time.
- Switches and lists (December 2026): an engine that restarts in the middle of a sound lets its input in instead of starting on the sound at once; otherwise its lines return the sound's abrupt start as a step, after the fade that covered the switch is over. This holds for the late reverb (lines, matrix, algorithm), the Haas lines and the decorrelators of WIDTH, the spectral engines of TIME (40 ms, as long as their output fade) and the resonator (its input and loop coefficients glide like its tuning). The delay crossfades what it writes into its lines as well as what it reads, so the seam between two modes never comes back one delay time later. A reverb or delay switched on in the middle of a sound lets its input in over 2 ms (`kEngageFadeMs`): long enough to turn a step into a kink 40 dB quieter, short enough to keep the attack of a hit it is switched on for (the earlier decision, no input fade at all, left a click 24 dB below a sustained sound). On loud material the SAFETY limiter's own gain riding sits around -47 dB in this measure; that is its work, not a click.


---

The four recorded spaces (Covered Slip, Yarn Store, Submarine, Shelter) are adapted from the
[Sonic Palimpsest Impulse Response Library](https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/),
© 2022 Sonic Palimpsest team, University of Kent, licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
The changes made to them are listed in `Assets/Spaces/LICENSE.txt`. The authors do not endorse this plug-in.
