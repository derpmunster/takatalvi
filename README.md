# Takatalvi

A 9-string metal guitar plugin. In development: nothing has been released yet. Freeware, see `LICENSE.txt`.
The owner's projects are at https://eetusalin.fi. This file is for those who build it from source. Agents start with
`CLAUDE.md`, and what is done and open stands in `docs/STATUS.md`.

The effects version, Takatalvi FX, is no longer developed. It is built and tested, but not handed out.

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
| `-DTKT_BUILD_PLUGINS=OFF` | Sound engine, renderer and tests only. No JUCE, builds in a few minutes |

The plugins are in `build/plugins/*_artefacts/Release/`. Validate them with
[pluginval](https://github.com/Tracktion/pluginval) 1.0.4:

    xvfb-run -a pluginval --strictness-level 10 --validate build/plugins/Takatalvi_artefacts/Release/VST3/Takatalvi.vst3

## The native FL Studio version

On Windows and macOS the build also makes native FL Studio plugins, in `build/plugins/fl/Release/`. It fetches
Image-Line's SDK for them, which is not open source, into `third_party/flsdk/`, which git ignores.
`-DTKT_BUILD_FL=OFF` leaves them out. To try a build:

| System | Copy the folder `Takatalvi` to |
| --- | --- |
| Windows | `C:\Program Files\Image-Line\FL Studio <version>\Plugins\Fruity\Generators\` |
| macOS | `FL Studio <version>.app/Contents/Resources/FL/Plugins/Fruity/Generators/` |

Close FL Studio first. Then choose Options > Manage plugins > Find installed plugins in it. macOS may refuse
to let anything change FL Studio (System Settings > Privacy & Security > App Management). In the piano roll, slide notes slide the string, Mod X is the
palm (left opens, right mutes) and Mod Y is the picking position (left is the bridge, right is the neck).

They are tested in a stand-in FL Studio, `tests/fl/StandInHost.cpp`: open, play, slide, per-note controls,
automation, save, reopen and close, and the same notes against the VST3. On Linux, `-DTKT_BUILD_FL=ON` runs all of
that except the window, and `tools/wine/run.sh` runs the Windows version with its window under Wine. What only the
real FL Studio can show: how its own window fits itself around ours, its menu on our controls, and how loud
the plugin is beside the VST3 at the channel's usual volume.

## Where things are

| Path | Holds |
| --- | --- |
| `core/include/tkt/` | The interfaces of `docs/CONTRACTS.md` |
| `core/include/tkt/Models.h` | Every sound model by name. `core/src/Factory.cpp` wires them into the engine |
| `core/src/Params.cpp` | Parameter IDs, which are permanent |
| `plugins/` | The JUCE shells, and the permanent plugin codes in `CMakeLists.txt` |
| `plugins/fl/` | The native FL Studio shell, and the permanent numbers of the parameters there |
| `tools/measure/`, `tools/render/` | The measurements and the renderer. `takatalvi-render --help` lists the options. The drum sounds are here and never ship |
| `tests/` | What CI runs |
