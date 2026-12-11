# Decisions log (one line each: decision — why)

- JUCE pinned to tag 8.0.15 (latest JUCE 8 release at build time) — newest SDK/Xcode 27 support.
- Catch2 v3.16.1 via FetchContent for tests — spec allows Catch2; compact reporter gives one line per failure.
- Build with Apple clang (/usr/bin/clang++) not Homebrew clang on PATH — Apple toolchain is required for universal AU/VST3 bundles.
- Shared sources in an INTERFACE library compiled into both plug-in and test tool (Pamplejuce pattern) — tests drive the real processor.
- Test tool is native-arch only; plug-ins are universal (arm64+x86_64) — halves test build time.
- Bundles ad-hoc signed by a POST_BUILD `codesign -s -` step — spec: ad-hoc only.
- Git commits use repo-local identity "Benerator Audio" — no global git identity configured.
