# Change the shells, the installer or what is packed

Read this for `plugins/`, `installer/`, the workflow and what is fetched. Read from the code on 2026-12-31; only CI can build all of it.

## Something new in a saved project

A sound or playing control is a [parameter](parameters.md) and is saved by itself. Anything else:

1. The class that owns it (`Boards`, `Presets`, `Riffs`, `Playing`, `OwnCabinet`, `Controllers`) writes a property of its own in `save` and reads it in `load`; both are called in `plugins/PluginProcessor.cpp`. A name is for good after the release.
2. No value now: **remove** the property ([T16](../TRAPS.md#parameters-and-saved-projects)).
3. `load` of a project without it gives what was there before the feature. `format` is written as 1 and never read, so nothing stops an old version from opening a new project: it ignores what it does not know, but keeps and saves it.
4. When a hand changes it: `tellHost`, or the host does not ask to save.
5. FL Studio saves the same bytes, at most 16 MB; larger state is written but not opened again.

**Check:** `plugin` tests "a project saved before new parameters existed" and "saved state brings back"; "saving" in the stand-in FL Studio.

## MIDI and controllers

`PluginProcessor::handleMidi` reads raw bytes, because a `juce::MidiMessage` may allocate. `PluginProcessor::play` says what an untied controller does; a tied one is taken out before. FL Studio's notes do not come this way but through `plugins/fl/Voices.h`, and `MIDIIn` of `plugins/fl/FLStudioPlugin.cpp` lets only controllers and pressure through. So a new message is tried in both. Every new role is in CONTRACTS, "Playing by hand".

## FL Studio

- `plugins/fl/FLStudioPlugin.cpp` answers FL, `Voices.h` its notes, `PianoRoll.h` the button and the colors. FL calls from several threads: `ProcessParam` and `MIDIIn` write atomic values only.
- The stand-in reaches the plugin's inside with messages `0x544b5401` to `06`, written in both `FLStudioPlugin.cpp` and `tests/fl/StandInHost.cpp`.
- What the stand-in cannot show is in [README](../../README.md#the-native-fl-studio-version). It believes about FL what we believe ([T7](../TRAPS.md#fl-studio)), so the owner tries it.

## A new source file, a pin

- In `plugins/`: the list in `plugins/CMakeLists.txt`. In `core/src/` itself: `core/CMakeLists.txt`; its subfolders are found.
- JUCE: `TKT_JUCE_COMMIT` in `CMakeLists.txt`. pluginval: version and two hashes in the workflow. FL's SDK: address and hash in `cmake/FLStudioSDK.cmake`. Then D12's successor, `docs/LICENSES.md`, README, `CLAUDE.md`, for JUCE also `LICENSE.txt`. `tools/wine/run.sh` patches JUCE's files by text and may need new patches; delete its cache `~/.cache/takatalvi-wine`.

## The installer and the packages

- What ships is decided in the workflow's step "Collect the plugins"; the installer is made from that folder. `installer/windows/setup.iss` takes single files from its top along by itself, but a new folder needs a line of its own. `test.ps1` compares what was installed with it, byte by byte.
- What the installer promises: CONTRACTS, "The Windows installer". `AppId` never changes. It closes no program and removes only what it installed.
- `test.ps1` and `screenshots.ps1` install for real and refuse to run anywhere but on GitHub. So try a change on a branch of its own.
- The Mac gets a zip made with `ditto`, since a plain upload loses the permissions. CI checks that each binary has both processors and starts at macOS 11.

**Check:** both CI jobs green, and the pictures of the installer's pages, which are in the log as Base64 text, of the Windows job.

## A complete answer or change also covers

- Both plugins, mono and stereo, and hosts that call from any thread: `plugins/EngineKeeper.h`.
- TapparSAW's installer, which is nearly the same, and Poljin's shell.
- The guide says what was installed and where.
