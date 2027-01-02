# Takatalvi

Modeled nine-string and six-string metal guitars with basses, pedals, amps, cabinets, a machine layer and a riff player. VST3, standalone app and native FL Studio plugin for Windows and Mac, Audio Unit on Mac. C++20, JUCE 9.0.7, CMake 3.24. Every sound is computed: no recordings ship. Freeware, **in development, never released**.

**Takatalvi FX**, the same pedals and amps as an effect, is built from the same class (`plugins/PluginProcessor.h`). It is frozen: built and tested, never extended, not handed out ([D52, D53, D57](docs/DECISIONS.md)). Poljin replaces it.

The owner is GitHub `derpmunster`. What is done, what is open and which branch is current: [docs/STATUS.md](docs/STATUS.md). The owner has the brief; it stays out of this public repository.

## Read this for that task

| Task | Read |
| --- | --- |
| Find your way: parts, sound path, threads, saved state, generated files | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) |
| Change what one part promises another | [docs/CONTRACTS.md](docs/CONTRACTS.md), the section of that part |
| Build, test, add a test, validate, read a red CI run | [docs/playbooks/build-and-test.md](docs/playbooks/build-and-test.md) |
| Add an amp or a cabinet | [docs/playbooks/amps-and-cabinets.md](docs/playbooks/amps-and-cabinets.md) |
| Add a pedal, or a knob or mode of one | [docs/playbooks/pedals.md](docs/playbooks/pedals.md) |
| Add a parameter, a pickup, a bass hand, a technique or another list entry | [docs/playbooks/parameters.md](docs/playbooks/parameters.md) |
| Change a default, rename an ID | [docs/playbooks/defaults-and-ids.md](docs/playbooks/defaults-and-ids.md) |
| Add or change a preset | [docs/playbooks/presets.md](docs/playbooks/presets.md) |
| Add a riff, lick, solo or pattern; change the riff format | [docs/playbooks/riffs.md](docs/playbooks/riffs.md) |
| Change the window: a control, a view, the look | [docs/playbooks/window.md](docs/playbooks/window.md) |
| Change the shells: saved projects, MIDI, FL Studio, pins, installer, what CI packs | [docs/playbooks/shells.md](docs/playbooks/shells.md) |
| Change how something sounds; prove that nothing changed; measure load | [docs/playbooks/sounds.md](docs/playbooks/sounds.md) |
| Hand out a test build, prepare a release | [docs/playbooks/release.md](docs/playbooks/release.md) |
| Something is wrong | [docs/TRAPS.md](docs/TRAPS.md), by symptom |
| Why is it like this? Before you undo a choice | [docs/DECISIONS.md](docs/DECISIONS.md) |
| The owner's verdicts and earlier measurements | [docs/LEDGER.md](docs/LEDGER.md), by its index |

## Rules that must hold

**A request against one of these rules,** the owner's too: say what would be lost, offer a safe way, and go on only after a second yes. (Owner, 2026-12-31.)

Until the first public release, the IDs, numbers and order in rules 1 to 3 may still move if there is a good reason, and **every move is written in `docs/DECISIONS.md`** with what it does to projects from test builds; from that release on they are frozen (owner, 2026-12-31, D58). "No test" means that only you can catch the mistake.

1. **Text IDs of parameters, knobs and pedals are never changed or reused.** Projects, presets and controller files name them, also with old spelling (`ped_revontuli_1_colour`). Guards: `text` test "parameter IDs are unique", `plugin` test "every parameter has its permanent number".
2. **FL Studio knows a parameter by its place in `plugins/fl/ParameterOrder.h`.** New ones go into a new list, joined at the very end, never into an existing list. Guard: the same `plugin` test finds a missing or renamed one, but checks the place of 13 only: a swap elsewhere passes.
3. **Lists of choices: never insert or reorder.** Presets store the number. Hosts store a fraction of the list, so growing a list moves automation, unless it has spare places. Only `amp_model`, `cab_model` and `guitar_model` have them (16, D55, D67). "Own" stays cabinet 5. Guard for these three: `text` test "amps, cabinets and guitars have 16 places". No test for other lists.
4. **Defaults are part of the sound.** Presets, the users' own too, leave out what is at its default. Each parameter's default freezes at the release.
5. **A new feature leaves the default sound the same, sample for sample.** The owner approved it as the base. No test holds a reference: [prove it by hand](docs/playbooks/sounds.md#prove-that-the-default-sound-is-unchanged).
6. **Audio thread: no allocation, lock, exception or file.** `setBoard`, `setRiff`, `setOwnCabinet`, `prepare` and `collect` of the engine allocate and go through `plugins/EngineKeeper.h`. Guards: the groups `allocation`, `board`, `machine`, both pedal groups, and the stand-in FL Studio.
7. **Same seed and input, same bytes, at any block size.** Randomness only from `tkt::Rng`; no fast-math. Guards: `repeatability`, `engine` test "the whole instrument gives the same bytes".
8. **Pedals have latency 0. All amps are equally late, and so are both bass rigs,** so the host's figure never changes. Guards: `tone` test "latency is what is reported", `board` test "no order changes the latency".
9. **Macros add on the way to the engine and never move a parameter** (D32). A preset leaves `input_gain`, `strum_mode`, `guitar_kill`, riff, controllers and own cabinet alone (D33). Guard: the `presets` tests.
10. **Identity:** codes `Tkta`, `Tkgt`, `Tkfx`, bundle IDs `audio.takatalvi.*`, state tag `takatalvi`, FL mark `TKT1`, installer `AppId`. Hosts and Windows know the plugin by them. Guards: CI's `auval` names the codes, and `plugin` test "a project saved before new parameters existed" the state tag. No test for the rest.
11. **`core/` has no JUCE and no platform headers.** Tests stay fast, and Poljin uses these files. Guard: the build with `-DTKT_BUILD_PLUGINS=OFF`.
12. **Lightning: at most three large bolts a second, never a whole-area flash** (D36). Flashes make some people ill. Guard: `playview` test "lightning follows the strokes".
13. **Public repository:** no secrets, private links or personal details, and no names of artists or games: only the brief has them (D20). `third_party/flsdk/` is fetched, never committed. Recordings are measured, never committed. No test.
14. **Users read US English** (D56) and are sent to https://eetusalin.fi, not to GitHub (D59). Guard: `text` test "names and hints are in US English", for parameters and pedals only.
15. **Nothing is released without the owner's yes, and only the owner's ears approve a sound.** Copy the owner's words exactly into the ledger.

## Build and test without JUCE (Linux)

```sh
cmake -G Ninja -S . -B build -DTKT_BUILD_PLUGINS=OFF     # a second
cmake --build build -j2                                  # about 3 minutes
ctest --test-dir build --output-on-failure               # about 17 minutes one after the other, less with -j2; all pass
build/tests/tkt_tests text                               # one group, here under a second
TKT_ONLY="twin" build/tests/tkt_tests board              # only tests whose name has these words
```

If only a test of cost fails (`machine` "it costs little"), the computer was busy: run it alone. This covers all sound, texts and riffs, but nothing in `plugins/` and `ui/`. For those: [build-and-test](docs/playbooks/build-and-test.md). Every push builds and tests both systems, unless the commit message has `[skip ci]`; use it for documentation only.

## Update with your change, in the same commit

| Change | Document |
| --- | --- |
| An interface between parts, a parameter | `docs/CONTRACTS.md`, before the code |
| Something decided, or a number or order that moved | `docs/DECISIONS.md` |
| A sound: what moved, before, after, kept or dropped, the owner's words | `docs/LEDGER.md` |
| What a user notices | `installer/guide.html` |
| A dependency or a recording used for measuring | `docs/LICENSES.md` |
| A mistake that cost time | `docs/TRAPS.md` |
| Something finished, opened or answered | `docs/STATUS.md` |

Then run `python3 tools/check_docs.py`.

## Relatives

Code is shared by copying, and fixes are carried over by hand (owner, 2026-12-31, D60). Name in your report to the owner what a fix here may concern there. Work in the other repository only if your task says so.

- **Poljin** (repository `derpmunster/afax`, folder `poljin/`) took 46 files of `core/`, unedited: all pedals, amps, cabinets and what they include. Its 1.0.0 froze that copy. Its first modes sound the same as ours.
- **TapparSAW**: laws of the string model came from it, and have gone their own way. The Windows installer did too and is still nearly the same: a fix to one may fit the other.

Details: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md#shared-code).
