# Build, test, validate

Read this to build more than the core, to choose what to test, or when CI is red. The core's commands are in [CLAUDE.md](../../CLAUDE.md#build-and-test-without-juce-linux).

## What covers what

| Build | Covers | Not covered |
| --- | --- | --- |
| `-DTKT_BUILD_PLUGINS=OFF` | `core/`, `tools/`, the unit tests. No JUCE | parameters as a host sees them, saved projects, window, FL Studio |
| default on Linux | also the VST3, the app, their tests and the window's | the native FL Studio plugins |
| `-DTKT_BUILD_FL=ON` on Linux | also the FL Studio plugins in the stand-in host, without a window | FL's window |
| `tools/wine/run.sh /path/to/JUCE` | the Windows FL plugins with their window, under Wine | Microsoft's compiler, a real Windows |
| CI, both systems | everything above but Wine, `pluginval` at strictness 10, on the Mac `auval`, on Windows real installs | real FL Studio, Logic, ears |

The commands for the whole build, with the Linux packages it needs, are in [README.md](../../README.md). `-DFETCHCONTENT_SOURCE_DIR_JUCE=` takes a JUCE clone you have; CMake stops if it is not at the pinned commit. If you change anything in `plugins/` or `ui/` and cannot build it, say so in your report and let CI decide: a green core build says nothing about it.

## Tests

- `ctest --test-dir build -N` lists the groups. The core has `allocation`, `board`, `repeatability`, `engine`, `hand`, `text`, `measure`, `render`, `strings`, `tone`, `rates`, `pedals_a`, `pedals_b`, `machine`, `riffmidi`, `riffplayer` and `renderer_command`. With JUCE there are also `plugin_*`, `presets_*`, `ui_*`, `views_*` for both plugins, and `playview`; with FL Studio `fl_*`.
- One group: `build/tests/tkt_tests <group>`. `TKT_ONLY="words"` runs only tests whose name has these words. If nothing matches, the program fails, so a typo cannot pass.
- `TKT_PEDAL=napa build/tests/tkt_tests pedals_b` limits the tests that go through every pedal of that group to one.
- **Checks of cost depend on the machine.** `machine` test "it costs little" has a limit of 1.5 % of a core. If only a cost fails while other work runs, run that test alone before you look for a fault.
- **Strokes differ on purpose.** A test compares several of them, never one with one, and a limit is not raised to make it pass ([T9](../TRAPS.md#tests)).
- `TKT_UI_PICTURES=/tmp/looks build/tests/TakatalviUiTests playview` (also `ui`, `views`) leaves pictures of the window, for a person or you to look at.

## Add a test, or change a tool

- `TEST ("group", "what holds")` with `CHECK` and `CHECK_NEAR` from `tests/Test.h`; no framework. Put it into the file of its group. A new file or group goes into `tests/CMakeLists.txt`: **a group that is not in the list there is never run by `ctest` or CI.** The documents name tests by the beginning of their names, and `tools/check_docs.py` finds a name that has changed.
- Make sure once that it fails without your change.
- `tools/render/` is the renderer and the drum sounds, `tools/measure/` what it measures with. Tests and both checkers of presets and riffs use them, so keep options and JSON names. `renderer_command` tests the command line. The options are in its `--help` and in [CONTRACTS](../CONTRACTS.md), "Renderer".

## Before a push that touches headers

`python3 tools/mac_types.py` finds two kinds of fault that only a Mac has: `size_t` against `uint64_t`, and a header of ours with the name of a system one. It needs `clang++-18`, libc++ 18 and a configured `build/` folder; it looks at what that build compiles, so a core-only one leaves out `plugins/` and `ui/`. Without arguments it checks all of that, with parts of paths only these files. It writes nothing.

## CI

`.github/workflows/build.yml` runs for every push on every branch and for pull requests, without a filter for paths. `[skip ci]` in the commit message leaves it out. A new push to the same branch cancels the run before it.

- It expects exactly two bundles to validate on Windows and four on the Mac. So Takatalvi FX still has to build (D52), though it is not collected.
- Results: `takatalvi-windows-x64`, `takatalvi-windows-setup`, `takatalvi-macos-universal`.
- **Red or cancelled is not always a fault.** Often there was no Mac runner: Windows passed, and the Mac job never started. Read the job's annotation:

```sh
gh api repos/derpmunster/takatalvi/actions/runs --jq '.workflow_runs[:5][] | [.id, .head_branch, .conclusion, .display_title] | @tsv'
gh api repos/derpmunster/takatalvi/actions/runs/<id>/jobs --jq '.jobs[] | [.name, .conclusion] | @tsv'
```

"Re-run failed jobs" is then enough.

**Check:** the groups you ran, by name, and those you could not run.

## A complete answer or change also covers

- Both plugins: the effect is the same class with fewer parameters, and its tests run too.
- A warning in our own code: `-Wall -Wextra` and `/W4` are on for the core, the tools, the tests and the FL shell, not for `plugins/*.cpp` and `ui/`. In the core the compiler's note on a value that a `switch` leaves out shows where a new parameter or pedal is missing; in `ui/` do not count on it.
- Windows and Mac round otherwise, and compilers evaluate in another order: compare renders on one machine with one compiler.
- What only the real FL Studio shows: the README lists it.
