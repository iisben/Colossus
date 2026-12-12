# Sound quality: targets, measurements, state

The goal of the branch `quality-strong` (started 12 December 2026): bring every effect to a level that stands next to
good commercial plug-ins. This page says what was measured, before and after, and what is still open. Measurements
cannot replace ears. Where only listening can decide, the text says so.

| Step | Effect | State |
|---|---|---|
| 1 | Octaves, harmonies, shimmer | done |
| 2 | Algorithmic reverb and plate | done |
| 3 | Convolution | open |
| 4 | Limiter | open |
| 5 | Saturation, distortion | open |
| 6 | Bass enhancement | open |
| 7 | Multiband compression | open |
| 8 | Stretch, freeze, grains | open |
| 9 | Presets, full checks, files to listen to | open |

Tools: `ColossusRender` (target in CMake) renders files with any settings; `Tests/QualityTests.cpp` holds the floors that
must not be lost (`scripts/test.sh "[quality]"`).

## 1. Octaves and harmonies

The octave layers were delay-line shifters. They are now one polyphonic spectral shifter
(`Source/DSP/Common/SpectralShifter.h`) with two resolutions, phases aligned at every attack, and a new control, Keep
Formants. Measured on each layer alone (-2 octaves, -1 octave, +1 octave, +7 semitones):

| | Before | After |
|---|---|---|
| Level of chord partials moving up and down (standard deviation) | 1.6, 3.6, 0.2, 0.4 dB | 0.03, 0.01, 0.07, 0.03 dB |
| Wanted against unwanted sound, chord with two notes 15 Hz apart | 13, 12, 4, 9 dB | 14, 14, 15, 14 dB |
| A single click | lost in two of four layers | always there, in one place |
| Spectral envelope of speech, up layers (error) | 4.9, 3.3 dB | 2.6, 1.7 dB at 70 % |
| Delay of the layer | 14 to 68 ms, varying | 37 ms, constant |

Doubler and unison keep the delay-line method, which suits small detunes, but with one playing head, splices aligned to a
fraction of a sample, and 12-point interpolation: flat to 18 kHz (it lost 4 to 8 dB above 10 kHz), no ripple on steady
tones (up to 26 dB at 15 kHz), interpolation products at -70 dB (-13 to -38 dB).

Shimmer uses the same shifter, one per side inside the reverb loop. The blend keeps its energy, so the tail lasts as
long as the decay says. Partials of a four-note chord against everything else in the tail (dB, higher is cleaner):

| | Before | After | Eventide ShimmerVerb |
|---|---|---|---|
| One octave up, hall | 6.1 | 6.4 | 6.9 to 8.6 |
| One octave up, plate | -2.3 | 10.5 | |
| Up and down | 0.9 | 10.5 | |
| A fifth up | 3.1 | 13.2 | |

Reverse shimmer keeps its backwards grains and is not meant to be clean (0.8 dB).

Cost (M4 Pro, 48 kHz): one octave layer about 1.3 % of one core; shimmer 2.4 %.

## 2. Algorithmic reverb and plate

Hall and plate are now two voices of one engine (`Source/DSP/Space/LateReverb.h`): a feedback delay network with a
scattering matrix, slow energy-keeping rotations, 8-point interpolation, and outputs from inside the lines. The early
reflections (`EarlyReflections.h`) come from a room model with 44 reflections per ear instead of 18.

"Ringing" is the spread of the tail's fine spectrum; endless resonances give 5.6 dB, and a higher figure sounds
metallic. "Dense after" is when the echoes are as dense as noise (90 %).

| | Before | After | Valhalla FutureVerb | Eventide SP2016 |
|---|---|---|---|---|
| Ringing, hall 3 s | 6.1 to 6.5 dB | 5.5 to 5.7 dB | 5.4 to 5.5 dB | 5.5 to 7.4 dB |
| Ringing, small room 1.2 s | 8.1 to 9.3 dB | 5.9 to 6.1 dB | 5.3 to 5.5 dB | |
| Ringing, plate 3 s | 5.7 to 6.2 dB | 5.6 to 5.7 dB | | |
| Dense after, hall | 50 ms | 50 ms | 50 to 60 ms | 95 ms |
| Dense after, plate | 250 ms | 10 ms | | |
| Decay set to 3.0 s, 60 Hz to 9 kHz, hall | 2.8 to 3.1 s | 3.0 to 3.1 s | | |
| Decay set to 3.0 s, 60 Hz to 9 kHz, plate | 2.2 to 3.7 s | 3.0 to 3.2 s | | |
| Freeze, level after 28 s | | within 0.5 dB, highs too | | |

Not proven by measurement: whether the modulation sounds lush rather than busy, and which of these reverbs is nicer.
Small rooms remain 0.6 dB behind Valhalla. The plate is brighter than before (it used to lose its highs).

CPU: hall 0.9 % of one core as before; plate 1.0 % (was 0.4 %).
