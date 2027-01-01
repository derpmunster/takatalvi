# Change a default or an ID that exists

Read this before you change `def` or an ID in `core/src/Params.cpp` or `core/src/pedals/Table.cpp`. Read from the code on 2027-01-01; nobody has done either since the presets exist. Both touch rules 1, 4 and 5 of [CLAUDE.md](../../CLAUDE.md#rules-that-must-hold): say what would be lost and get the second yes first. After the first public release neither is done.

Mostly there is a better way: a new preset, a new parameter whose default changes nothing, or a new name with the old ID.

## A default

| Who leans on it | What becomes of it |
| --- | --- |
| Projects | keep their sound: they store every parameter. Only one from before that parameter existed gets the new default |
| Factory presets that leave the parameter out | change, and nothing warns: **pin them** |
| The user's own presets | leave out what was at its default, so they change too, and nobody can pin them. Tell the owner |
| `ensilumi`, a new track | is the defaults, so it follows. `presets` test "a new plugin has the first preset" stays green with any default, and proves nothing about yours |
| Macros | rest and way are added to the value: a target may now leave its range |
| Reset in the window, spare places of `amp_model` and `cab_model` | go to the new default |
| Takatalvi FX and its preset | the same table, so the same change |

1. Find the presets that leave it out: `grep -L "^amp_low:" content/presets/*/*.preset`. A pedal's default holds for both copies (`ped_napa_1_low`, `ped_napa_2_low`) and is heard only where that copy is on a board.
2. Write the **old** value into each of them, but not into `ensilumi`.
3. Change `def`, the table in [CONTRACTS](../CONTRACTS.md), and tests that name the value (`text` has some).
4. Prove it: render every pinned preset before and after with `--preset FILE`; each has to be the same, sample for sample ([how](sounds.md#prove-that-the-default-sound-is-unchanged)). The render without a preset differs now, and that is the change the owner has to hear.

## An ID

| Who names it | After a rename |
| --- | --- |
| Projects | the old value is ignored, the parameter gets its default |
| Presets, factory and the user's own | an unknown ID makes the whole file unreadable; the user's own disappear from the list without a word |
| Macros in a project | one unknown target empties that macro |
| Controllers, in a project and as a file | **one unknown tie drops all ties** |
| Automation | VST3 and Audio Unit make their number from the ID: lost. FL Studio goes by the place in `plugins/fl/ParameterOrder.h`: it stays if the new ID takes the old one's place |

There is no table of old names in the code. If the owner insists, one comes first, read by every parser above and by `PluginProcessor::setStateInformation`, with a test for each. Then rename in `Params.cpp` or `Table.cpp`, in its place in `ParameterOrder.h`, in presets, tests and tools (`git grep -n OLD_ID`).

If only the name on the screen is wrong, change the name and leave the ID (D56).

**Check:** groups `text`, `engine`, `repeatability`; `python3 tools/presets/check_presets.py`; `plugin` and `presets` tests and the stand-in FL Studio in CI.

## A complete answer or change also covers

- The decision with what it does to projects and presets from test builds (D58); the ledger for a default; the guide if it names the value.
- Poljin, which has the same pedals and amps with the same IDs.
- The owner's ears, for a default.
