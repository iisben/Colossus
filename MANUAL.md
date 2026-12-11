# COLOSSUS: User Manual

Colossus makes a sound bigger in every direction at once: **larger** (space and time), **wider** (stereo field),
**deeper** (front-to-back distance), **heavier** (low end and weight) and **denser** (thickness and loudness). It
does this without the usual side effects. Low end stays mono and tight, the mono fold-down keeps its level, and
loudness stays matched to the input so "bigger" never just means "louder". A limiter makes sure nothing clips.

## Quick start

1. Insert Colossus on a track or bus (stereo, or mono in → stereo out).
2. Turn **SIZE**. At 0 the sound passes through untouched. Around 40 (the default) it sits in a room, past 70 it
   becomes a cathedral, and at 100 it is colossal: an 8–12 second, wide, dark space that stays mono-safe.
3. Shape the result with the seven macros under SIZE: **Width, Depth, Weight, Density, Air, Motion, Mix**.
4. Or start from a factory preset: click the preset name in the top bar and pick a category.

Every macro is a "more of this" control. At 0 it does nothing, and turning it up pushes several Advanced parameters
together along tuned curves. Macros add to the Advanced settings and never move the knobs on the Advanced page. Each
knob there shows a thin ring with the value the macros are currently driving it to.

## The main page

**SIZE** (the giant knob) is bipolar around 40:

- **0–40** shrinks the current space down to nothing. Reverb mix, pre-delay, distance, extra width and
  decorrelation fade out, and the decay shortens. SIZE 0 is a clean pass-through apart from the safety stage
  (residual below −40 dB).
- **40** plays the Advanced settings exactly as set. This is the "room" a preset defines.
- **40–100** scales the space up: room size, decay (about 3.75× at 100), pre-delay, reverb mix, diffusion, modulation,
  a touch of shimmer, high-band width, decorrelation, psycho-bass and loudness contour, so the low end grows with
  the room.

The word under the value (UNTOUCHED, ROOM, HALL, CATHEDRAL, COLOSSAL) tells you roughly where you are.

| Macro | What it pushes |
|---|---|
| **Width** | stereo width, decorrelation, mono-safe Haas, high-band width, doubler, reverb width |
| **Depth** | distance (darker, further away direct sound), air absorption, pre-delay, reverb mix, early reflections |
| **Weight** | psycho-bass harmonics, sub synth, sub sine, low shelf, loudness contour |
| **Density** | OTT-style multiband compression, parallel compression, ensemble, unison, saturation |
| **Air** | exciter, air shelf, shimmer, high-band width, longer high-frequency decay |
| **Motion** | modulation depth, auto-pan, width breathing, reverb modulation |
| **Mix** | dry/wet of the whole effect (phase-aligned, so partial settings never comb) |

**FREEZE** holds the reverb tail forever (the input is muted into the tank, so it can be played over). **IMPACT**
turns on the hit detector: sub drops, tail boost and contrast on transients (see IMPACT below). The pulse on the
IMPACT chip flashes on every detected hit.

The **module chips** (WEIGHT … SAFETY) light up when a module is processing, either because you switched it on or
because a macro engaged it. Click a chip to open its Advanced tab.

**Meters**

- *Stereo Field*: a goniometer (vertical = mono, horizontal = side) and a correlation meter (+1 mono, 0 wide,
  −1 out of phase). Colossus aims for 0.1–0.5 on big settings, which sounds wide and still survives mono.
- *Spectrum*: output spectrum with a +4.5 dB/octave tilt, so a balanced mix reads roughly flat.
- *Levels*: input and output peak/RMS with peak hold and clip lights, plus the current **AUTO-GAIN** correction and
  **LIMITER** gain reduction.

## Top bar

- **Preset browser**: ◀ / ▶ step through presets, the name opens a menu by category (factory categories, then
  *User*), *Init* resets every parameter, *Save As…* stores a user preset, *Reveal user folder* opens it in Finder.
  An asterisk marks unsaved changes.
- **SAVE**: type a name and press Enter (or OK). User presets are `.colossuspreset` files (plain XML) in
  `~/Library/Audio/Presets/Benerator Audio/Colossus`, so they can be copied between machines.
- **A / B / COPY**: two complete settings slots. *B* starts as a copy of *A*, *COPY* copies the active slot to the
  other.
- **Undo / Redo**: every knob gesture, preset load, A/B switch and IR load is one undo step (200 steps).
- **MAIN / ADVANCED**: switch pages.
- **Power**: bypass (latency-compensated and click-free; the host's bypass uses the same path).

The window can be resized by dragging its corner (60–200 %, fixed aspect ratio). The size is remembered with the
session.

## Advanced page

Ten tabs: **WIDTH · SPACE · WEIGHT · THICKNESS · LOUDNESS · TIME · MOTION · IMPACT · SAFETY · MOD**. Each tab has the
module's power switch and *Mix* in its first card, and an LED that shows whether the module is processing. Double-click
any knob to reset it. Hover for its full name.

### WIDTH: left/right

Everything that adds width goes into the *side* channel only, so the mono sum (L+R) never changes.

- *Stereo*: overall width (0–200 %), mid/side gain, separate low and high width around a crossover (keep lows narrow,
  spread highs), **Mono to Stereo** for mono sources.
- *Haas*: delayed copy of the mid in the side channel, with optional micro-detune. *Mono-safe* mode cannot comb in
  mono. *Classic* delays the right channel (the old trick: wider, but not mono-safe).
- *Decorrelation*: velvet-noise (default) or all-pass decorrelators make a mono source genuinely wide. Change *Seed*
  for a different stereo image. *Transient Guard* reduces decorrelation on attacks so drums stay punchy and centred.

### SPACE: size, distance, time

- *Reverb*: **FDN** (8/16-line feedback delay network, smooth and dense, the default) or **Plate** (Dattorro figure-8
  tank, brighter and more vocal). Room size, decay (0.1–60 s), diffusion.
- *Character*: low/high decay multipliers around two crossovers (dark halls: low 1.2–1.5×, high 0.3–0.6×), air
  absorption, modulation, wet low/high cut, wet width.
- *Early & Pre*: pre-delay (free or tempo-synced), early reflections from a modelled room, **Distance** (pushes the
  dry sound back: darker, quieter, less pre-delay).
- *Shimmer & Freeze*: pitch-shifted feedback inside the tank (Single, Dual with a second interval, or Reverse for
  rising swells) and the infinite **Freeze**.
- *Dynamics*: **Ducking** lowers the reverb while the input plays and lets it bloom in the gaps. **Gate** gives
  gated-reverb drums. **Swell** fades the tail in slowly behind each note.
- *Delay*: stereo, ping-pong or multitap echoes (tempo-synced or free), filtered and modulated, with a send into the
  reverb.
- *Convolution*: five built-in impulse responses (**Cathedral, Silo, Tunnel, Canyon, Void**), generated by Colossus
  itself, or your own file (*Load IR…*: WAV/AIFF/FLAC, up to 60 s, mono or stereo). It is blended with the algorithmic
  reverb by *Conv Level* (equal power). User IRs are referenced by path and stored with the session.

### WEIGHT: heaviness

- *Psycho Bass*: generates harmonics of the low end so it is felt on small speakers too (four generator types,
  *Character* sets the harmonic balance). *Bass Freq* sets the band it listens to.
- *Sub*: an octave-down sub synth (from the bass pitch) and a clean sine that follows the bass (at the fundamental or
  an octave below). Use sparingly on full mixes.
- *Tone*: loudness-contour EQ (Fletcher-Munson style) and a low shelf.

### THICKNESS: density

Doubler (micro-pitch ±cents with independent delays), Ensemble (four BBD-style modes; the pitch wobble cancels in
mono), Unison (2–8 detuned voices), Harmonizer layers (−2, −1, +1 octave, +7 semitones), three-band oversampled
Saturation (tape, tube or hard curve per band), Exciter + Air shelf, and a Distortion with tone control.

### LOUDNESS: power

OTT-style three-band upward + downward compression (*Depth* is the main control), parallel "New York" compression,
a transient shaper (attack and sustain, ±100 %) and **Smile** (one-knob loudness EQ). The bands are phase-matched to
the dry path, so partial mixes do not comb.

### TIME: vastness

A texture layer that runs after SPACE (equal-power *Mix*):

- *Spectral*: **Blur** smears the sound into a cloud (PaulStretch-style random-phase STFT; *MultiRes* uses larger
  windows for lows and smaller for highs, which keeps transients cleaner). *Window* runs from Small to Colossal,
  *Smear* sets how long partials hang. *Spectral Freeze* holds the current spectrum.
- *Granular*: a cloud of grains taken from the last 1.5 s: size, density, spray, pitch (± random), reverse
  probability, pan spread.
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
- *Soft Clip* + limiter: oversampled soft clipper and a look-ahead limiter to the **Ceiling** (default −0.3 dBFS).
  Output never exceeds the ceiling.
- *Input / Output*: input trim, output gain, oversampling (2× or 4× for the nonlinear stages; 4× costs more CPU,
  latency does not change).

### MOD: modulation

Two LFOs (sine, triangle, saw up/down, square, S&H and smooth random *Drift*; free in Hz or synced to the host tempo
from 16 bars to 1/16 triplets) and an envelope follower (attack, release, sensitivity). The 8-slot matrix routes any
source to 23 destinations (reverb size/decay/mix, pre-delay, shimmer, width, Haas, decorrelation, filter, pan, grain
density/size, blur, resonator, delay feedback/level, drive, ensemble, psycho bass, OTT depth, tilt) with a bipolar
amount. Modulation is applied on top of macros and is smoothed, so it never clicks.

## Factory presets

48 presets in 10 categories. Each passes the full safety battery (no clipping, no DC, no runaway feedback, tails below
−90 dBFS within twice the decay time):

| Category | Presets |
|---|---|
| Pads | Cathedral of Ash · Leviathan Bloom · Frozen Choir · Velvet Abyss · Glass Horizon |
| Vocals | Void Choir · Hollow Saint · Phantom Doubles · Cold Sermon · Wraith Whisper |
| Drums | Titan Kit · Monolith Gate · Siege Engine · Catacomb Room · Colossus Drums |
| Bass | Leviathan Sub · Iron Floor · Abyssal Growl · Deep Pressure |
| Guitars | Funeral Wall · Drowned Cathedral · Rust Halo · Black Tide |
| Cinematic Hits | Hammer of the Gods · Titanfall · Shockwave · Obsidian Impact · Collapse |
| Ambient/Drones | Eternal Dusk · Dead Star Drone · Infinite Nave · Grains of Sand · Silent Monolith |
| Witch House | Coven · Ritual Haze · Occult Signal · Black Candle · Grave Bloom |
| Trailer | Braam Colossus · Epic Rise · War Drums of Ur · Fallen Empire · Dread Pulse |
| Utility | Subtle Widen · Mono-Safe Widen · Sub Anchor · Room Glue · Loudness Polish |

Presets set SIZE and the macros as well as the Advanced page, so after loading one, SIZE still scales it from dry
to colossal.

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

- **Latency** is fixed and reported to the host: 192 samples (4.0 ms) at 48 kHz, 186 at 44.1 kHz, 242 at 96 kHz, 288 at
  192 kHz (oversampling + limiter look-ahead). Reverb, delay and textures are wet effects and add no latency.
- **Tail**: the host is told the current tail length (2 × decay + 1 s, up to 120 s), so offline bounces include the
  full reverb.
- **CPU** (Apple M4 Pro, 48 kHz / 128): default preset ≈ 1.5 % of one core, factory presets 0.7–5 %, every module at
  maximum with 4× oversampling ≈ 7.5 %.
- **Block size**: audio is processed in 32-sample control ticks internally, so the output is identical whatever buffer
  size the host uses.
- **Realtime safety**: no memory allocation, locks or file access on the audio thread. Impulse responses are loaded
  and prepared on a background thread and swapped in with a crossfade.

## Parameter reference

Every parameter, as the host sees it (ID · name · range · default). Choice parameters list their options.
