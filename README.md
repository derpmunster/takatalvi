# Takatalvi

A 9-string metal guitar plugin, and the same pedals and amps as an effect. Start with
`docs/STATUS.md`. In development: nothing has been released yet. Freeware, see `LICENSE.txt`.

## Build and run

Needs CMake 3.24, a C++20 compiler and, for the plugins on Linux, JUCE's packages:

    apt-get install libasound2-dev libjack-jackd2-dev ladspa-sdk libfreetype-dev libfontconfig1-dev \
      libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev \
      libxrender-dev libglu1-mesa-dev mesa-common-dev ninja-build xvfb

Then:

    cmake -G Ninja -B build
    cmake --build build -j3 && ctest --test-dir build --output-on-failure
    build/tools/takatalvi-render --riff tests/data/neutral.riff --out out.wav --json out.json

A listening package (the riff alone, with bass, and with drums, equally loud):

    build/tools/takatalvi-render --riff R.riff --bass B.riff --drums simple --package out/

| Option | Use |
| --- | --- |
| `-DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE` | A JUCE clone you already have, at the pinned commit |
| `-DTKT_BUILD_PLUGINS=OFF` | Sound engine, renderer and tests only. No JUCE, builds in seconds |

The plugins are in `build/plugins/*_artefacts/Release/`. Validate them with
[pluginval](https://github.com/Tracktion/pluginval) 1.0.4:

    xvfb-run -a pluginval --strictness-level 10 --validate build/plugins/Takatalvi_artefacts/Release/VST3/Takatalvi.vst3

## Where things are

| Path | Holds |
| --- | --- |
| `core/include/tkt/` | The interfaces of `docs/CONTRACTS.md` |
| `core/include/tkt/Models.h` | Every sound model by name. `core/src/Factory.cpp` wires them into the engine |
| `core/src/Params.cpp` | Parameter IDs, which are permanent |
| `plugins/` | The JUCE shells, and the permanent plugin codes in `CMakeLists.txt` |
| `tools/measure/`, `tools/render/` | The measurements and the renderer. `takatalvi-render --help` lists the options. The drum sounds are here and never ship |
| `tests/` | What CI runs |
