# Add or change a preset

Read this for factory presets in `content/presets/instrument/`. The one in `content/presets/effect/` belongs to Takatalvi FX, which gets no more.

**Which ones may change:** those the owner has heard and liked stay. Change one in place only if the owner named it, with the reason (D39, D47, D50); otherwise the new sound comes beside it.

## Add one

1. A file `<name>.preset`, name in small ASCII letters. CMake picks it up. The file's name is what a project remembers as the chosen preset, so it stays.
2. Its lines, in any order ([CONTRACTS](../CONTRACTS.md), "Presets"):

```
format: 1
name: Vaara
group: rhythm
use: Modern and wide open: nothing scooped, nothing sticking out. Tight riffs at any tempo.
board: routa.1 pakkanen.1 | napa.1
amp_drive: 0.72
macro 1: Drive 0.72 | amp_drive 0.7
```

   - `group` is `rhythm`, `lead`, `clean`, `bass`, `industrial` or `wall`. `use` has 20 to 110 letters.
   - Every parameter by its ID, choices and modes as whole numbers from 0. What is left out has its default.
   - Never `input_gain`, `strum_mode`, `guitar_kill`, riff, controllers or own cabinet: they are the player's (D33). Not `cab_model: 5` either, which is the own cabinet.
   - All **eight macros**: different names of at most 11 letters, where the knob rests, and what its whole way adds. The rest is the value that the first target has now, if the macro follows one knob. Knobs only, and no target may leave its range at either end.
   - Finnish names, US English texts. No names of artists, games or gear.
3. Measure it (needs Python with numpy and scipy, and the renderer in `build/tools/`):

```sh
python3 tools/presets/check_presets.py --quick <name>    # without the macros
python3 tools/presets/check_presets.py <name>            # with them
```

   It ends with "nothing wrong" and exit code 0, or a list of faults. **A name that does not exist passes too:** the line must say "1 presets, nothing wrong", not 0. Limits: -12.7 LUFS within 0.5; at most -1 dBTP, also with a macro at either end; at least 3.0 unlike every other of its group; each macro moves the sound by at least 1.0 and its loudness by at most 8 LU. Set loudness last, with `guitar_level` (for a bass `bass_level`). All presets take about a minute with `--quick` on two cores, and many times that without, since each macro is played at both ends. `--bands` prints the spectrum; `--wav DIR` leaves what was played in that folder. The script changes nothing in the repository.
4. Three patterns that suit it, with bass ([riffs](riffs.md#patterns-for-a-preset); D48, D51).
5. The owner listens, best in a mix and beside the others. The verdict goes into `docs/LEDGER.md` word for word.

The list sorts by group, then by name; `ensilumi` comes first, since it is what a new plugin has. **Do not touch `ensilumi`:** it is the defaults themselves, and all its macros rest at 0.5, where projects from before the presets have them.

**Tick off, in a plan too:** `format`, `name`, `group` and `use` are there; what is at its default is left out; `input_gain`, `strum_mode`, `guitar_kill`, riff, controllers, own cabinet (`cab_model: 5`) are left alone; eight macros; "1 presets, nothing wrong"; patterns; the preset row in [STATUS](../STATUS.md) no longer says that all are heard, until the owner has heard this one.

**Check:** `check_presets.py`; `presets` test "every preset of the plugin can be read" (needs JUCE, so CI): it finds a macro that leaves its range, which the script does not.

## A complete answer or change also covers

- Nothing is good because it passes: the numbers say only that presets differ and are equally loud.
- What the owner has said of others: the hollow sound (much at 2 to 2.5 kHz, a valley at 630 to 1600 Hz) is wanted in some, and more variety besides; mud in low power chords; too much reverb. For a little room take `cab_distance` first: fewer lows and highs and more early echoes, without a tail. Usva is for a tail that is meant to be heard. See the listening rounds in the [ledger](../LEDGER.md). Mud was measured there as the share of a low power chord at 250 to 800 Hz that is neither note's partial: -10.5 dB or lower was fine, -6.6 was heard as muddy. `check_presets.py` does not measure it; `tone` test "a low power chord is clearer" shows the method.
- A change in place alters nothing in projects made with the preset: they keep their own sound and macros. It alters what the arrow keys and the list give.
- A pattern set is named after the preset (`name:` in the file), so a new name needs `make_patterns.py` again.
- Load, if it has many pedals or four takes: the JSON of the renderer has `cpu`.
- The first line of fifteen files still says that nobody has listened to them. The owner has heard them all.
