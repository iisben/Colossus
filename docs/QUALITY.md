# Sound quality: targets, measurements, state

The goal of the branch `quality-strong` (started 12 December 2026): bring every effect to a level that stands next to
good commercial plug-ins. This page says what was measured, before and after, and what is still open. Measurements
cannot replace ears. Where only listening can decide, the text says so.

| Step | Effect | State |
|---|---|---|
| 1 | Octaves, harmonies, shimmer | done |
| 2 | Algorithmic reverb and plate | done |
| 3 | Convolution | done: engine, computed spaces, four recorded spaces |
| 4 | Limiter | done |
| 5 | Saturation, distortion | done |
| 6 | Bass enhancement | done |
| 7 | Multiband compression | done |
| 8 | Stretch, freeze, grains | done |
| 9 | Presets, full checks, files to listen to | done; your ears have the final say |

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

Cost (M4 Pro, 48 kHz): one octave layer 1.4 % of one core, all four 2.7 %; shimmer 2.4 %.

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

High Decay: turning it down used to make the reverb start brighter, because the energy of the highs was kept constant.
Only half of it is made up for now, so the sound no longer gets brighter.

With shimmer the tail now lasts as long as Decay says. Before, 20 % of dual shimmer shortened it by a third.

CPU: hall 0.9 % of one core as before; plate 1.0 % (was 0.4 %).

## 3. Convolution

* True stereo: four paths instead of two. A sound on the left now fills the room on both sides. User files with four
  channels (L-L, L-R, R-L, R-R) work the same way.
* No delay of its own. Before, the first reflection came at least 10.7 ms late when the pre-delay was short.
* Files at other sample rates are converted with a 48-point sinc (flat to 18 kHz; before, a 4-point interpolation that
  dulled the highs).
* The five spaces are computed from geometry: mirror images of two sources in a room with two cardioid microphones,
  scattering, air absorption, and for the canyon 5200 facets per cliff. Left and right are alike in the lows and
  unrelated in the highs, as with real microphones; the old ones had the same relation everywhere.
* Their tails are stored at full resolution down to silence.

| | Cathedral | Silo | Tunnel | Canyon | Void |
|---|---|---|---|---|---|
| Decay, broadband | 5.1 s | 6.7 s | 3.3 s | 3.1 s | 8.1 s |
| Early against late energy (C80) | -3 dB | -2 dB | 4 dB | distinct echoes | -21 dB |

CPU: 1.6 to 1.9 % of one core on top of the reverb, about as before, for twice the work.

### Recorded spaces

The computed spaces are models. Since 12 December 2026 there are four recorded ones beside them, from Chatham Historic
Dockyard: [Sonic Palimpsest, University of Kent](https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/),
CC BY 4.0, with credit (`Assets/Spaces/LICENSE.txt`). All 44 recordings were measured first:

| Place | Finding | Used |
|---|---|---|
| No. 3 Covered Slip, mezzanine | 50 dB of clean decay, two independent positions with the same microphones | yes, *Covered Slip* |
| No. 3 Covered Slip, ground floor | same hall, only 31 dB of clean decay | no |
| Tarred Yarn Store | 60 dB of clean decay up to 20 kHz, two positions with the same microphone | yes, *Yarn Store* |
| Ropery | nearly the same decay as the Yarn Store, but one of the two recordings has nothing usable above 9 kHz | no |
| Submarine Ocelot | overloaded for the first 60 ms: 5 to 12 dB below what the decay behind them says | yes, *Submarine*, with the start lifted back |
| Air raid shelter | KM184: clean, balloons at two places with the same microphones. DPA: overloaded | yes, *Shelter*, from the KM184 |
| HMS Cavalier, Commissioner's House | small rooms; the DPA recordings are overloaded, one clipped flat | no |

Each space is true stereo from two real recordings, one for sound from the left, one for sound from the right. What
`tools/Spaces/prepare_spaces.py` does to them:

* The recording noise is gone. Each half octave goes on falling at its own measured rate, where the original stops at the
  noise or was faded by hand.
* The colour of the balloon and the microphones is taken out, so a space colours by its decay and not by its source.
* Microphones close together made the lows and low mids of the slip and the shelter nearly mono (0.8 at 500 Hz, now 0.3
  and 0.4); the decoded pairs of the yarn store were out of phase around 2 kHz (-0.7, now 0.1), which thins out in mono.
* The direct sound is removed: the plug-in has its own.
* Equally loud on music: from +3 to +9 dB against the dry sound, now +4 to +6.

| | Covered Slip | Yarn Store | Submarine | Shelter |
|---|---|---|---|---|
| Decay at 125 Hz, 1 kHz, 8 kHz | 3.1, 2.7, 0.9 s | 0.9, 1.3, 0.7 s | 1.1, 0.5, 0.25 s | 3.3, 0.8, 0.5 s |
| Early against late energy (C80) | 2.5 dB | 5 dB | 8 dB | 6 dB |
| Decay of the two recordings apart, at 1 kHz | 3 % | 0 % | 0 % | 9 % |

What is open: the selection is small, and the slip is the only large one. There is no recorded church or concert hall.
Sources looked at so far:

| Source | Spaces | Licence as stated | Verdict |
|---|---|---|---|
| [OpenAIR, University of York](https://www.openair.hosted.york.ac.uk/?page_id=2) | York Minster, Hamilton Mausoleum, a mine, a railway tunnel, a reactor hall and more | differs per space; could not be read (the site's certificate has expired) | Best collection for this plug-in, but each space has to be checked first |
| [Voxengo free impulses](https://www.voxengo.com/impulses) | about 40 | no profit from distribution allowed | Not usable; also synthetic, not recorded |

The safest source of all would be your own recordings: a sweep or a balloon in a space you like, four channels if you can.

The computed Silo is 7 dB louder than the other spaces on drums, because of its resonances. It was left as it is: a
preset uses it.

## 4. Limiter

New (`Source/DSP/Safety/TruePeakLimiter.h`): it looks at the signal between the samples, has 4 ms of look-ahead instead
of 1.5, keeps its gain still within a cycle of a low note, and lets go fast after a single peak but slowly after
reduction that goes on. Soft Clip now only takes the tips off short peaks; whatever stays too loud is turned down
instead of being clipped all the time. Below -2 dB of the ceiling nothing is touched (it was -5 dB).

Ceiling -0.3 dB. "Limit Pro" is a commercial limiter with its true-peak mode on, set to the same ceiling.

| | Before, Soft Clip on | After, on | Before, off | After, off | Limit Pro |
|---|---|---|---|---|---|
| Highest true peak | +1.6 dB | -0.28 dB | +0.5 dB | -0.28 dB | -0.1 dB |
| Distortion, 50 Hz tone 6 dB over | -15 dB | -42 dB | -38 dB | -140 dB | -19 to -22 dB |
| Distortion, tone at -3 dB | -51 dB | -142 dB | -142 dB | -142 dB | -146 dB |
| 7 kHz under a loud 60 Hz tone, side products | -4 dB | -36 dB | -40 dB | -84 dB | -16 to -20 dB |
| Full mix, 8 dB over, loudness (RMS) | -10.8 dB | -11.6 dB | -12.0 dB | -11.7 dB | -11.0 to -11.3 dB |
| Drums, 8 dB over, loudness (RMS) | -12.4 dB | -13.6 dB | -15.7 dB | -14.1 dB | -12.7 to -13.3 dB |

With Soft Clip on, sound pushed far over the ceiling is now about 1 dB quieter than before, because it is no longer
clipped flat. Delay of the whole plug-in: 6.5 ms instead of 4 (9 ms with the bands of section 5). CPU: 0.1 % while limiting, nothing otherwise.

## 5. Saturation, exciter, distortion

* The bands have linear phase now. Before, what the bands added was out of phase with the original where two bands meet:
  at full drive, quiet sound had a hole of 26 dB at 220 Hz and of 11 dB at 3.2 kHz. Now it is flat within 1 dB. This
  needs 2.5 ms of delay.
* Four models instead of three curves. Tape: highs saturate first and come back softer, slight hysteresis. Tube: the bias
  moves with the level, so the even harmonics grow as it is driven. Hard: as before. Iron (new): a transformer, whose core
  saturates on lows and leaves highs cleaner.
* The exciter makes a true second and third harmonic (-11 and -14 dB). Before it was mostly a boost with a third at -16 dB.
* The distortion has two stages with the lows held back in front, so a bass note no longer chops everything above it as much.

Folded (aliased) sound below 18 kHz, 7 kHz tone, against the tone:

| | Before | After | Two commercial saturators |
|---|---|---|---|
| Tape | -127 to -71 dB | -86 to -65 dB | -119 to -35 dB |
| Tube | -125 to -74 dB | -123 to -82 dB | |
| Hard | -126 to -61 dB | -127 to -77 dB | |
| Iron | | -76 to -69 dB | |
| Exciter (5 kHz) | -57 dB | -89 dB | |

Tape gave up some of its margin for the memory, which is what makes it sound like tape. CPU: saturation 0.3 % of one core.

## 6. Bass enhancement

The harmonics, the octave below and the sub sine used to work on the bass as a whole. Two notes at once then also give
sums and differences that belong to neither, and the sub sine jumped to wrong notes. Now the bass is taken apart into up
to eight partials (`Source/DSP/Weight/BassVoices.h`), each with its own generator. Until a new note has settled (about
100 ms) the old method carries its attack, so nothing starts later than before.

Wanted sound against everything else (dB, higher is cleaner; notes with five harmonics):

| | Harmonics before | after | Octave below before | after | Sub sine before | after |
|---|---|---|---|---|---|---|
| One note, 41 Hz | 19 | 28 | 27 | 41 | right note | right note |
| Fifth, 55 and 82 Hz | 0 | 25 | 9 | 42 | wrong note | right note |
| Minor third, 65 and 78 Hz | -4 | 22 | 1 | 29 | wrong note | right note |
| Triad from 65 Hz | -1 | 34 | 4 | 48 | wrong note | right note |
| Triad under drums | | | | | wrong note | right note |

A kick that sweeps through the bass note still moves the sub a little while it sounds. CPU: 0.3 % of one core (it was 0.1 %).

## 7. Multiband and parallel compression

What was wrong: the gain followed the waveform of low notes and distorted them, and with the plug-in's main Mix below
100 % the dry sound cancelled the bands at the crossovers (a hole of up to 74 dB at 50 % mix).

Now (`Source/DSP/Loudness/LevelDetector.h`): the level is averaged so that the ripple of a low note cancels, a separate
quick average catches hits, the release is faster after short sounds than after long ones, the thresholds have soft
corners, and the dry sound is turned in phase with the bands.

Distortion of a held note (dB, lower is better), full depth:

| | 41 Hz | 80 Hz | 200 Hz | 1 kHz |
|---|---|---|---|---|
| OTT before | -48 | -57 | -60 | -73 |
| OTT now | -68 | -77 | -83 | -96 |
| OTT at Time 20 %, before | -36 | -46 | -48 | -61 |
| OTT at Time 20 %, now | -55 | -66 | -71 | -96 |
| Parallel before | -54 | -60 | -68 | -81 |
| Parallel now | -94 | -94 | -94 | -93 |
| Weiss DS5, similar settings | -40 | -51 | -61 | -72 |

| | Before | Now |
|---|---|---|
| Response at 50 % main Mix | hole of 74 dB at 2.6 kHz | flat within 0.1 dB |
| Time to settle after a jump of 35 dB (60 Hz / 1 kHz / 6 kHz) | 54 / 32 / 18 ms | 28 / 20 / 16 ms |
| Level range of a full mix (11.3 dB at the input) | 7.8 dB | 6.8 dB |

The Weiss comparison is for scale only: the two have different curves and timing. CPU: less than 0.1 % more.
Attacks on drums come through about 2 dB stronger than before.

## 8. Blur, freeze and grains

What was wrong: random phases made held notes flutter, both sides were mixed into one spectrum so left and right were
lost, new sounds swelled up over more than a whole window, and grains pitched upwards folded high notes back down.

Now (`Source/DSP/Time/SpectralEngine.h`, `GranularCloud.h`): steady partials keep running at their own frequency with a
slow drift and only the rest is random; each side keeps its own spectrum; after an attack the level is estimated from the
part of the window that is filled and the missing overlapping frames are added at once. Grains play both sides, are
read through a filter that follows their pitch, start exactly on attacks, and line their waves up on held notes.

| | Before | Now |
|---|---|---|
| Flutter of a held note, blur or freeze | 5.5 dB | 0.1 dB |
| Flutter of a held chord | 1.6 dB | 0.5 dB |
| A note on one side, level against the other side (blur) | 0 dB | 97 dB |
| New chord within 3 dB of its level, Large window | 272 ms | 135 ms |
| The same, Colossal window | 928 ms | 428 ms |
| Noise burst, MultiRes | 103 ms | 58 ms |
| Grains: flutter of a held note (40 per second, Pan 0) | 4.7 dB | 0.6 dB |
| Grains: a note on one side, against the other (Pan 0) | 0 dB | 72 dB |
| Grains: 7 kHz up a fifth, everything else | -40 dB | -75 dB |
| Grains: 15 kHz up a fifth, what folds back | -16 dB | -54 dB |
| Grains: attack against what follows (input: 2.6 dB) | 1.2 dB | 2.9 dB |

Drums through the blur come out 2 to 3 dB louder than before, because their hits are no longer averaged away.
CPU: blur 0.3 % of one core (0.25 % before), default grains 0.4 % (0.3 %), the densest cloud two octaves up 4.7 % (0.7 %).

## 9. Presets and full checks

All 98 factory presets were rendered with the old and the new version on four kinds of material. Presets were changed
where the new effects moved them: mostly shimmer (shorter decays, as the tail no longer loses energy), the tone of three
presets and the space of two, now the Tunnel instead of the Silo (Catacomb Room, Forged in Steel).

| New against old, all presets and materials | |
|---|---|
| Loudness | -0.04 dB on average, spread 0.17 dB |
| Tone, per band | within 0.15 dB on average |
| Length of the tail | 0.3 dB more on average |

| Check, 12 December 2026 | Result |
|---|---|
| Test suite | 145 cases, all pass |
| pluginval, strictness 10, VST3 in the build folder | pass |
| Plug-in Bench, full run, same file | no failures; one warning, mono output is not offered (by design) |
| Audio Unit | not validated: macOS only tests installed ones |
| CPU, one core of an M4 Pro, 48 kHz / 128 | default preset 2.0 % (was 1.7 %), worst preset 8.5 % (was 5.2 %), everything at maximum 14 % (was 8.3 %) |
| Latency at 48 kHz | 9.0 ms (was 4.0 ms) |
| Memory per instance | 93 MB, and it no longer grows when a host prepares the plug-in again |

Nobody has listened to any of this yet. `Listening/` in the project folder (not in git) has 25 before-and-after pairs at
equal loudness: `Listen.html` plays them with instant switching and a blind mode, `WAV/` holds the same files.

## 10. Switches and lists during playback

A list or switch changed while sound plays must not click. The measure: a steady 60 Hz tone plays, the control is
moved, and the largest second difference of the output in the 0.8 s after the move is taken (a steady tone's is below
-80 dB; a step shows up in it directly, so the number says how loud the click is). Three tones were used: wide
(0.3 / 0.15), side-heavy (0.3 / -0.24) and loud (0.96 / 0.8). The search is a hidden test
(`COLOSSUS_CLICK=all ColossusTests "[.clicksearch]"`, Tests/ClickSearchTests.cpp).

Before, the fades that covered each switch were in place, but the engine behind it restarted on a sound that started
at once, and its lines returned that step later, after the fade was over: one line length later in the reverb, one
delay time later in the delay, one window later in TIME, 12 ms later in the Haas line. Now every restarted engine lets
its input in over 10 ms (TIME: 40 ms), the delay crossfades what it writes as well as what it reads, the resonator
glides its loop coefficients, equal-power blends use sine and cosine instead of square roots, and a reverb or delay
switched on in the middle of a sound lets its input in over 2 ms.

| Switch or list | wide, before -> after | side-heavy, before -> after |
|---|---|---|
| WIDTH on | -18 -> -68 dB | -24 -> -62 dB |
| TIME: Window | -26 -> -78 dB | -22 -> -73 dB |
| TIME: Blur Mode | -29 -> -81 dB | -23 -> -76 dB |
| TIME: resonator Chord | -35 -> -83 dB | -29 -> -76 dB |
| Delay Mode | -42 -> -88 dB | -26 -> -76 dB |
| Reverb on | -34 -> -70 dB | -25 -> -62 dB |
| Delay on | -37 -> -71 dB | -44 -> -78 dB |
| Algorithm (FDN / Plate) | -41 -> -87 dB | -30 -> -78 dB |
| FDN Lines | -37 -> -67 dB | -25 -> -60 dB |
| FDN Matrix | -37 -> -68 dB | -30 -> -60 dB |
| Convolution on / off | -53 -> -77 dB | -45 -> -68 dB |
| Decorrelator type | -50 -> -82 dB | -56 -> -87 dB |
| Shimmer Mode | -87 (unchanged) | -78 (unchanged) |

On the loud tone WIDTH on was -6.6 dB (a step of half the signal) and is -57 dB now; the rest of that column is
-56 dB or quieter once the SAFETY limiter is switched off. With it on, the loud tone drives the limiter, whose own
gain riding measures around -47 dB: that is its work, not a click. The permanent test "Lists and switches change
without a step" holds every move in the table below -60 dB (lines and matrix: -54 dB) on the wide and the
side-heavy tone.


---

The four recorded spaces (Covered Slip, Yarn Store, Submarine, Shelter) are adapted from the
[Sonic Palimpsest Impulse Response Library](https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/),
© 2022 Sonic Palimpsest team, University of Kent, licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
The changes made to them are listed in `Assets/Spaces/LICENSE.txt`. The authors do not endorse this plug-in.
