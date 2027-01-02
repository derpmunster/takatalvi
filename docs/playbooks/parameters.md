# Add a parameter or a list entry

Read this for everything a host can automate that is on no pedal ([pedals](pedals.md)) and is no amp or cabinet ([amps-and-cabinets](amps-and-cabinets.md)). To change a default or an ID that exists: [defaults-and-ids](defaults-and-ids.md).

Three memories hold a parameter: projects and presets by its **text ID** with the real value; FL Studio by its **number** in `plugins/fl/ParameterOrder.h`; every host's automation by a **fraction of its range**. Audio Unit hosts sort by the hint `since` (from the comment in `Params.h`; not tried in Logic).

## A parameter

Examples: `e7eab47` (`keys_play`), `41ce51a` (`guitar_touch`). The core steps and FL's list were tried in a copy on 2026-12-31.

1. [CONTRACTS](../CONTRACTS.md): its row, first.
2. `core/include/tkt/Params.h`: at the end of `ParamId`, before `Count`.
3. `core/src/Params.cpp`: a row at the end with ID, name, range, default, which plugin has it, and a `since` one higher than any before. **The default leaves the sound as it was.** Takatalvi FX gets nothing new: `effect` is false.
4. `Engine::applyParam` in `core/src/Engine.cpp`: what it does. The compiler warns while it is missing there. Continuous values are smoothed by whoever uses them.
5. `plugins/fl/ParameterOrder.h`: a **new list** joined at the very end of `kInstrumentOrder`. Never into a list that exists.
6. A control: `ui/MixView.cpp`, one of its groups. `views` test "the Mix view has every choice and knob" insists on it.
7. Should a preset leave it alone, because it belongs to the player? Then `staysAsItIs` in `plugins/Presets.cpp` (D33).
8. Tests: the list of IDs in `text` "parameter IDs are unique"; for a choice also the counts of choices in `text`, `plugin`, `views` and `testBasics`; one that shows what it does, and that at its default nothing changes.

It becomes a JUCE parameter by itself, is saved, and gets its default in older projects.

**Try the control in every path:** keys, riff, mouse, renderer (`--set`). `palm_depth` once did nothing to riffs, and the pick position nothing in the renderer.

## An entry in a list

**At the end, never in between.** Then projects and presets keep their meaning. Automation keeps it only if the list has spare places, and besides amps, cabinets and guitars none has (OPEN (Q1)). So until the first public release: write into `docs/DECISIONS.md` what moved, as D55 does. After it: ask the owner first, or put the new choice into a parameter of its own.

If spare places come to another list: `places` in its row, `max` one less than that, and D55's commit `f7ff6c7` with its tests as the example.

| List | Also to change |
| --- | --- |
| Pickup | for every guitar: `PickupKind` in `Models.h`; figures in `core/src/strings/StringSpec.h` and `.cpp`; the array in `core/src/strings/Models.cpp`; `max`, `steps` and name in `Params.cpp`; which guitar is drawn (`ui/InstrumentChoice.cpp`) and its words (`describe` in `ui/PlayView.cpp`). Loops to 3 in `tests/strings_tests.cpp` and `tools/bench/techniques.cpp`, which has the names too |
| Guitar | `GuitarModel` and `guitarKind()` in `Models.h`; a tuning in `Tuning.h`; three rows in `StringSpec.h` and `.cpp`, one for each pickup; `Engine::chooseGuitar`; the arrangement of riffs, if it has other strings (`core/src/play/SixStrings.cpp`); `plugins/Playing.cpp`, `plugins/Riffs.cpp`; a body (`ui/Instrument.cpp`). Name and `steps`, not the range |
| Bass hand | the same with `BassHand`; anything but the pick shows the finger bass |
| Bass amp | `BassRigKind`, `core/src/tone/Kinds.cpp`, `Factory.cpp`; equally late as the others |
| Takes | `Engine::applyLevels`, `Engine::setTakes`; here the numbers mean one, two, four |

New kinds of strings are as loud as the first, and change with the next stroke.

## A technique (`Articulation`)

Append to the enum in `core/include/tkt/Performance.h`: riffs, key switches and FL's note colors use the number. **There is no free key after Scrape:** keys 96 to 105 are the techniques in that order, 106 and 107 strum, and 108 is the kill switch (D65). 109 to 119 are kept free and do nothing. `core/src/Hand.cpp` has to be told another key, ignores keys and cuts other numbers down to Scrape (three places name it). FL's colors 11 to 16 are plain on purpose, to bend one string of a chord (D43), so a new color takes one of them away.

Then: its word in `core/src/RiffText.cpp`; the strings and the machine layer; `kTechniques` in `plugins/fl/PianoRoll.h`; `ui/TabStaff.cpp`; riffs as MIDI (`core/src/play/RiffMidi.cpp`); `tools/bench/techniques.cpp`; two tables in the guide.

**Check:** groups `text`, `engine`, `allocation`, `repeatability`, for strings also `strings`; [the default sound](sounds.md#prove-that-the-default-sound-is-unchanged); `plugin`, `views` and FL tests in CI.

## A complete answer or change also covers

- All three memories, and what an older version does with it: it ignores an unknown ID in a project, and refuses a preset file that has one.
- Macros: they turn knobs, never choices or switches.
- Controllers can be tied to it at once. A tie to a list without a range reaches to the last entry, so it chooses otherwise when the list grows.
- The guide, if a player should know it. The decision, if a number moved.
- The owner's yes for anything after the first public release that shifts automation.
