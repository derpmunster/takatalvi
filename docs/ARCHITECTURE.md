# Architecture

Where things are and how they work together. Read it when you do not know which file to open. What the parts promise each other is in [CONTRACTS.md](CONTRACTS.md); it is not repeated here.

## Map

| Place | What |
| --- | --- |
| `core/include/tkt/` | Public interfaces: `Engine.h` the whole sound, `Models.h` every sound model by name, `Performance.h` strokes, `Pedals.h`, `Params.h`, `Processor.h` |
| `core/src/` | `Engine.cpp`, `EnginePlaying.cpp`, `Board.cpp` (pedal order, changed while it plays), `KindSwitch.h` (fade between amps or cabinets), `Hand.cpp` (notes to strings), `Params.cpp` and `PedalParams.cpp` (IDs), `Factory.cpp` (wires the models), the text formats |
| `core/src/strings/` | The strings as a bank of partials; `StringSpec.cpp` has the figures of each pickup and bass hand |
| `core/src/tone/` | Amps, cabinets, bass rigs, gate, master |
| `core/src/pedals/` | A file for each pedal, `Table.cpp` with names, knobs and defaults, `DriveTools.h` and `SpaceKit.h` shared |
| `core/src/machine/`, `core/src/play/` | The machine layer; riff player and riffs as MIDI |
| `plugins/` | The JUCE shell: `PluginProcessor`, `Boards`, `Presets`, `Riffs`, `Playing`, `Controllers`, `OwnCabinet`, `EngineKeeper.h` |
| `plugins/fl/` | The native FL Studio shell around the same `PluginProcessor` |
| `ui/` | The window: Play, Riffs, Mix, Pedals and Presets views. `Parts.h` is all it knows of the plugin |
| `content/` | Presets, riffs, bass lines, chords, licks, solos, patterns, compiled in by CMake. `.drums` files are for tools only |
| `tools/` | Renderer (`tools/render/`), measurements, checkers of riffs and presets, benches |
| `tests/`, `tests/fl/` | Unit tests; `tests/fl/StandInHost.cpp` is a stand-in FL Studio |
| `installer/` | The user's guide; the Windows installer with its test and pictures |
| `docs/looks/` | Sketches of looks that were not taken. History |

## Sound path

1. Keys, controllers, the mouse and FL's notes go to a `Hand`; riffs go from `RiffPlayer` to a `Hand` too. A hand makes strokes and releases.
2. `TakeHumaniser` gives each guitar take its own timing, force and picking place. With four takes there are four guitars, otherwise two; with one take the second plays unheard.
3. Each take: strings plus machine layer, pedals before the amp, gate, amp, cabinet.
4. The takes are summed in stereo; pedals after the amp work on the sum. Then the guitars' level.
5. The bass has its own strings, board and rig, and joins at the master.

The effect has one guitar chain without strings, machine and master. `plugins/CMakeLists.txt` chooses by `TKT_ENGINE_MODE`.

A cabinet is a parameter of one model: the engine makes one `GuitarCabinet` for each modeled cabinet and gives it its number once, in `Engine::prepare`.

## Threads

- **Audio thread:** `Engine::process`, notes, `setParam`, `setPedalParam`. Never waits, allocates or frees.
- **Any other thread:** `setBoard`, `setRiff`, `setOwnCabinet`, `prepare`, `collect`. They allocate; `EngineKeeper` lets one in at a time and calls `collect` from a timer after a change.
- **From one to the other:** `Handover.h`, a box with room for one. The last thing given wins. The audio thread marks what it is done with, and the other side frees it.
- **The window's hand** goes through `plugins/WindowHands.h`; what sounds comes back through `plugins/Playing.h`.

## Parameters on their way

`paramTable()` and `pedalParams()` become JUCE parameters in `plugins/PluginProcessor.cpp`. `PluginProcessor::passParameters` adds the macros and gives all of them to the engine before each block. The engine passes over what has not changed, makes a choice whole and turns a spare place into the default (`settled`).

## Saved state

An XML tree `takatalvi` with `format="1"`: every parameter by ID, `seed`, both boards as text, the riff's id, the root of the strum (`strum_root`), the macros as text with the preset's id and name, controllers, the own cabinet's audio. What an old project lacks gets its default. In FL Studio the same bytes stand behind `TKT1` and an int32 size.

- A board with a pedal that this version does not know is opened **empty**, not without that pedal.
- A preset file with an unknown ID or a choice out of range is refused as a whole, and does not show in the list.
- A project keeps its macros as text, so changing a factory preset later does not change projects made with it.

## Generated, never edited by hand

| File | Made by |
| --- | --- |
| `content/patterns/` | `tools/riffs/make_patterns.py` |
| The library's riffs, bass lines, beats and solos in `content/`; the first line of each names the script | `tools/riffs/make_library.py` |
| `installer/windows/pictures/` | `installer/windows/pictures.py`, from a picture that a `playview` test draws. Its header has the commands |
| `third_party/flsdk/` | `cmake/FLStudioSDK.cmake` fetches it. Ignored by git, never committed |

## Shared code

| With | What | State on 2026-12-31 |
| --- | --- | --- |
| Poljin, its folder `poljin/takatalvi/` | 46 files of `core/`, unedited, from commit `38f3e2b`: pedals, amps, cabinets, bass rigs, gate and the headers they include. Its script `poljin/tools/sync-takatalvi.sh` copies them; a test there compares hashes | Changed here since: `Models.h`, `Performance.h`, `StringInstrument.h` in `core/include/tkt/`, `core/src/tone/GuitarCabinet.cpp` (two more cabinets) and `core/src/pedals/Table.cpp` (names in US English). No pedal's and no amp's sound |
| Poljin, its own folders | Board, parts of the shell and the window, copied and then changed | Fixes are carried by hand, both ways |
| TapparSAW | Laws of the palm, the pickup and the scrape in `core/src/strings/ModelledStrings.cpp`, from its commit `238310f`; the idea of the clean bottom in `core/src/tone/DrivenBassRig.cpp` | Nothing has to stay the same. Its license notice stays in the file and in `LICENSE.txt` |
| TapparSAW, `installer/windows/` | `setup.iss`, `test.ps1`, and `screenshots.ps1` (pictures.ps1 there), copied on 2026-12-30 (D44) | Nine in ten longer lines of `setup.iss` are the same: look there after a fix here, and the other way round. NiilBongo has these files too |

To see what has changed in a file since Poljin's copy: `git diff 38f3e2b HEAD -- core/src/pedals core/src/tone core/include/tkt`.
