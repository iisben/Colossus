# Sound quality: targets, measurements, state

The goal of the branch `quality-strong` (started 12 December 2026): bring every effect to a level that stands next to
good commercial plug-ins. This page says what was measured, before and after, and what is still open. Measurements
cannot replace ears. Where only listening can decide, the text says so.

| Step | Effect | State |
|---|---|---|
| 1 | Octaves, harmonies, shimmer | octaves, harmonies and detune done; shimmer follows with the reverb |
| 2 | Algorithmic reverb and plate | open |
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

Cost: one octave layer 1.9 % of one core (M4 Pro, 48 kHz), each further one 0.7 %.
