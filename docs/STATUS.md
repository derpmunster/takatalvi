# Status

As of 2027-01-02.

The owner has the brief; `docs/PROMPT.md` may be a copy, ignored by git.

| Item | State |
| --- | --- |
| Release | none, no tag. Version: `project(takatalvi VERSION ...)` in `CMakeLists.txt`. Only test builds are out, to the owner |
| Branches | new work starts from `main`; others: [below](#outside-main) |
| Sound | built, measured, heard by the owner |
| Playing | built. Kill switch (D65), six-string (D67): in no test build yet. In FL Studio on Windows (owner, 2026-12-30) riffs over tabs, the piano roll button, bends for each note and note colors work |
| Presets | 80 are planned; those that exist are in `content/presets/instrument`, all heard by the owner |
| Riffs, licks, solos, patterns | in the Riffs view (D54). Round four of the owner's private listening page (2026-12-31): all good |
| Library | planned: 60 riffs, 20 bass lines, 20 solos (D62). All written and good, but Nuoska (no mark) and two rewritten solos |
| Takatalvi FX | frozen, replaced by Poljin (D52, D53, D57) |
| Windows installer | tested with real installs on every push. Not signed. Without Takatalvi FX since test build 7 |
| Mac | a zip without installer or guide. Not known to have been tried |
| Logic, Live, Reaper | not tested |

## Waits for the owner

| | Question | Recommendation | Blocks |
| --- | --- | --- | --- |
| Q1 | Spare places for the other lists too (pickups, bass hands, bass amps, takes, pedal modes)? Without them a new entry shifts automation | Yes, but not for takes, before the release | Growing those lists later |
| Q2 | What does 0.1.0 need: all 80 presets, a Mac installer, a reel, a web page, the tag's name? | Follow the family's releases | The release |
| Q3 | A public version of the decisions D1 to D11 that still hold | Yes, a line for each | Only a full decision log |
| Q4 | Isku and Havu of round fourteen, and Nuoska? Six-string in C# or E? | C# | Merging `phase3` |

## Outside main

`phase3` is the library session's: leave it alone. It joins `main` when the library is done (owner, 2027-01-02):

```sh
git fetch && git branch -r --no-merged origin/main       # all others are merged
git log --oneline origin/main..origin/phase3             # swapped: what phase3 lacks
git merge-tree --write-tree --name-only origin/main origin/phase3
```

Never merge the trials `installer-try`, `mac-corner`, `mac-pointer`.

## Before any release

- Read the terms of the FL Studio SDK, and search the trademark registers for the name.
- The native FL Studio version is about 5.2 dB quieter than the VST3 at FL's usual channel volume.
- The guide says nothing of presets, macros, pedals and controllers, and has Windows' paths only.

## Known and open

- `tools/tone/proof.py` prints wrong cabinet names ([sounds](playbooks/sounds.md#benches)).
- The Lightning switch is forgotten when the host closes.
- A clicked pedal window may take FL Studio's typing keyboard; on a Mac keys may not reach it.
- The riff keys (notes 0 to 23) lie below most keyboards; 109 to 119 may be easier.
- A bass line without a riff cannot get into the riff player.
- The pitch wheel on ringing strings; a MIDI channel for each string in exported riffs; how `StringGate` holds its peak.
- Ears: machine noise (0.2), pick click, 0.55 for Avanto's Frequency.
- Wanted: more classic metal guitars (owner), names for tempo divisions.
