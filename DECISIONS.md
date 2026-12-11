# Decisions log (one line each: decision — why)

- JUCE pinned to tag 8.0.15 (latest JUCE 8 release at build time) — newest SDK/Xcode 27 support.
- Catch2 v3.16.1 via FetchContent for tests — spec allows Catch2; compact reporter gives one line per failure.
- Build with Apple clang (/usr/bin/clang++) not Homebrew clang on PATH — Apple toolchain is required for universal AU/VST3 bundles.
- Shared sources in an INTERFACE library compiled into both plug-in and test tool (Pamplejuce pattern) — tests drive the real processor.
- Test tool is native-arch only; plug-ins are universal (arm64+x86_64) — halves test build time.
- Bundles ad-hoc signed by a POST_BUILD `codesign -s -` step — spec: ad-hoc only.
- Git commits use repo-local identity "Benerator Audio" — no global git identity configured.
- All ~220 parameters declared once in an X-macro (Source/Params/ParamDefs.h) — enum, spec table and APVTS layout can never drift apart.
- Control rate = 32-sample ticks independent of host block size; floats smoothed in the normalised domain + per-sample ramps — no zipper, output identical for any block size.
- Macro/mod offsets are added in the normalised domain and clamped (ParamEngine) — base parameters are never moved.
- Bass mono = LR4 high-pass on the side channel only (mid untouched) — keeps the global dry/wet phase-coherent (a full LR split would put an all-pass on the wet).
- Mono Safe limits side gain so side energy never exceeds mid energy (correlation >= 0) — 80 ms detector, 20 ms down / 300 ms up.
- "Loudness comp" interpreted as equal-loudness compensation: when auto-gain turns the wet down it adds proportional low/high shelf lift — spec lists it separately from auto-gain.
- Auto-gain matches wet K-weighted loudness (1 s integrator) to the input, -18..+12 dB, adapts only while input is present so tails keep their gain.
- Output stage: knee soft-clipper (linear to ceiling-5 dB, asymptote ceiling+1 dB) then 1.5 ms look-ahead limiter (min-hold + release + box-average) inside the oversampled section, then a hard ceiling clamp — guarantees peak <= ceiling.
- Oversampled sections pad lower factors to the highest allowed factor's latency and switch factor via a warm-up + 10 ms crossfade — latency never changes at run time.
- Output gain applies after the dry/wet mix (both paths) and before the limiter; dry path is taken after input trim.
- Host bypass is a real parameter with latency-compensated crossfade; processBlockBypassed also delays by the latency.
