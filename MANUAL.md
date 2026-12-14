# COLOSSUS: User Manual

Colossus makes a sound bigger in every direction at once: **larger** (space and time), **wider** (stereo field),
**deeper** (front-to-back distance), **heavier** (low end and weight) and **denser** (thickness and loudness). It
does this without the usual side effects. Low end stays mono and tight, the mono fold-down keeps its level, and
loudness stays matched to the input so "bigger" never just means "louder". A limiter makes sure nothing clips.

## Quick start

1. Insert Colossus on a track or bus (stereo, or mono in → stereo out).
2. Drag the **monument** in the middle of the window upwards. Its height is **SIZE**. At 0 the sound passes through
   untouched and the monument is no taller than the small figure standing next to it. Around 40 (the default) the
   sound sits in a room, past 70 it becomes a cathedral, and at 100 it is colossal: the monument leaves the frame and
   you get an 8–12 second, wide, dark space that stays mono-safe.
3. Shape the result by raising the six **pillars** either side of it (**Width, Depth, Weight** on the left,
   **Density, Air, Motion** on the right) and set the dry/wet **Mix** on the bar under the ground line.
4. Or start from a factory preset: click the preset name in the top bar.

Every macro is a "more of this" control. At 0 it does nothing, and raising it pushes several module parameters
together along tuned curves. Macros add to the settings on the module pages and never move them. Each bar on a module
page shows a bright tick at the value the macros are currently driving it to.

## How the window works

Colossus 01 has no knobs. Everything is a slab you drag, and length is magnitude: pillars rise, bars extend, the
monument grows.

- **Drag** a pillar, the monument or a number up and down; drag a bar left and right. Hold **Shift** for fine steps.
- **Double-click** (or Alt-click) resets a control to its default. On a module page, double-click the *value* to
  type one.
- The **status line** at the bottom says what is under the pointer and how to use it. While you drag, it shows the
  value.
- The window opens at 1440 × 900 (or as large as your screen allows) and can be resized by dragging its corner
  (70–200 %, fixed aspect ratio). Everything is drawn as vectors, so it stays sharp. The size is remembered with the
  session.

The window has four parts, top to bottom: the **top bar** (presets, A/B, undo, power), the **site** (the monument,
or a module page or the preset browser laid over it), the **foundation** (the nine modules in signal order) and the
status line. The **IN** and **OUT** level columns stand at the left and right edges in every view.

## The monument

**SIZE** is the height of the monument, read off the ruler on its left. It is bipolar around 40 ("AS SET" on the
ruler):

- **0–40** shrinks the current space down to nothing. Reverb mix, pre-delay, distance, extra width and
  decorrelation fade out, and the decay shortens. SIZE 0 is a clean pass-through apart from the safety stage
  (residual below −40 dB).
- **40** plays the module settings exactly as set. This is the "room" a preset defines.
- **40–100** scales the space up: room size, decay (about 3.75× at 100), pre-delay, reverb mix, diffusion, modulation,
  a touch of shimmer, high-band width, decorrelation, psycho-bass and loudness contour, so the low end grows with
  the room.

The word under the number and along the ruler (UNTOUCHED, ROOM, HALL, CATHEDRAL, COLOSSAL) tells you roughly where you
are. Under it, three **live values** show what the macros are doing to the space right now: decay, pre-delay and
stereo width.

The picture is the sound. Each macro changes the monument in its own way:

| Macro | What you see | What it pushes |
|---|---|---|
| **Width** | the two slabs part and light comes through | stereo width, decorrelation, mono-safe Haas, high-band width, doubler, reverb width |
| **Depth** | haze settles and the stone pales | distance (darker, further away direct sound), air absorption, pre-delay, reverb mix, early reflections |
| **Weight** | the base broadens | psycho-bass harmonics, sub synth, sub sine, low shelf, loudness contour |
| **Density** | the courses of stone pack closer | OTT-style multiband compression, parallel compression, ensemble, unison, saturation |
| **Air** | the top lights up, a beam and motes rise | exciter, air shelf, shimmer, high-band width, longer high-frequency decay |
| **Motion** | the mist starts to drift | modulation depth, auto-pan, width breathing, reverb modulation |
| **Mix** | the monument fades to a dashed outline | dry/wet of the whole effect (phase-aligned, so partial settings never comb) |

The light in the gap between the slabs burns with the signal. Bypass leaves only the outline and the word BYPASSED.

**FREEZE** (under the ground line, right of Mix) holds the reverb tail forever; the input is muted into the tank, so
it can be played over. The whole scene turns ice-blue while it is held. **IMPACT** (stone 08 in the foundation) turns
on the hit detector: sub drops, tail boost and contrast on transients (see IMPACT below). Every detected hit flashes
its stone and sends a ring across the ground.

**Meters.** Everything else on the site is a meter of the output:

- *Stereo field*: the rays of the sun behind the monument. A single ray straight up is mono, a full fan is wide, and
  the L and R marks show where a hard-panned sound would point. The fan turns red when the output is out of phase.
  **Correlation** is under the live values (+1 mono, 0 wide, below 0 out of phase; the thin tick is the lowest recent
  value). Colossus aims for 0.1–0.5 on big settings, which sounds wide and still survives mono.
- *Spectrum*: the mountain range along the ground, 20 Hz to 20 kHz, with a +4.5 dB/octave tilt so a balanced mix
  reads roughly flat. The thin ridge behind it is the peak hold.
- *Levels*: the **IN** and **OUT** columns. The bar is the peak, its bright core the RMS, the line the peak hold and
  the box on top the clip light. On OUT, the red block hanging from the top is the **limiter** gain reduction (GR)
  and AG is the current **auto-gain** correction. The number under each column is the input trim / output gain: drag
  it.

## The foundation: the signal chain

The stones under the site are the modules in the order the signal passes through them: **01 WEIGHT → 02 THICKNESS →
03 LOUDNESS → 04 WIDTH → 05 SPACE → 06 TIME → 07 MOTION → 08 IMPACT → 09 SAFETY**, then **MOD** (the modulators).

- Click the **power mark** on a stone to switch that module on or off.
- Click the rest of the stone to open the module's page. Click it again, the **MONUMENT** stone or the ✕ to go back.
- A stone marked **MACRO** is switched off but kept processing by a macro that needs it (Density needs THICKNESS and
  LOUDNESS, for example).

## Top bar

- **Presets**: ◀ / ▶ step through presets. The name opens the **preset browser**: categories with their counts on the
  left (All, the ten factory categories, then *User*), the presets as a grid. Click one to load it; the browser stays
  open so you can audition. *INIT* resets every parameter, *SAVE AS* stores a user preset, *SHOW FOLDER* opens the
  preset folder in Finder. **EDITED** next to the name marks unsaved changes.
- **SAVE**: type a name and press Enter (or SAVE). User presets are `.colossuspreset` files (plain XML) in
  `~/Library/Audio/Presets/Benerator Audio/Colossus`, so they can be copied between machines.
- **A / B / COPY**: two complete settings slots. *B* starts as a copy of *A*, *COPY* copies the active slot to the
  other.
- **Undo / Redo**: every drag, typed value, switch, preset load, A/B switch and IR load is one undo step (200 steps).
- **Power**: bypass (latency-compensated and click-free; the host's bypass uses the same path).

## Module pages

Every module has one page with all of its parameters. The header carries the module's number and name, a miniature
of the stereo field and spectrum (the monument is out of sight here, its meters are not), the module's *Mix* and its
power switch. The cards below are its sections.

- A **bar** is a value: drag it, double-click it to reset, double-click the number to type. The bright tick is where
  the macros and the modulation are driving it right now.
- A **switch** is clicked. A **choice** shows all of its options side by side when they fit (click one), otherwise a
  menu.
- The **MOD** page has the two LFOs, the envelope follower and the eight-slot modulation matrix.

### WIDTH: left/right

Everything that adds width goes into the *side* channel only, so the mono sum (L+R) never changes.

- *Stereo*: overall width (0–200 %), mid/side gain, separate low and high width around a crossover (keep lows narrow,
  spread highs), **Mono to Stereo** for mono sources.
- *Haas*: delayed copy of the mid in the side channel, with optional micro-detune. *Mono-safe* mode cannot comb in
  mono. *Classic* delays the right channel (the old trick: wider, but not mono-safe).
- *Decorrelation*: velvet-noise (default) or all-pass decorrelators make a mono source genuinely wide. Change *Seed*
  for a different stereo image. *Transient Guard* reduces decorrelation on attacks so drums stay punchy and centred.

### SPACE: size, distance, time

- *Reverb*: **FDN** (a hall or room of 8 or 16 lines, smooth and dense, the default) or **Plate** (dense from the first
  millisecond, brighter and more vocal). Room size, decay (0.1–60 s), diffusion. *Decay* is the time the tail really
  takes, with or without shimmer.
- *Character*: low/high decay multipliers around two crossovers (dark halls: low 1.2–1.5×, high 0.3–0.6×), air
  absorption, modulation, wet low/high cut, wet width. For a darker reverb turn *High Decay* down first and *Wet High
  Cut* second.
- *Early & Pre*: pre-delay (free or tempo-synced), early reflections from a modelled room, **Distance** (pushes the
  dry sound back: darker, quieter, less pre-delay).
- *Shimmer & Freeze*: pitch-shifted feedback inside the tank (Single, Dual with a second interval, or Reverse for
  rising swells) and the infinite **Freeze**. Single and Dual keep chords clean; Reverse plays backwards grains and is
  meant to be rougher.
- *Dynamics*: **Ducking** lowers the reverb while the input plays and lets it bloom in the gaps. **Gate** gives
  gated-reverb drums. **Swell** fades the tail in slowly behind each note.
- *Delay*: stereo, ping-pong or multitap echoes (tempo-synced or free), filtered and modulated, with a send into the
  reverb.
- *Convolution*: real and computed spaces, or your own file. It is blended with the algorithmic reverb by *Conv Level*
  (equal power). To hear a recorded space alone, set *Conv Level* to 100 % and *Early Level* to 0: the recording
  has its own.
  - *Recorded* at Chatham Historic Dockyard: **Covered Slip** (a shipbuilding hall of 1838, about 3 s), **Yarn Store**
    (brick and timber, 1786, 1.3 s: vocals and drums that need a room), **Submarine** (HM Submarine Ocelot: short, hard,
    metallic) and **Shelter** (an air raid shelter: short above, 3 s of boom below; keep an eye on the lows).
  - *Computed* by Colossus, for places nobody can record like this: **Cathedral, Silo, Tunnel, Canyon, Void**.
  - *Your file*: **LOAD IR…** takes WAV, AIFF or FLAC, up to 60 s; mono, stereo, or true stereo with four channels in
    the order left to left, left to right, right to left, right to right. The path is stored with the session.

### WEIGHT: heaviness

- *Psycho Bass*: generates harmonics of the low end so it is felt on small speakers too (four generator types,
  *Character* sets the harmonic balance). *Bass Freq* sets the band it listens to. Every note of a chord gets its own
  harmonics, so two bass notes at once stay clean.
- *Sub*: an octave-down sub synth (each bass note an octave lower) and a clean sine that follows the lowest note of the
  bass (at its pitch or an octave below). Use sparingly on full mixes.
- *Tone*: loudness-contour EQ (Fletcher-Munson style) and a low shelf.

### THICKNESS: density

Doubler (micro-pitch ±cents with independent delays), Ensemble (four BBD-style modes; the pitch wobble cancels in
mono), Unison (2–8 detuned voices), Harmonizer layers (−2, −1, +1 octave, +7 semitones), three-band oversampled
Saturation, Exciter + Air shelf, and a Distortion with tone control.

- *Harmonizer*: chords stay clean, each note is moved on its own. The layers come 37 ms after the direct sound. **Keep
  Formants** holds the colour of a voice or an instrument in place while its pitch moves: 100 % sounds like the same singer
  an octave away, 0 % like a smaller or larger one.
- *Saturation*: each band has its own model. **Tape** saturates the highs first and returns them softer. **Tube** grows
  warmer (even harmonics) the harder it is driven. **Hard** is a plain, edgy clip. **Iron** is a transformer: the lows
  thicken, the highs stay clean.

### LOUDNESS: power

OTT-style three-band upward + downward compression (*Depth* is the main control), parallel "New York" compression,
a transient shaper (attack and sustain, ±100 %) and **Smile** (a one-control loudness EQ). The bands are phase-matched to
the dry path, so partial mixes do not comb. *OTT Time* sets how fast the compressor moves; held bass notes stay undistorted
even at fast settings.

### TIME: vastness

A texture layer that runs after SPACE (equal-power *Mix*):

- *Spectral*: **Blur** smears the sound into a cloud (*MultiRes* uses larger windows for lows and smaller for highs,
  which keeps transients cleaner). Held notes stay steady, everything else turns into air, and left stays left.
  *Window* runs from Small to Colossal, *Smear* sets how long partials hang. *Spectral Freeze* holds the current spectrum.
- *Granular*: a cloud of grains taken from the last 1.5 s: size, density, spray, pitch (± random), reverse
  probability, pan spread. A grain that would contain a hit starts right on it. At *Grain Pan* 0 the cloud keeps the
  stereo image of the input.
- *Resonator*: tuned resonators on a root note and chord (Unison … Dark Cluster, Phrygian) that make any noise or
  drum ring in key. *Decay* and *Brightness* shape the ring.

### MOTION: movement

Auto-pan or rotary (with front/back darkening and optional Doppler), width breathing (side level moves slowly, mono
untouched) and a motion filter (LP/BP/HP, modulatable cutoff and resonance). *Mod Depth* scales everything the
modulators do.

### IMPACT: cinematic hits

Detects hits on the input (*Sensitivity*) and reacts on each one:

- *Sub Drop*: an 808-style falling sine (start → end frequency over *Length*) under the hit.
- *Tail Boost*: briefly opens the reverb after each hit.
- *Contrast*: ducks the wet signal for a moment at the hit, then lets it bloom, so the hit itself stays dry and
  punchy.
- **Braam**: one switch that turns the module into a trailer "braam": forces a −1 octave layer, distortion, a long dark
  reverb and a heavy sub. Best on sustained brass, synths or guitars.

### SAFETY: always last

- *Bass Mono*: everything below *Mono Below* (default 120 Hz) is summed to mono, so the low end is tight and
  identical in mono.
- *Mono Safe*: limits side energy that would vanish in mono (keeps the fold-down loss within 3 dB).
- *Tilt*: a final tilt EQ on the wet signal.
- *Auto Gain*: matches the output loudness (K-weighted) to the input, so bypass comparisons are fair. *Loudness Comp*
  sets how fully it corrects.
- *Soft Clip* + limiter: a look-ahead limiter to the **Ceiling** (default −0.3 dB true peak, so the peaks between the
  samples count too). Output never exceeds the ceiling. With *Soft Clip* on, the tips of short peaks are rounded off before
  the limiter, which keeps drums a little louder; sound that stays too loud is always turned down, not clipped. Nothing
  more than 2 dB below the ceiling is touched.
- *Input / Output*: input trim, output gain and **Oversampling** for the soft clip and limiter: 2× or 4× (4× costs more
  CPU; the latency does not change). THICKNESS does not follow this setting. Its saturation, exciter and distortion
  always run at the highest factor for the sample rate: 4× at 44.1 and 48 kHz, 2× at 88.2 and 96 kHz, none above that.
  An offline bounce uses the highest factor for both.

### MOD: modulation

Two LFOs (sine, triangle, saw up/down, square, S&H and smooth random *Drift*; free in Hz or synced to the host tempo
from 16 bars to 1/16, with 1/4 and 1/8 triplets) and an envelope follower (attack, release, sensitivity). While the host
plays, a synced LFO follows the song position: a loop or a bounce repeats the same movement every time, including the
random values of S&H and Drift. The 8-slot matrix routes any
source to 23 destinations (reverb size/decay/mix, pre-delay, shimmer, width, Haas, decorrelation, filter, pan, grain
density/size, blur, resonator, delay feedback/level, drive, ensemble, psycho bass, OTT depth, tilt) with a bipolar
amount. Modulation is applied on top of macros and is smoothed, so it never clicks.

## Factory presets

106 presets in 11 categories. Each passes the full safety battery (no clipping, no DC, no runaway feedback, tails below
−90 dBFS within twice the decay time):

| Category | Presets |
|---|---|
| Pads | Cathedral of Ash · Leviathan Bloom · Frozen Choir · Velvet Abyss · Glass Horizon · Nebula Drift · Ossuary Strings · Aurora Veil · Underworld · Tidal Pulse |
| Vocals | Void Choir · Hollow Saint · Phantom Doubles · Cold Sermon · Wraith Whisper · Coronation · Legion · Midnight Requiem · Smoke & Concrete · Seance Radio |
| Drums | Titan Kit · Monolith Gate · Siege Engine · Catacomb Room · Colossus Drums · Arena of Kings · Bomb Shelter · Canyon Ritual · Crypt Tape · Thunderhead |
| Bass | Leviathan Sub · Iron Floor · Abyssal Growl · Deep Pressure · Tectonic 808 · Black Undertow · Kraken Reese · Tar Pit · Behemoth Wobble · Deepwater Halo |
| Guitars | Funeral Wall · Drowned Cathedral · Rust Halo · Black Tide · Glacier Swell · Static Rapture · Ghost Town · Iron Curtain · Glass Labyrinth · Basalt Riff |
| Cinematic Hits | Hammer of the Gods · Titanfall · Shockwave · Obsidian Impact · Collapse · Earthsplitter · Forged in Steel · Distant Artillery · Shard Storm |
| Ambient/Drones | Eternal Dusk · Dead Star Drone · Infinite Nave · Grains of Sand · Silent Monolith · Event Horizon · Lunar Tides · Hymn of Giants · Permafrost · Fading Archive |
| Witch House | Coven · Ritual Haze · Occult Signal · Black Candle · Grave Bloom · Screwed Prayer · VHS Exorcism · Witchlight Arp · Sigil · Hex Trap |
| Trailer | Braam Colossus · Epic Rise · War Drums of Ur · Fallen Empire · Dread Pulse · Countdown · Pantheon Stabs · Four-Bar Ascension · Ostinato Engine |
| Recorded Spaces | Slipway Hall · Launch Day · Yarn Store Vocal · Timber Kit · Pressure Hull · Sonar · Blackout · All Clear |
| Utility | Subtle Widen · Mono-Safe Widen · Sub Anchor · Room Glue · Loudness Polish · Dark Hall Send · Plate Send · Quarter Echo Send · Mono to Stereo · Drum Bus Crush |

Presets set SIZE and the macros as well as the module pages, so after loading one, SIZE still scales it from dry
to colossal.

Finding your way:

- **Sends.** *Dark Hall Send*, *Plate Send* and *Quarter Echo Send* (Utility) are 100 % wet, for an aux return. Keep
  SIZE at 40 or above on them: below 40, SIZE fades the dry signal back in.
- **Tempo.** *Tidal Pulse*, *Behemoth Wobble*, *Witchlight Arp*, *Countdown* and *Four-Bar Ascension* move in time with
  the host, and every preset with a note-valued delay or pre-delay follows the host tempo.
- **Hits.** The Cinematic Hits presets, *Thunderhead*, *Canyon Ritual*, *Hex Trap* and *Pantheon Stabs* use IMPACT, which
  reacts to transients: feed them separated hits, stabs or drums rather than a sustained mix.
- **Recorded Spaces.** Two presets for each recorded place. *Slipway Hall* (Covered Slip), *Yarn Store Vocal*,
  *Pressure Hull* (Submarine) and *Blackout* (Shelter) stay close to the recording; *Launch Day*, *Timber Kit*, *Sonar* and
  *All Clear* build on it. A recording has one fixed length: SIZE and Mix change how much of it you hear, while Decay and
  Room Size only change the computed reverb that joins in when Conv Level is below 100 %.
- **Low end.** Bass presets keep the sub mono and dry (high wet low cut, Bass Mono at 130–160 Hz) and put the width
  and space on the harmonics, so they stay solid on club systems and phones.

## Tips

- **Mono check.** Watch the correlation meter. Above 0 is mono-safe. Bass Mono and Mono Safe in SAFETY keep big
  settings honest without your having to think about it.
- **Vocals.** Use *Ducking* (SPACE → Dynamics) so the words stay clear and the space blooms between phrases. Pre-delay
  of 40–80 ms keeps the voice in front of the hall.
- **Drums.** Keep Transient Guard high (WIDTH) and try *Contrast* (IMPACT) so hits punch through a huge room.
- **Full mixes and buses.** Keep SIZE below 60, Weight below 30, and use *Mix* rather than pulling every macro back.
- **Freeze** plus a slow **Motion** gives an endless, moving drone from any chord.
- **Automation.** Every parameter is automatable and smoothed. SIZE sweeps are designed to be automated.

## Technical notes

- **Latency** is fixed and reported to the host: 432 samples (9.0 ms) at 48 kHz, 406 (9.2 ms) at 44.1 kHz, 722 (7.5 ms) at
  96 kHz, 1248 (6.5 ms) at 192 kHz (linear-phase saturation bands, oversampling, limiter look-ahead). Reverb, delay and
  textures are wet effects and add no latency.
- **Stop and Play**: some hosts tell plug-ins to clear themselves when playback starts, stops or jumps. Tails, echoes and
  frozen sound end there, and playback begins clean. Auto Gain keeps its level, except in an offline bounce.
- **Tail**: the host is told the current tail length (2 × decay + 1 s, up to 120 s), so offline bounces include the
  full reverb.
- **CPU** (Apple M4 Pro, 48 kHz / 128): default preset ≈ 2.0 % of one core, factory presets 0.8–8.5 %, every module
  at maximum with 4× oversampling ≈ 14 %.
- **Block size**: audio is processed in 32-sample control ticks internally, so the output is identical whatever buffer
  size the host uses.
- **Realtime safety**: no memory allocation, locks or file access on the audio thread. Impulse responses are prepared
  outside it: in the background when you choose one, at once when a session loads, so playback starts with the right
  one. A new impulse is swapped in with a crossfade.

## Credits

The recorded spaces of the convolution (Covered Slip, Yarn Store, Submarine, Shelter) are adapted from the
[Sonic Palimpsest Impulse Response library](https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/),
© 2022 Sonic Palimpsest team, University of Kent, licensed under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). They were combined to true stereo, cleaned of noise and evened
out in tone; every change is listed in `Assets/Spaces/LICENSE.txt`. The authors do not endorse this plug-in.

## Parameter reference

Every parameter, as the host sees it (ID · name · range · default). Choice parameters list their options.

### Global (Input and Output are the numbers under the IN / OUT columns; Bypass is the power button in the top bar; all four are also on the SAFETY page)

| ID | Name | Range | Default |
|---|---|---|---|
| `in_trim` | Input | -24 – 24 dB | 0 dB |
| `out_gain` | Output | -24 – 12 dB | 0 dB |
| `bypass` | Bypass | off / on | off |
| `os_mode` | Oversampling | 2x · 4x | 2x |

### The monument: SIZE, the macros and Mix

| ID | Name | Range | Default |
|---|---|---|---|
| `m_size` | Size | 0 – 100 % | 40 % |
| `m_width` | Width | 0 – 100 % | 0 % |
| `m_depth` | Depth | 0 – 100 % | 0 % |
| `m_weight` | Weight | 0 – 100 % | 0 % |
| `m_density` | Density | 0 – 100 % | 0 % |
| `m_air` | Air | 0 – 100 % | 0 % |
| `m_motion` | Motion | 0 – 100 % | 0 % |
| `mix` | Mix | 0 – 100 % | 100 % |

### WEIGHT

| ID | Name | Range | Default |
|---|---|---|---|
| `w_on` | Weight On | off / on | on |
| `w_mix` | Weight Mix | 0 – 100 % | 100 % |
| `w_pb_amt` | Harmonics | 0 – 100 % | 30 % |
| `w_pb_freq` | Bass Freq | 40 – 250 Hz | 100 Hz |
| `w_pb_type` | Generator | Full-wave · Half-wave · Polynomial · Feedback | Polynomial |
| `w_pb_char` | Character | 0 – 100 % | 40 % |
| `w_sub_amt` | Sub Synth | 0 – 100 % | 0 % |
| `w_sub_range` | Sub Range | 50 – 200 Hz | 110 Hz |
| `w_sine_amt` | Sub Sine | 0 – 100 % | 0 % |
| `w_sine_oct` | Sine Octave | Fundamental · -1 Oct | Fundamental |
| `w_contour` | Loudness Contour | 0 – 100 % | 0 % |
| `w_shelf` | Low Shelf | -6 – 12 dB | 0 dB |
| `w_shelf_freq` | Shelf Freq | 30 – 300 Hz | 90 Hz |

### THICKNESS

| ID | Name | Range | Default |
|---|---|---|---|
| `t_on` | Thickness On | off / on | off |
| `t_mix` | Thickness Mix | 0 – 100 % | 100 % |
| `t_dbl_amt` | Doubler | 0 – 100 % | 0 % |
| `t_dbl_cents` | Detune | 0 – 25 ct | 9 ct |
| `t_dbl_delay` | Doubler Delay | 5 – 30 ms | 14 ms |
| `t_ens_amt` | Ensemble | 0 – 100 % | 0 % |
| `t_ens_mode` | Ensemble Mode | I · II · III · IV | II |
| `t_ens_depth` | Ensemble Depth | 0 – 100 % | 50 % |
| `t_uni_amt` | Unison | 0 – 100 % | 0 % |
| `t_uni_voices` | Voices | 2 – 8 | 4 |
| `t_uni_detune` | Unison Detune | 0 – 50 ct | 12 ct |
| `t_uni_spread` | Unison Spread | 0 – 100 % | 80 % |
| `t_oct_m2` | -2 Oct | 0 – 100 % | 0 % |
| `t_oct_m1` | -1 Oct | 0 – 100 % | 0 % |
| `t_oct_p1` | +1 Oct | 0 – 100 % | 0 % |
| `t_fifth` | +7 Semis | 0 – 100 % | 0 % |
| `t_formant` | Keep Formants | 0 – 100 % | 70 % |
| `t_sat_drive` | Saturation | 0 – 100 % | 0 % |
| `t_sat_x1` | Sat Low X | 60 – 1000 Hz | 220 Hz |
| `t_sat_x2` | Sat High X | 1000 – 10000 Hz | 3200 Hz |
| `t_sat_lo` | Low Drive | 0 – 100 % | 60 % |
| `t_sat_mid` | Mid Drive | 0 – 100 % | 50 % |
| `t_sat_hi` | High Drive | 0 – 100 % | 35 % |
| `t_sat_lo_type` | Low Curve | Tape · Tube · Hard · Iron | Tape |
| `t_sat_mid_type` | Mid Curve | Tape · Tube · Hard · Iron | Tube |
| `t_sat_hi_type` | High Curve | Tape · Tube · Hard · Iron | Tape |
| `t_air` | Exciter | 0 – 100 % | 0 % |
| `t_air_freq` | Exciter Freq | 1500 – 12000 Hz | 4500 Hz |
| `t_air_shelf` | Air Shelf | 0 – 9 dB | 0 dB |
| `t_dist_amt` | Distortion | 0 – 100 % | 0 % |
| `t_dist_drive` | Dist Drive | 0 – 100 % | 50 % |
| `t_dist_tone` | Dist Tone | 200 – 12000 Hz | 2500 Hz |

### LOUDNESS

| ID | Name | Range | Default |
|---|---|---|---|
| `l_on` | Loudness On | off / on | off |
| `l_mix` | Loudness Mix | 0 – 100 % | 100 % |
| `l_ott_depth` | OTT Depth | 0 – 100 % | 0 % |
| `l_ott_time` | OTT Time | 0 – 100 % | 50 % |
| `l_ott_up` | Upward | 0 – 100 % | 100 % |
| `l_ott_down` | Downward | 0 – 100 % | 100 % |
| `l_ott_x1` | OTT Low X | 60 – 1000 Hz | 150 Hz |
| `l_ott_x2` | OTT High X | 1000 – 10000 Hz | 2500 Hz |
| `l_ott_lo` | OTT Low Out | -12 – 12 dB | 0 dB |
| `l_ott_mid` | OTT Mid Out | -12 – 12 dB | 0 dB |
| `l_ott_hi` | OTT High Out | -12 – 12 dB | 0 dB |
| `l_ny_amt` | NY Comp | 0 – 100 % | 0 % |
| `l_ny_squash` | Squash | 0 – 100 % | 60 % |
| `l_ts_attack` | Attack | -100 – 100 % | 0 % |
| `l_ts_sustain` | Sustain | -100 – 100 % | 0 % |
| `l_smile` | Smile | 0 – 100 % | 0 % |

### WIDTH

| ID | Name | Range | Default |
|---|---|---|---|
| `wd_on` | Width On | off / on | on |
| `wd_mix` | Width Mix | 0 – 100 % | 100 % |
| `wd_width` | Stereo Width | 0 – 200 % | 110 % |
| `wd_mid` | Mid Gain | -12 – 6 dB | 0 dB |
| `wd_side` | Side Gain | -12 – 12 dB | 0 dB |
| `wd_lo_width` | Low Width | 0 – 200 % | 100 % |
| `wd_hi_width` | High Width | 0 – 200 % | 115 % |
| `wd_xover` | Width Crossover | 80 – 2000 Hz | 300 Hz |
| `wd_mono_in` | Mono to Stereo | off / on | off |
| `wd_haas` | Haas Time | 0 – 40 ms | 12 ms |
| `wd_haas_amt` | Haas | 0 – 100 % | 0 % |
| `wd_haas_detune` | Haas Detune | 0 – 100 % | 0 % |
| `wd_haas_mode` | Haas Mode | Mono-safe · Classic | Mono-safe |
| `wd_decor` | Decorrelation | 0 – 100 % | 25 % |
| `wd_decor_type` | Decorrelator | Velvet · Allpass | Velvet |
| `wd_decor_seed` | Seed | 1 – 64 | 7 |
| `wd_decor_len` | Velvet Length | 10 – 40 ms | 30 ms |
| `wd_protect` | Transient Guard | 0 – 100 % | 70 % |

### SPACE

| ID | Name | Range | Default |
|---|---|---|---|
| `s_on` | Space On | off / on | on |
| `s_mix` | Space Mix | 0 – 100 % | 25 % |
| `s_algo` | Algorithm | FDN · Plate | FDN |
| `s_lines` | FDN Lines | 8 · 16 | 16 |
| `s_matrix` | FDN Matrix | Householder · Hadamard | Hadamard |
| `s_size` | Room Size | 0 – 100 % | 50 % |
| `s_decay` | Decay | 0.1 – 60 s | 2.8 s |
| `s_diff` | Diffusion | 0 – 100 % | 75 % |
| `s_lo_mult` | Low Decay | 0.25 – 4 x | 1.3 x |
| `s_hi_mult` | High Decay | 0.1 – 2 x | 0.55 x |
| `s_lo_x` | Low Cross | 80 – 1000 Hz | 250 Hz |
| `s_hi_x` | High Cross | 1000 – 12000 Hz | 4000 Hz |
| `s_damp` | Air Absorption | 0 – 100 % | 35 % |
| `s_mod_depth` | Reverb Mod | 0 – 100 % | 35 % |
| `s_mod_rate` | Mod Rate | 0.05 – 5 Hz | 0.5 Hz |
| `s_locut` | Wet Low Cut | 20 – 1000 Hz | 60 Hz |
| `s_hicut` | Wet High Cut | 1000 – 20000 Hz | 14000 Hz |
| `s_width` | Wet Width | 0 – 200 % | 100 % |
| `s_predelay` | Pre-delay | 0 – 500 ms | 20 ms |
| `s_pd_sync` | Pre-delay Sync | off / on | off |
| `s_pd_div` | Pre-delay Note | 1/64 · 1/32 · 1/16T · 1/16 · 1/16D · 1/8T · 1/8 · 1/8D · 1/4T · 1/4 · 1/4D · 1/2 · 1/1 | 1/16 |
| `s_er_level` | Early Level | 0 – 100 % | 35 % |
| `s_distance` | Distance | 0 – 100 % | 20 % |
| `s_shim_amt` | Shimmer | 0 – 100 % | 0 % |
| `s_shim_mode` | Shimmer Mode | Single · Dual · Reverse | Single |
| `s_shim_pitch` | Shimmer Pitch | -24 – 24 st | 12 st |
| `s_shim_pitch2` | Shimmer Pitch 2 | -24 – 24 st | -12 st |
| `s_freeze` | Freeze | off / on | off |
| `s_duck` | Ducking | 0 – 100 % | 0 % |
| `s_duck_rel` | Duck Release | 20 – 2000 ms | 250 ms |
| `s_gate` | Gate | off / on | off |
| `s_gate_thr` | Gate Threshold | -60 – 0 dB | -30 dB |
| `s_gate_hold` | Gate Hold | 10 – 1000 ms | 250 ms |
| `s_swell` | Swell | 0 – 100 % | 0 % |
| `d_on` | Delay On | off / on | off |
| `d_mode` | Delay Mode | Stereo · Ping-Pong · Multitap | Ping-Pong |
| `d_time` | Delay Time | 1 – 2000 ms | 375 ms |
| `d_sync` | Delay Sync | off / on | on |
| `d_div` | Delay Note | 1/64 · 1/32 · 1/16T · 1/16 · 1/16D · 1/8T · 1/8 · 1/8D · 1/4T · 1/4 · 1/4D · 1/2 · 1/1 | 1/8D |
| `d_fb` | Feedback | 0 – 95 % | 35 % |
| `d_level` | Delay Level | 0 – 100 % | 25 % |
| `d_to_verb` | Delay > Reverb | 0 – 100 % | 30 % |
| `d_locut` | Delay Low Cut | 20 – 2000 Hz | 150 Hz |
| `d_hicut` | Delay High Cut | 1000 – 20000 Hz | 6000 Hz |
| `d_mod` | Delay Mod | 0 – 100 % | 15 % |
| `c_on` | Convolution On | off / on | off |
| `c_ir` | Impulse | Cathedral · Silo · Tunnel · Canyon · Void · User · Covered Slip · Yarn Store · Submarine · Shelter | Cathedral |
| `c_level` | Conv Level | 0 – 100 % | 50 % |

### TIME

| ID | Name | Range | Default |
|---|---|---|---|
| `tm_on` | Time On | off / on | off |
| `tm_mix` | Time Mix | 0 – 100 % | 50 % |
| `tm_blur` | Blur | 0 – 100 % | 60 % |
| `tm_mode` | Blur Mode | PaulStretch · MultiRes | PaulStretch |
| `tm_window` | Window | Small · Medium · Large · Huge · Colossal | Large |
| `tm_smear` | Smear | 0 – 100 % | 50 % |
| `tm_freeze` | Spectral Freeze | off / on | off |
| `tm_grain_amt` | Granular | 0 – 100 % | 0 % |
| `tm_grain_size` | Grain Size | 10 – 500 ms | 120 ms |
| `tm_grain_dens` | Grain Density | 1 – 100 /s | 18 /s |
| `tm_grain_spray` | Spray | 0 – 100 % | 40 % |
| `tm_grain_pitch` | Grain Pitch | -24 – 24 st | 0 st |
| `tm_grain_prand` | Pitch Random | 0 – 12 st | 0 st |
| `tm_grain_rev` | Reverse | 0 – 100 % | 20 % |
| `tm_grain_pan` | Grain Pan | 0 – 100 % | 70 % |
| `tm_res_amt` | Resonator | 0 – 100 % | 0 % |
| `tm_res_root` | Root Note | 24 – 72 note | 36 note |
| `tm_res_chord` | Chord | Unison · Octaves · Fifths · Minor · Major · Sus4 · Minor 7 · Dark Cluster · Phrygian | Minor |
| `tm_res_decay` | Res Decay | 0.1 – 10 s | 2.5 s |
| `tm_res_bright` | Res Brightness | 0 – 100 % | 40 % |

### MOTION / MOD

| ID | Name | Range | Default |
|---|---|---|---|
| `mo_on` | Motion On | off / on | off |
| `mo_mix` | Motion Mix | 0 – 100 % | 100 % |
| `mo_depth` | Mod Depth | 0 – 100 % | 50 % |
| `mo_pan_mode` | Pan Mode | Auto-pan · Rotary | Auto-pan |
| `mo_pan_rate` | Pan Rate | 0.01 – 10 Hz | 0.15 Hz |
| `mo_pan_depth` | Pan Depth | 0 – 100 % | 0 % |
| `mo_doppler` | Doppler | 0 – 100 % | 0 % |
| `mo_breathe` | Width Breath | 0 – 100 % | 0 % |
| `mo_breathe_rate` | Breath Rate | 0.01 – 5 Hz | 0.1 Hz |
| `mo_filt_type` | Filter | Off · Low-pass · Band-pass · High-pass | Off |
| `mo_filt_cut` | Cutoff | 20 – 20000 Hz | 8000 Hz |
| `mo_filt_res` | Resonance | 0 – 100 % | 20 % |
| `mo_l1_rate` | LFO 1 Rate | 0.01 – 20 Hz | 0.2 Hz |
| `mo_l1_shape` | LFO 1 Shape | Sine · Triangle · Saw Up · Saw Down · Square · S&H · Drift | Sine |
| `mo_l1_sync` | LFO 1 Sync | off / on | off |
| `mo_l1_div` | LFO 1 Note | 16 Bars · 8 Bars · 4 Bars · 2 Bars · 1 Bar · 1/2 · 1/4 · 1/8 · 1/16 · 1/4T · 1/8T | 1 Bar |
| `mo_l2_rate` | LFO 2 Rate | 0.01 – 20 Hz | 0.07 Hz |
| `mo_l2_shape` | LFO 2 Shape | Sine · Triangle · Saw Up · Saw Down · Square · S&H · Drift | Drift |
| `mo_l2_sync` | LFO 2 Sync | off / on | off |
| `mo_l2_div` | LFO 2 Note | 16 Bars · 8 Bars · 4 Bars · 2 Bars · 1 Bar · 1/2 · 1/4 · 1/8 · 1/16 · 1/4T · 1/8T | 4 Bars |
| `mo_env_att` | Env Attack | 1 – 200 ms | 10 ms |
| `mo_env_rel` | Env Release | 20 – 2000 ms | 300 ms |
| `mo_env_sens` | Env Sensitivity | 0 – 100 % | 50 % |

### IMPACT

| ID | Name | Range | Default |
|---|---|---|---|
| `im_on` | Impact On | off / on | off |
| `im_sens` | Sensitivity | 0 – 100 % | 50 % |
| `im_braam` | Braam | off / on | off |
| `im_drop` | Sub Drop | 0 – 100 % | 50 % |
| `im_drop_len` | Drop Length | 50 – 2000 ms | 600 ms |
| `im_drop_start` | Drop Start | 40 – 400 Hz | 120 Hz |
| `im_drop_end` | Drop End | 20 – 100 Hz | 32 Hz |
| `im_tail` | Tail Boost | 0 – 100 % | 40 % |
| `im_contrast` | Contrast | 0 – 100 % | 30 % |
| `im_contrast_time` | Contrast Time | 5 – 200 ms | 40 ms |

### SAFETY

| ID | Name | Range | Default |
|---|---|---|---|
| `sf_on` | Safety On | off / on | on |
| `sf_bass_mono` | Bass Mono | off / on | on |
| `sf_bass_freq` | Mono Below | 20 – 500 Hz | 120 Hz |
| `sf_mono_safe` | Mono Safe | off / on | on |
| `sf_tilt` | Tilt | -6 – 6 dB | 0 dB |
| `sf_autogain` | Auto Gain | off / on | on |
| `sf_lcomp` | Loudness Comp | 0 – 100 % | 50 % |
| `sf_clip` | Soft Clip | off / on | on |
| `sf_ceiling` | Ceiling | -12 – 0 dB | -0.3 dB |

### MOD matrix (8 slots)

| ID | Name | Range | Default |
|---|---|---|---|
| `mo_s1_src` … `mo_s8_src` | Slot n Source | None · LFO 1 · LFO 2 · Envelope | None |
| `mo_s1_dst` … `mo_s8_dst` | Slot n Dest | None · Reverb Size · Reverb Decay · Reverb Mix · Pre-delay · Shimmer · Reverb Mod · Width · Haas · Decorrelation · Filter Cutoff · Filter Res · Pan Depth · Grain Density · Grain Size · Blur · Resonator · Delay Feedback · Delay Level · Drive · Ensemble · Psycho Bass · OTT Depth · Tilt | None |
| `mo_s1_amt` … `mo_s8_amt` | Slot n Amount | −100 – 100 % | 0 % |

---

The four recorded spaces (Covered Slip, Yarn Store, Submarine, Shelter) are adapted from the
[Sonic Palimpsest Impulse Response Library](https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/),
© 2022 Sonic Palimpsest team, University of Kent, licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
The changes made to them are listed in `Assets/Spaces/LICENSE.txt`. The authors do not endorse this plug-in.
