# Status

The owner's brief is kept outside this public repository, in the project's files; a working copy goes in `docs/PROMPT.md`, which git ignores. Read it first, then this file, `DECISIONS.md` and `LEDGER.md`.

**Phase 0, the build part of phase 1, and the build part of phase 2 are done. Phase 3 is being built on the branch `phase3` and joins `main` after listening point 2.**

| Item | State |
| --- | --- |
| Strings, amp, cabinet, bass rig, master, two takes | first version |
| Listening point 1 | heard 2026-12-29: "promising start we can fine tune the sound later". Open for the fine-tuning: which of the two amps, and whether a riff resembles an existing song |
| 14 pedals, two boards, reordering while playing | built and measured, see the ledger. Listening point 2 was sent on 2026-12-30 |
| Pedal window | built: drag, click, undo. Tried only on Linux |
| Looks | three sketches in `docs/looks/`: A Lamplit, B Paper night, C Frost engraving. C is recommended. The owner chooses at listening point 2 |
| Native FL Studio versions | build on Windows and macOS and pass the stand-in host, sample-identical to the VST3. Not yet tried in the real FL Studio |
| Phase 3: 3 pickups, 4 amps, 4 cabinets, 2 bass rigs, 3 bass hands, harmonics, scrapes, vibrato, machine layer, riff player, four takes, bass lock, strum mode, controller ties | built, joined and measured, see the ledger. Nobody has heard any of it |
| Phase 3 in the window | built: Play (six instruments, strummed and picked with the mouse), Riffs (tab, playing, MIDI files) and Mix (every choice and knob, own cabinet, learning controllers). In look C, which the owner has not chosen yet; another look replaces `ui/InstrumentPicture.cpp`. Not tried by a person or in a real host |
| Presets | the system is built: eight macros, a list, one's own, one step back. 11 of 80 presets exist, tuned by measurement only. The next ones wait for the owner's ears |
| Logic, Live, Reaper, FL Studio | not tested |
| CI | Windows and macOS. `main` is green on both since 5588fde. If a Mac runner is missing, "Re-run failed jobs" is enough |
| Raw nine-string recording | none found with a clear licence, and the owner has no access to one |

Open points:
- Native FL version is about 5.2 dB quieter than the VST3 at FL's usual channel volume.
- Read the FL Studio SDK's terms and search the trademark registers before any release.
- The pedal window may take the typing keyboard from FL Studio after a click, and keys may not reach it on a Mac.
- Look again at how `StringGate` holds its peak after a loud stroke.
- How a bass line that does not belong to a riff gets into the riff player.
- The riff keys (notes 0 to 23) lie below most keyboards. 108 to 119 may be easier to reach.
- The machine layer's noise (0.2 at the default) may be too much. For the ears.
- The pick's own click at the default is at -45.8 dBFS over 9 kHz. A 0.06 ms softer release would lower it, and change today's sound.
- Names for the tempo divisions in the window, and Avanto's default Frequency (0.55 is proposed).
- Bending ringing strings with the pitch wheel.
- Other classic metal guitars, asked for by the owner.
- Riffs into FL Studio's piano roll with one click: the SDK has a call for it, not tried.
- A MIDI channel for each string would let exported riffs keep their strings and slides.
