# Athanor

Athanor is an automatic audio chain for voice and mixed material that is operated with two controls. Solve removes what does not belong in the signal. Coagula binds what remains into a level, dense, finished sound. Behind the two knobs the chain measures the material it is given and derives its own thresholds, so the same setting behaves consistently on quiet and hot recordings. A Vessel switch chooses between Voice and Mix tuning.

## The chain

The processing follows the seven classical operations of the alchemical work. Calcinatio is an automatic gate: its threshold sits a fixed margin above the noise floor, found as the minimum of the short-term level over a sliding set of one-second windows (minimum statistics), and it is raised by exactly the gain that the later leveller adds so that noise is not boosted along with the signal. Solutio is a masking-referenced resonance dissolver. In overlapping 1024-point frames each bin is compared with its local floor, taken from the surrounding bins without its own window mainlobe, and with the masking exerted by the rest of the spectrum, computed by spreading half-Bark band energy with Schroeder's asymmetric spreading function and an offset set by spectral flatness. Only the excess over both is pulled back, so resonances and harshness that nothing hides are reduced while peaks that a louder neighbour masks are left alone. Separatio and Conjunctio are a compressor whose threshold follows the programme's own K-weighted loudness and a slow leveller that steers the material toward a fixed target loudness. The compressor's release is a cascade of five smoothers, each a factor of phi squared slower than the last in both attack and release, so a brief peak recovers in about 0.2 s while sustained loudness recovers over about 0.85 s. Fermentatio is a harmonic stage whose shaper, y = (tanh(dx + b) - tanh(b)) / (d sech^2(b)), takes its bias b from the signal's own envelope, producing even harmonics in proportion to playing level with exactly unity small-signal gain. Distillatio is a high shelf that lifts the top octave in proportion to how quiet it is, and Coagulatio is a look-ahead limiter at -1 dB.

Solve controls the first two operations and Coagula the remaining five. Every operation is exactly transparent at zero. The chain reports its latency (1244 samples at any sample rate: 1023 from the dissolver and 221 from the limiter at 44.1 kHz) to the host.

## Interface

The faceplate is a brushed graphite panel with machined brass hardware. The dial shows the output spectrum as radial lines mirrored left and right, with a frequency scale engraved on its ring; the portion of each line that Solutio removed is drawn as a teal tip beyond it. A jewel lamp on the bezel for each operation lights with the activity of its stage. All artwork is SVG embedded in the plugin; lighting, shadows and the brushed grain are drawn at run time.

## Build

Requirements: CMake 3.22+ and a C++20 compiler. JUCE is fetched through `FetchContent`.

```bash
cmake -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build --target Athanor_VST3 --target Athanor_AU -j 8
```

Pass `-DFETCHCONTENT_SOURCE_DIR_JUCE=<path>` to use an existing JUCE checkout. For distributable macOS builds run `scripts/package_macos.sh` and then `scripts/build_installer.sh`. The Windows VST3 and installer are built by `.github/workflows/windows-release.yml`.

## Testing

`Athanor_Tests` pushes synthetic audio through each stage and the whole chain. It checks that both macros at zero leave the audio unchanged apart from the reported latency, that an isolated resonance is reduced while surrounding noise is not, that a probe shielded by a louder neighbour is reduced far less than the same probe alone, that the gate lowers the floor between phrases without touching the phrases, that the cascade recovers faster from a blip than from sustained loudness, that the leveller narrows the gap between a quiet and a loud passage, that the harmonic stage adds even and odd harmonics with unity small-signal gain and no DC, that quiet high frequencies are lifted and loud ones are not, and that the full chain is finite, respects the ceiling, and gives identical output for any block size.

```bash
cmake --build build --target Athanor_Tests
./build/Athanor_Tests_artefacts/Release/Athanor_Tests
```

## License

Athanor's own source is released under the [MIT license](LICENSE). It links against [JUCE](https://juce.com/), used here under its AGPLv3 terms, so the complete corresponding source of any distributed build must remain available.
