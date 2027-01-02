# Add an amp or a cabinet

Both lists have 16 places in a host, so a new one moves no automation (D55). It takes the **first spare place, after all that are there**. The steps were tried in a copy on 2026-12-31 with a trial amp and a trial cabinet: all older ones and the default riff kept every sample.

Whether a new amp or cabinet is wanted is the owner's to say; one that nobody asked for is only a proposal.

## An amp (next number: 4)

1. `core/include/tkt/Models.h`: append to `AmpKind`.
2. `core/src/tone/`: a file like `CrunchAmp.cpp`, a class for the `Rig` template (`core/src/tone/Rig.h`). `core/src/tone/Kinds.h` declares its function, `core/src/tone/Kinds.cpp` has its `case`.
3. `core/src/Factory.cpp`: append it to the list of kinds in `guitarChain`. Without this the choice plays Clean, because a number without a model gets the first.
4. `core/src/Params.cpp`, row `amp_model`: the name at the end of the names, `steps` one up. **Not** the range, not `kChoicePlaces`.
5. What it has to promise: six knobs with the industrial amp's numbers (drive, low, mid, high, tight, level); the same latency as the others; `hurry` for every follower of the level, or it is too loud when chosen under a ringing note; as loud as the others on a riff.
6. The renderer's false-tone test (`tools/render/main.cpp`, `--alias-test`) and `tools/tone/bench.cpp` have lists of their own.

## A cabinet (next number: 6)

**The naive way changes old sounds.** A row in the table, a name and `steps` compile, but then Boxy sounds like Old four, Old four like Fifteens, Fifteens like the new one, and the new one like Closed four (measured). The reason: the box is chosen by a fraction of the table's length, and the engine counts modeled cabinets as "all up to Own". So:

1. `core/src/tone/GuitarCabinet.cpp`: a row at the end of `kBoxes`, and the array's size. The row's place is 5, while its number for the user is 6, since 5 is Own.
2. `core/include/tkt/Params.h`: `kMaxChoices` from 6 to 7, or the names do not fit (the compiler says so). `kOwnCabinet` stays 5.
3. `core/src/Factory.cpp`: as many `makeGuitarCabinet()` as there are rows, no longer `kOwnCabinet`.
4. `core/src/Engine.cpp`, `Engine::prepare`: divide by the number of cabinets less one (`cabinets.size() - 1`), no longer by `kOwnCabinet - 1`.
5. `core/src/Engine.cpp`, `Engine::chooseKinds`: from the user's number to the model's: below Own the same, Own is 0 (closed four stands in while no recording is loaded), above Own one less.
6. `core/src/Params.cpp`, row `cab_model`: the name after "Own", `steps` one up.
7. `Models.h`: the comment at `makeGuitarCabinet` lists the models.

## Tests that have to follow

| Test | What |
| --- | --- |
| `text` "amps, cabinets and guitars have 16 places" | the list of names |
| `text` "choices in a preset are whole numbers" | uses amp 4 as a wrong value, and its message |
| `tone` "the cabinets differ in sound", "another cabinet model while the riff plays", "an impulse cabinet is as loud" | choose models by quarters: with six rows they take fifths. **The last two can pass when forgotten**, and then leave out Boxy |
| `tone`, `kRigs`, `kAmps`, `everything()` and the lists of cases | a new amp is tested only if it is in them: **forgotten, they pass** |
| `engine` "an amp that is chosen under a ringing note" | `kAmps` is 4: **forgotten, it passes**, and nobody has tried the new amp's `hurry` |
| `views` "a choice: a click, the keys, reset" | counts six cabinets, and expects End to reach Own |
| `views` "a control is dim if it changes nothing now" | loops over four amps |
| `testBasics` in `tests/fl/StandInHost.cpp` | expects amp place 4 to be "Spare 5" |

`engine` test "a spare place of the amps and cabinets" follows by itself.

**Check:** core groups `text`, `tone`, `rates`, `engine`, `allocation`; [the default sound is unchanged](sounds.md#prove-that-the-default-sound-is-unchanged), also with `--set 0 cab_model 1` to `4` and `--set 0 amp_model 0` to `2`, each against the build before; plugin, views and FL tests in CI.

## A complete answer or change also covers

- Both plugins: the parameters are in Takatalvi FX too, and stay the same there because it is one engine. Nothing extra is made for it.
- Own cabinet: chosen with and without a recording, and removed again.
- Controllers: a tie without a range goes to the last real choice, so after a new amp the same turn chooses other ones.
- Older versions: a preset with the new number is refused there, and a project plays the default amp or cabinet.
- Cost: every amp exists once for each take, but only the one that is heard runs. The `tone` tests hold an amp under 1.2 times the industrial one.
- A preset that shows it ([presets](presets.md)); the table in [CONTRACTS](../CONTRACTS.md), the decision, the ledger entry; then the owner's ears.
- Poljin has the same models; name the change in your report.
