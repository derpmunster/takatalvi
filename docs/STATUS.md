# Status

The owner's brief is kept outside this public repository, in the project's files; a working copy goes in `docs/PROMPT.md`, which git ignores. Read it first, then this file, `DECISIONS.md` and `LEDGER.md`.

**Phase 0, the build part of phase 1, and the build part of phase 2 are done. Next: listening point 2, then phase 3.**

| Item | State |
| --- | --- |
| Strings, amp, cabinet, bass rig, master, two takes | first version |
| Listening point 1 | heard 2026-12-29: "promising start we can fine tune the sound later". Open for the fine-tuning: which of the two amps, and whether a riff resembles an existing song |
| 14 pedals, two boards, reordering while playing | built and measured, see the ledger. Not yet heard by the owner |
| Pedal window | built: drag, click, undo. Tried only on Linux |
| Looks | three sketches in `docs/looks/`: A Lamplit, B Paper night, C Frost engraving. C is recommended. The owner chooses at listening point 2 |
| Native FL Studio versions | build on Windows and macOS and pass the stand-in host, sample-identical to the VST3. Not yet tried in the real FL Studio |
| Logic, Live, Reaper, FL Studio | not tested |
| CI | Windows and macOS. If a Mac runner is missing, "Re-run failed jobs" is enough |
| Raw nine-string recording | none found with a clear licence, and the owner has no access to one |

Open points:
- Native FL version is about 5.2 dB quieter than the VST3 at FL's usual channel volume.
- Read the FL Studio SDK's terms and search the trademark registers before any release.
- The pedal window may take the typing keyboard from FL Studio after a click, and keys may not reach it on a Mac.
- Look again at how `StringGate` holds its peak after a loud stroke.
- Names for the tempo divisions in the window, and Avanto's default Frequency (0.55 is proposed).
- Bending ringing strings with the pitch wheel.
- Other classic metal guitars, asked for by the owner.
