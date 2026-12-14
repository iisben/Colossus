# Colossus

An audio plug-in that makes any sound huge.

I made it because I love huge sounds. Pads that fill a cathedral, drums that hit like a building coming down,
vocals that hang in the air, basses you feel in your chest. Getting there usually takes a chain of reverbs,
wideners, doublers, saturators and a limiter, and then it falls apart in mono or turns to mud. Colossus does the
whole chain in one window and keeps the result tight: the low end stays mono, the mono mix keeps its level, and
nothing clips.

## Download

- **[Colossus 1.0.2 for macOS](https://github.com/iisben/Colossus/releases/latest/download/Colossus-macOS-v1.0.2.zip)** (VST3 and AU, Apple silicon and Intel)
- **[Colossus 1.0.2 for Windows](https://github.com/iisben/Colossus/releases/latest/download/Colossus-Windows-v1.0.2.zip)** (VST3, 64-bit)
- **[Colossus 1.0.2 for Linux](https://github.com/iisben/Colossus/releases/latest/download/Colossus-Linux-v1.0.2.zip)** (VST3, x86_64)

All versions are on the [releases page](https://github.com/iisben/Colossus/releases). Unzip and copy the plug-in into
your plug-in folder, then rescan in your DAW:

| | VST3 | AU |
|---|---|---|
| macOS | `~/Library/Audio/Plug-Ins/VST3` | `~/Library/Audio/Plug-Ins/Components` |
| Windows | `C:\Program Files\Common Files\VST3` | |
| Linux | `~/.vst3` | |

On macOS the plug-in is not notarized yet, so Gatekeeper may refuse it the first time. If your DAW does not see it,
run this once in Terminal and rescan:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Colossus.vst3 ~/Library/Audio/Plug-Ins/Components/Colossus.component
```

![Colossus at SIZE 100](Screenshots/colossal.png)

## How it works

There are no knobs. The window is a building site. The black monument in the middle is **SIZE**: drag it up and the
sound grows with it, from untouched at 0, through a room, a hall and a cathedral, to colossal at 100. Six stone
pillars around it are the macros (Width, Depth, Weight, Density, Air, Motion), and everything else you see is a
meter: the rays behind the monument are the stereo field, the mountain range at its foot is the spectrum.

Under the ground lie nine modules in signal order. Each has its own page with every control, if you want to go
deeper than the macros: WEIGHT (sub and bass), THICKNESS (doubling, unison, octaves, saturation), LOUDNESS
(multiband and parallel compression), WIDTH, SPACE (reverb, plate, delay and convolution with nine spaces, four of
them recorded in real places), TIME (blur, freeze, grains, resonators), MOTION, IMPACT (hits and drops) and a
SAFETY stage that is always on.

106 presets come with it, sorted by what you put through them: pads, vocals, drums, bass, guitars, cinematic hits,
ambient, witch house, trailer, recorded spaces and utility. The [manual](MANUAL.md) explains every module and every
control.

![SIZE 40, the default](Screenshots/default.png)

## More pictures

The SPACE page, with the reverb, the delay and the convolution:

![The SPACE page](Screenshots/space.png)

The TIME page, where sounds get blurred, frozen and turned into grains:

![The TIME page](Screenshots/time.png)

The preset browser:

![The preset browser](Screenshots/presets.png)

## Build it yourself

You need CMake, Ninja and a C++20 compiler (Xcode on the Mac, Visual Studio 2022 on Windows, GCC or Clang on
Linux). JUCE is fetched automatically.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target Colossus_VST3
```

On the Mac, `scripts/build.sh` builds everything and `scripts/install.sh` puts it in your plug-in folders.
[docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) has the rest: the tests, the benchmark, the validation scripts and how
the code is laid out. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) explains how it all fits together, and
[docs/QUALITY.md](docs/QUALITY.md) shows what was measured.

## Credits

Made by iisben, Benerator Audio. Built with [JUCE](https://juce.com).

The four recorded spaces (Covered Slip, Yarn Store, Submarine, Shelter) are adapted from the
[Sonic Palimpsest Impulse Response Library](https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/),
© 2022 Sonic Palimpsest team, University of Kent, licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
The changes made to them are listed in `Assets/Spaces/LICENSE.txt`. The authors do not endorse this plug-in.
