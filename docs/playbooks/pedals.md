# Add a pedal, or a knob or mode of one

Read this for the 14 pedal types. Each exists twice, so a new type brings two pedals and two sets of parameters. The core steps for a type were tried in a copy on 2026-12-31, and so was the list for FL Studio; the window's steps are read from the code. Nobody has added a type since the first 14.

What a pedal has to promise is in `core/include/tkt/Pedals.h` (`makePedal`) and in [CONTRACTS](../CONTRACTS.md), "Pedals and boards": latency 0, within 1 dB at its defaults, no inverted polarity, `copyStateFrom`.

## A new type

1. `core/include/tkt/Pedals.h`: `PedalType` before `Count`, and its `make...()`. At most six knobs (`kMaxKnobs`) and three modes (`kMaxModes`).
2. `core/src/pedals/`: a file of its own. Copy the nearest: `Napa.cpp` is the shortest with `Knobs` from `SpaceKit.h`; gates and drives use `DrivePedal` from `DriveTools.h`. Full-size buffers in `prepare`; no pointer into the object itself, so that `copyStateFrom` stays one line.
3. `core/src/pedals/Table.cpp`: a row at the end, in the order of the enum, because `pedalInfo` looks up by number; and the `case` in `makePedal`. The ID is lower case and lasts for good; parameters are named `ped_<id>_<copy>_<knob>`.
4. `plugins/fl/ParameterOrder.h`: **one more list** with all parameters of both copies, joined at the very end of `kInstrumentOrder` and of `kEffectOrder`. In `kPedals` it would move everything behind it.
5. If it goes on sounding after the input stops: `hasTail` in `core/src/Board.cpp` (otherwise a reorder cuts it off) and `Boards::play` in `plugins/Boards.cpp` (the tail that the host is told). If it belongs behind the amp, tail or not: `usualPlace` in `ui/PedalsView.cpp`, where it lands when it is added from the shelf without dragging.
6. `ui/PedalArt.cpp`: its picture and `case`, and its color in `caseColour`; a `static_assert` counts the colors. The shelf makes the cards narrower by itself: look at a picture.
7. After the first public release also a higher version hint for the Audio Unit: `createParameter` in `plugins/PluginProcessor.cpp` gives all pedals 2, and `PedalParam` has no field for another yet.

### Tests that have to follow

| Test | What |
| --- | --- |
| `kMine` in `tests/pedals_a_tests.cpp` or `mine` in `tests/pedals_b_tests.cpp` | **Without it no test looks at the new pedal's level, clicks, or sound at other rates.** Add tests of what it is meant to do |
| `text` "the IDs of the pedals: 180" | the count, and place 90 for the second copies |
| `ui` "every pedal has its knobs" | goes through the types in sevens: with 15 it asks for types that do not exist |
| `testBasics` in `tests/fl/StandInHost.cpp` | counts 44 switches: two more, or four if there is a mode |
| `names` in `tests/fl/StandInHost.cpp` | the pedals that random boards take |
| lists in `tools/pedals_a/bench.cpp` or `tools/pedals_b/bench.cpp` | for measuring |

`board` test "every real pedal can be made the twin" takes it up by itself.

## One more knob or mode

- **A knob:** the row's `knobs` and `numKnobs`, the pedal's own enum, and a new list at the end of `ParameterOrder.h`. The mode's number inside the pedal is the number of knobs, so it moves up by one. The list goes into both orders, `kInstrumentOrder` and `kEffectOrder`: the table is shared, so the frozen Takatalvi FX gets the knob too. **How the pedal counts them:** those on `Knobs` (`SpaceKit.h`) read the table; those on `DrivePedal<knobs, modes>` (`DriveTools.h`: Routa, Paine, Isku, Pakkanen, Ahjo, Halla, Railo) have both numbers in the template's arguments, and with the old ones a new knob is taken for the mode or does nothing. **In the pedal's `tune`** most filters are worked out only if `turned (...)` names a knob that moved: add the new one to each condition it acts on, for a `DrivePedal` also to the one before `mark()`, or it does nothing until another knob moves. The new knob's default leaves the pedal's sound as it was. The counts in `text` "the IDs of the pedals" go up; step 7 holds too.
- **A first mode** for a pedal without a switch: also a new parameter, so the same list.
- **One more mode** at a switch that exists is no new parameter, but moves automation: a host stores the mode as a fraction of the list, and these lists have no spare places (OPEN (Q1)). Add it at the end; write the move into `docs/DECISIONS.md`. A fourth needs `kMaxModes`, and a `DrivePedal` its second number.

**Check:** core groups `text`, `board`, `allocation` and the pedal's own; [the default sound is unchanged](sounds.md#prove-that-the-default-sound-is-unchanged); real strokes behind the cabinet, not only steady tones ([T1](../TRAPS.md#sound)); `plugin`, `ui` and FL tests in CI.

## A complete answer or change also covers

- Both boards and both plugins. The pedal lists are shared, so a new pedal would reach the frozen Takatalvi FX as well: say so in your report.
- Before and after the amp, mono and stereo, all sample rates, several tempos if it keeps time.
- Older versions open a project with the new pedal on its board with that board **empty**, and refuse a preset with it.
- Load: `tools/pedals_a/run.sh cpu` or `tools/pedals_b/run.sh cpu`.
- "14 types" and "28 pedals" in `docs/CONTRACTS.md` and comments; the guide; a preset that uses it; the ledger; the owner's ears.
- Poljin has the same pedals with the same IDs and first modes. A fix to one concerns it.
