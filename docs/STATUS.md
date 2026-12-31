# Status

The owner's brief is kept outside this public repository, in the project's files; a working copy goes in `docs/PROMPT.md`, which git ignores. Read it first, then this file, `DECISIONS.md` and `LEDGER.md`.

**Phase 0, the build part of phase 1, and the build part of phase 2 are done. Phase 3 is built on the branch `phase3` and joins `main` when it is green on both systems. What is next is fine-tuning by the owner's ears, on a listening page.**

| Item | State |
| --- | --- |
| Strings, amp, cabinet, bass rig, master, two takes | first version |
| Listening point 1 | heard 2026-12-29: "promising start we can fine tune the sound later". Open for the fine-tuning: which of the two amps, and whether a riff resembles an existing song |
| 14 pedals, two boards, reordering while playing | built and measured, see the ledger. Listening point 2, 2026-12-30: "good starting point". Fine-tuning follows, see the listening page |
| Pedal window | built: drag, click, undo. Tried only on Linux |
| Looks | the owner chose C, Frost engraving, then a skull for the main guitar, then manga ink, strings that swing and lightning (D35): "Looks great!" The sketches in `docs/looks/` are history |
| Listening page | a private page of the owner's with every preset, riff, bass line, lick and solo, and a place for notes on each. The address is in the project's memory |
| Licks and solos | 4 licks, all marked good. 3 solos in their fourth version, with bends, slides and vibratos after recordings of players (D49), with chords and bass of their own in `content/chords`, and a fourth for Kiskot, asked for by the owner as MIDI too; the owner marked all of them good in round four. All of it is in the plugin's Riffs view, with the patterns (D54) |
| Library | going to 60 guitar riffs, 20 bass lines and 20 solos in batches of about ten, whole riffs first (the owner agreed on 2026-12-31). First batch: 8 riffs with bass lines and beats, and 2 solos, on round five of the listening page. Not heard yet; only what the owner approves stays (D55) |
| Native FL Studio versions | build on Windows and macOS and pass the stand-in host, sample-identical to the VST3. The owner runs it in the real FL Studio on Windows (2026-12-30): riffs go on over tabs and follow its tempo, and the piano roll button, bends for each note and note colours work |
| Phase 3: 3 pickups, 4 amps, 6 cabinets with one's own, 2 bass rigs, 3 bass hands, harmonics, scrapes, vibrato, machine layer, riff player, four takes, bass lock, strum mode, controller ties | built, joined and measured, see the ledger. Nobody has heard any of it |
| Phase 3 in the window | built: Play (six instruments, strummed and picked with the mouse), Riffs (tab, playing, MIDI files) and Mix (every choice and knob, own cabinet, learning controllers). In manga ink, with a switch for the lightning. Not tried by a person or in a real host |
| Presets | the system is built: eight macros, a list, one's own, one step back. 19 of 80 presets exist. The owner has heard all. Suo, Jääsaha, Kuura, Kelo and Mursu were retuned after round three. Each of the 8 newer ones has three patterns with bass lines in `content/patterns`, in a mix on round four of the listening page |
| Takatalvi FX, the effects version | stopped on 2026-12-31 by the owner's decision (D52). It is still built and tested as it is, and from build 7 on it is left out of the downloads and the installer. Never released: only test builds |
| Windows installer | one Setup, with a guide. Test build 7 (2026-12-31) is the first without Takatalvi FX. Installed, updated and removed on GitHub's Windows machine on every push. Not signed |
| Logic, Live, Reaper | not tested |
| CI | Windows and macOS. `main` is green on both since 5588fde. If a Mac runner is missing, "Re-run failed jobs" is enough |
| Raw nine-string recording | none found with a clear licence, and the owner has no access to one |

Open points:
- The Lightning switch is remembered while the host runs, not between sessions.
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
- A MIDI channel for each string would let exported riffs keep their strings and slides.
