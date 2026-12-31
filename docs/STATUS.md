# Status

What is done, what is open and what waits for the owner. As of 2026-12-31.

The brief is kept outside this public repository on purpose; the owner has it. A copy may lie at `docs/PROMPT.md`, which git ignores. Without it, use these documents.

| Item | State |
| --- | --- |
| Release | none, no tag. Version: `project(takatalvi VERSION ...)` in `CMakeLists.txt`. Only test builds are out, to the owner |
| Branch | new work starts from `main`, which has all that was built on `phase3`. `installer-try`, `mac-corner` and `mac-pointer` are trials with cut-down workflows, never to be merged |
| Sound | strings, 4 amps, 6 cabinets with one's own, 2 bass rigs, 14 pedals twice, machine layer, four takes: built, measured, heard by the owner |
| Playing | built. The owner runs it in the real FL Studio on Windows (2026-12-30): riffs over tabs, the piano roll button, bends for each note and note colors work |
| Presets | 80 are planned; those that exist are in `content/presets/instrument`, all heard by the owner |
| Riffs, licks, solos, patterns | in the Riffs view (D54). Round four of the listening page (2026-12-31): all good |
| Takatalvi FX | frozen, replaced by Poljin (D52, D53, D57) |
| Windows installer | tested with real installs on every push. Not signed. Without Takatalvi FX since test build 7 |
| Mac | a zip, no installer and no guide in it. Not known to have been tried |
| Logic, Live, Reaper | not tested |
| Listening page | private; the owner has the address |

## Waits for the owner

| | Question | Recommendation | Blocks |
| --- | --- | --- | --- |
| Q1 | Spare places for the other lists too (pickups, bass hands, bass amps, takes, pedal modes)? Without them a new entry after the release shifts automation | Yes for pickups, bass hands, bass amps and pedal modes, before the release | Growing those lists later |
| Q2 | What does 0.1.0 need: all 80 presets, a Mac installer, a reel, a page on the website, the name of the tag? | Follow the family's releases | The release |
| Q3 | A public version of the decisions D1 to D11 that still hold | Yes, a line for each | Only a full decision log |

## Before any release

- Read the terms of the FL Studio SDK, and search the trademark registers for the name.
- The native FL Studio version is about 5.2 dB quieter than the VST3 at FL's usual channel volume.
- The guide says nothing of presets, macros, pedals and controllers, and has Windows' paths only.

## Known and open

- The Lightning switch is remembered while the host runs, not between sessions.
- The pedal window may take the typing keyboard from FL Studio after a click; on a Mac keys may not reach it.
- The riff keys (notes 0 to 23) lie below most keyboards. 108 to 119 may be easier to reach.
- A bass line that belongs to no riff cannot get into the riff player.
- The pitch wheel on ringing strings. A MIDI channel for each string in exported riffs.
- How `StringGate` holds its peak after a loud stroke.
- For the ears: is the machine's noise (0.2) too much, and the pick's click? 0.55 is proposed for Avanto's Frequency.
- Wanted: more classic metal guitars (owner), names for tempo divisions.
