# Add a riff, lick, solo or pattern

Read this for anything in `content/` that is played. The text format is in [CONTRACTS](../CONTRACTS.md), "Riff text files" and "The finger"; why the first riffs are as they are, and the rules for palms and accents, in [RIFF-NOTES](../RIFF-NOTES.md).

All is original: no tab, MIDI or recording is copied, no artist or song named.

## What needs what

| Kind | Files | Bass |
| --- | --- | --- |
| Whole riff | `content/riffs/NAME.riff`, and a beat `content/drums/NAME.drums` | `content/bass/NAME.riff`, required |
| Lick | `content/licks/NAME.riff` | none: a lick has none |
| Solo | `content/solos/NAME.riff`, its chords `content/chords/NAME.riff` (D40) | `content/chords/NAME-bass.riff`, or `content/bass/NAME.riff` if it goes over that riff |
| Pattern | from the script below, never by hand | made by the script |

CMake picks them up. The Riffs view shows all but bass lines (`type: bass`) and the two `row-` patterns, which are for comparing presets. Drums are for tools and never ship. Use no hyphen in the name of a solo. In `content/chords` it means "another version": `huurre-clean` takes the bass of `huurre`.

**A name is an ID.** Projects keep it: `kiskot` for `content/riffs`, `solos/kiskot` for the other folders (D54). Do not rename a file.

## Check that hands can play it

```sh
python3 tools/riffs/check_riffs.py content/solos/kiskot.riff  # these files; ends with ALL PASS
python3 tools/riffs/check_riffs.py                            # all whole riffs, each with its bass and beat
python3 tools/riffs/check_riffs.py --render build/tools/takatalvi-render FILE    # also parses and renders it
python3 tools/riffs/check_riffs.py --self-test                # does the checker still catch faults?
```

Under a second without `--render`. Without file names it looks at `content/riffs`, `content/bass` and `content/drums` only, so licks, solos, chords and patterns have to be named. It takes no `.drums` file. The limits for hands are at the top of the script. The renderer accepts riffs that no hand can play, so this script is the only guard against them.

Then listen:

```sh
build/tools/takatalvi-render --riff R.riff --bass B.riff --drums simple --preset content/presets/instrument/vaara.preset --out out.wav --json out.json
```

## The format

A new word or header line: `core/src/RiffText.cpp` reads it (`RiffText.h` holds it), the strings or the player do it, `core/src/play/RiffMidi.cpp` writes what MIDI can say of it, `ui/TabStaff.cpp` draws it, `tools/riffs/check_riffs.py` has a reader of its own. Old files keep their meaning. A test in `text`, and the section in CONTRACTS first. Only standard tuning passes the checker, though the parser takes drop and lists of notes.

## Riffs of the library

`tools/riffs/make_library.py` holds them in short form, in the signs of `make_patterns.py` plus `*N` (the stroke N times): riff, bass, beat, and the solos with the bass of the riff they go over (`OVER`). Add to `RIFFS` or `SOLOS`, then run it without options: it writes its own files again and leaves those written by hand alone (`murtuma`, `kiskot`, `routanousu`, the first four solos). It deletes nothing. Unless a bass is given, it follows the guitar's lowest note. One that is given has "a line of its own": the checker then wants no second, seventh or tritone against the guitar.

**A hand's feel** (D63): `FEEL` has a line for each riff: how far force varies, how late each sixteenth of a beat lies (six values in 12/8), how far time wanders. Without it a riff is robotic (owner). High gain evens out force: one hears palm, dead notes (`x`), lengths, slurs and time. `?` is a soft stroke. Keep times on steps of three ticks: then a length is exact in the text, and a note ends just where the next starts.

A slur from a pitch that is also an open string fails as MIDI: hammer up to it first. So does 144 bpm in 9/8: steps fall between samples. Bend the bass with the guitar; no test hears it.

Solos reach wide (D64): see `tools/riffs/solo_reach.py`. Batches of about ten, whole riffs first, and no new batch before the owner has heard the last (D62). Ideas: [RIFF-NOTES](../RIFF-NOTES.md).

**Kill switch:** rare (D66). `KILL` has a text for each bar. Its words share the bar evenly; `-` sounds, `x` is cut off, a number is so many cuts. Re-strike long notes before a dense stutter; echoes fill gaps.

## Patterns for a preset

`tools/riffs/make_patterns.py` holds all patterns as short text; its header explains the signs. Add the preset's three to `PATTERNS`, by the name of its file, which has to exist. A line of single notes gets chords too: a fifth element.

**The script has no options: any call, even with `--help`, writes all of `content/patterns/` again.** Changes made there by hand are lost. It deletes nothing: remove the files of a dropped or renamed pattern yourself, or they stay compiled in. An unchanged script gives the same files: `git diff --stat content/patterns` must show only what you meant.

**Check:** the checker on each new file; `plugin` test "the riffs that come along" (needs JUCE, so CI): every entry can be read, and all but licks have a bass.

## A complete answer or change also covers

- That same test wants whole riffs before everything else, and `kiskot`, `murtuma` and `routanousu` among them. Whole riffs are sorted by name, so a new one moves the others' places: a test finds a riff by its id, never by a number.
- The lists `kRiffs` in `tests/riffmidi_tests.cpp` and `tests/riffplayer_tests.cpp` name the riffs tested as MIDI and in every key: add a whole riff there. The second found what the checker does not: a note held up to a jump out of reach. `make_library.py` lifts it 50 ms before.
- As MIDI and in FL Studio's piano roll a riff loses waits, slow bends, vibrato widths and falls, and in the piano roll the bend.
- Long notes: a finger does something. Bends, slides and vibratos follow players, not smooth curves (D45, D49).
- `tests/data/` and `tools/presets/riffs/` are for measuring: never change them for a sound you like.
- The owner's ears, and the words into the [ledger](../LEDGER.md).
