# Traps

What went wrong before, how it shows, and what to do instead. Look by symptom. The commits have the details; the measured story is often in the [ledger](LEDGER.md).

| Symptom | Trap |
| --- | --- |
| A tick or roughness on hard strokes | T1 |
| Too loud or a bump just after an amp, cabinet or pedal changed | T2 |
| A crash or a cut echo after quick reorders | T3 |
| A knob does nothing, in one way of playing only | T4 |
| Automation or presets choose another cabinet, amp or mode than before | T5 |
| A new choice sounds like another | T6 |
| Notes in FL Studio's piano roll are silent, or a bend is lost | T7 |
| Compiles everywhere but on the Mac; keys do something else there | T8 |
| A test fails now and then | T9 |
| A test of cost fails | T10 |
| CI is red without a failed test | T11 |
| A slide clicks | T12 |
| A strum or a riff leaves a note hanging | T13 |
| A riff or the picture stands still in FL Studio until a note comes | T14 |
| Validation stumbles over an empty bundle, or passes without finding any | T15 |
| Something that was taken away is back when a project is saved again | T16 |

## Sound

**T1. Steady tones hide ticks.** Paine and Isku worked out a ceiling anew for each sample, which squared the wave where it crosses zero: a step up to -15 dBFS over 12 kHz, on hard strokes only (`35877d0`, `0bbaa3b`). Test on real strokes, behind the cabinet. Guard: `pedals_a` test "Paine and Isku do not tick".

**T2. What begins under a ringing note is too loud.** A model that starts from silence takes the ringing note for a new stroke. `KindSwitch` lets it run unheard for 8 ms with `hurry (true)`: every follower of the level has to answer `hurry`. Letting it run for 40 ms did not help (`10459f5`). `kUnheard` has to stay shorter than `kSeconds` in `core/src/KindSwitch.h`, since the fade is what is left of the 20 ms; no assertion guards it. Pedals are copied instead, and play unheard for 50 ms (D27). Guard: `engine` test "an amp that is chosen under a ringing note".

**T3. Memory of the wrong pedal.** After many quick reorders a pedal was handed the memory of another type, and crashed: the place of an echo that still rang had been given away. Changes to `core/src/Board.cpp` need `board` test "a thousand random reorders" and "random boards of the real pedals". A new pedal with a tail has to be in `hasTail` there.

**T12. A slide clicked** when the damping of the fret moved in steps: -58.5 dBFS over 9 kHz, louder than a pick. Whatever changes under a ringing string moves smoothly. Guard: `strings` test "nothing clicks beyond the pick itself".

## Parameters and saved projects

**T4. Not every path passes a knob.** `palm_depth` did nothing to riffs (D34), and the pick position nothing when the renderer or a macro turned it. Try a new control with keys, a riff, the mouse, a macro and `--set`.

**T5. A longer list moves automation.** A host stores a choice as a fraction of the list. Two moves before the release were accepted and written down (D38, D46), then amps and cabinets got spare places (D55). [What to do](playbooks/parameters.md#an-entry-in-a-list).

**T6. A new cabinet in the table alone changes three old ones,** because boxes are chosen by a fraction and counted "up to Own". A new amp that is missing in `core/src/Factory.cpp` plays Clean. [The steps](playbooks/amps-and-cabinets.md).

**T16. The saved state remembers.** `PluginProcessor::getStateInformation` starts from the tree that was opened last, with all its properties. What has no value now must be removed in its `save` (`state.removeProperty`), as `plugins/Riffs.cpp` does, or the old one is saved again.

## FL Studio

**T7. The SDK's header is wrong on `TNoteParams::Vol`.** FL reads a float from 0 to 1; whole numbers arrive as silence. The message for the piano roll has no slide notes, so a bend is lost, and a note that rings past the last bar line would make the pattern longer. All of it is handled in `plugins/fl/PianoRoll.h`. TapparSAW and Vaskikas write to the same piano roll.

**T14. Smart disable** would put the generator to sleep, though a riff or the picture starts without a note of FL's: `FPF_CantSmartDisable` stays set.

## Mac

**T8. Three things only a Mac has.** `size_t` and `uint64_t` are different types there (`9c2ce16`). A header with the name of a system one is taken for it: our `Strings.h` became `InstrumentStrings.h` (`6f77995`). Ctrl with an arrow key belongs to the system (`38f3e2b`). `tools/mac_types.py` finds the first two on Linux.

## Tests

**T9. A test that fails by chance is mostly the test's fault.** Strokes differ on purpose. What went wrong: one stroke compared with one other (`6f7c284`), the real mouse pointer of the Mac in the middle of a drag (`5588fde`), a fixed wait for one of JUCE's timers, a memory limit measured in one round (`c75d285`), clicks counted in two different performances (`38f3e2b`), two programs sharing a folder. Compare several, wait for the event, use folders of your own. **Keep the limit**, and say in the ledger what was found. Open: `plugin` test "the window's hand and what it sees" failed once on 2027-01-02 beside other work (the force shown for a stroke), and not in 38 runs after, 30 of them on a busy computer; the cause is not known.

**T10. Checks of cost fail on a busy machine:** six-string chords in `machine` read 1.7 to 2.05 % beside other work and 0.9 to 1.4 % alone, limit 1.5. In `tone` "no block of an impulse cabinet is much dearer" measures time too. Run the test alone.

**T11. No Mac runner.** The job is cancelled or never starts, and the run counts as failed. Read the annotation, then "Re-run failed jobs". [How](playbooks/build-and-test.md#ci).

**T13. Random events find hangs that no one thinks of:** a strum key over a string that the window had let ring. After a change in `plugins/Playing.cpp`, `core/src/Hand.cpp` or `core/src/EnginePlaying.cpp` the tests with random playing in `hand`, `engine` and `playview` count.

**T15. JUCE makes empty Debug bundles** for icons. Validate and collect Release only, and count what was found: finding nothing must not look like a pass (`1855e5d`).
