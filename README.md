# Athanor

Athanor is a VST3 and Audio Unit effect that cleans up, levels and finishes a vocal or a mix with two main knobs. Solve removes what does not belong in the signal: noise between phrases, resonances, and moments of boom, boxiness or harshness. Coagula binds what remains into a level, dense, finished sound. The chain measures the material it is given and sets its own thresholds, so there are none to adjust.

## Download

| System | File |
| --- | --- |
| Windows 64-bit, installer | [Athanor-windows-setup.exe](https://github.com/Latticeworks1/Athanor/releases/latest/download/Athanor-windows-setup.exe) |
| Windows 64-bit, zip | [Athanor-windows.zip](https://github.com/Latticeworks1/Athanor/releases/latest/download/Athanor-windows.zip) |
| macOS 11 or later, Apple silicon and Intel | [Athanor-macOS.zip](https://github.com/Latticeworks1/Athanor/releases/latest/download/Athanor-macOS.zip) |

## Install

On Windows, run the installer, which places the VST3 in the shared plugin folder. The installer is not code signed, so SmartScreen may show a warning; choose More info and then Run anyway. To install from the zip, extract all of it, right-click `Install-Athanor.bat` and choose Run as administrator.

On macOS, extract the zip and copy `Athanor.vst3` to `~/Library/Audio/Plug-Ins/VST3` and `Athanor.component` to `~/Library/Audio/Plug-Ins/Components`. Logic Pro and GarageBand use the component. The plugins are not notarized by Apple, so macOS blocks a downloaded copy until its quarantine mark is removed in Terminal:

```bash
xattr -cr ~/Library/Audio/Plug-Ins/VST3/Athanor.vst3 ~/Library/Audio/Plug-Ins/Components/Athanor.component
```

Then rescan plugins in the audio workstation.

## Controls

| Control | Default | Effect |
| --- | --- | --- |
| Solve | 30% | Gate, resonance removal and dynamic EQ |
| Coagula | 30% | Compression, levelling, warmth and air |
| Grit | 0% | Soft clipping, matched in loudness and applied relative to the level of the signal |
| Space | 0% | Echo and reverb that drop under the voice and rise in the gaps, with the echo at a dotted eighth of the host tempo |
| Vessel | Voice | Voice uses the gate and treats sibilance more firmly; Mix turns both off |

Each control has no effect at zero. The output limiter is always active and holds peaks at -1 dBFS.

Athanor delays the signal by about 29 ms at 44.1 kHz, which the host compensates for during playback. The delay is audible when monitoring a live voice through the plugin.

## Signal chain

The stages take their names from the seven classical operations of alchemy, and run in the order given here.

Calcinatio is the gate. Its threshold sits a fixed margin above the noise floor, which is estimated as the minimum short-term level over a sliding set of one-second windows. The threshold is raised by the gain that the later leveller adds, so that noise is not lifted along with the voice.

Solutio removes resonances. In overlapping 1024-point frames, each frequency bin is compared with the floor around it and with the masking exerted by the rest of the spectrum, computed with Schroeder's spreading function over half-Bark bands. Only the excess over both is reduced, so peaks that a louder neighbour hides are left alone. A dynamic EQ follows, with bands at 160, 450 and 3500 Hz. Each band compares its energy with the rest of the signal and cuts only when that balance rises above its own running average, so a steady tone colour is preserved.

Separatio and Conjunctio are a compressor, whose threshold follows the K-weighted loudness of the programme, and a slow leveller that steers toward a target loudness. The compressor recovers through a cascade of five smoothers, so it releases quickly after a brief peak and slowly after sustained loudness.

Fermentatio adds harmonics with an asymmetric tanh shaper whose bias follows the envelope of the signal. Even harmonics therefore grow with playing level, while small signals pass at unity gain. The shaper runs at twice the sample rate to limit aliasing, and Grit acts in the same stage.

Distillatio is a high shelf that lifts the top octave in proportion to how quiet it is. Space is added after it, and Coagulatio, a look-ahead limiter, ends the chain.

The time constants, margins and target levels are conventional values and have not been tuned by listening tests.

## Interface

The dial shows the output spectrum as radial lines mirrored left and right, with a frequency scale engraved on its ring. The part of each line that Solutio removed is drawn as a teal tip. A lamp on the bezel for each operation lights with the activity of its stage.

## Build from source

Building requires CMake 3.22 or later and a C++20 compiler. CMake fetches JUCE 8.0.4.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j 8
```

The tests push synthetic audio through each stage and through the whole chain, and check the output against the behaviour described above, including transparency at zero, the limiter ceiling, block-size independence and recovery from invalid samples. After a build on macOS, they run with:

```bash
"./build/Athanor_Tests_artefacts/Release/Athanor Tests"
```

`scripts/package_macos.sh` produces the universal macOS zip and replaces the contents of `dist`. The Windows zip and installer are built and tested by `.github/workflows/windows-release.yml`.

## License

Athanor's own source is released under the [MIT license](LICENSE). It links against [JUCE](https://juce.com/), which is used here under the AGPLv3, so distributed builds are subject to that licence and their complete source must remain available.
