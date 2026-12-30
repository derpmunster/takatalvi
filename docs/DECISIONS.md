# Decisions

D1 to D11 are in the owner's brief (see `STATUS.md`). Later ones go here.

| ID | Date | Decision | Why |
| --- | --- | --- | --- |
| D12 | 2026-12-29 | Pins: JUCE 9.0.7, pluginval 1.0.4 | Newest stable tags on their repositories that day. JUCE carries its own VST 3 SDK copy. |
| D13 | 2026-12-29 | CLAP is not built yet | D2 makes it optional, and VST3 and AU come first. |
| D14 | 2026-12-29 | Engine samples are `float` buffers with `double` state where low frequencies need it | 23 Hz filters lose precision in float at 192 kHz. |
| D15 | 2026-12-29 | All randomness comes from a seeded generator in the engine | The renderer has to be repeatable, and takes have to differ. |
| D16 | 2026-12-29 | Strings are a bank of partials (modal), every partial to at least 5 kHz | Measured in `TAPPARSAW-STUDY.md`: exact tuning and fades, about 1% of a core for nine strings x 2 takes. A waveguide was 11 to 100 cents out higher up. |
| D17 | 2026-12-29 | Palm-mute default stays 7 dB at 0.1 s and 13 dB at 0.3 s | Two recorded six-string players gave 2.5 to 5.8 and 7.5 to 16.5 dB. |
| D18 | 2026-12-29 | A native FL Studio generator and effect are core deliverables beside VST3 (D2 changed) | Owner: "WE need FL Studio plugin version as welll as core deliverable." |
| D19 | 2026-12-29 | Freeware, JUCE under its Starter licence (D5 settled); the FL Studio SDK is fetched at build time and never committed | Owner: "Freeware/free license." and "This will be a free plugin, so no worries on the license." |
| D20 | 2026-12-29 | The repository is public; the brief stays out of it | The brief names artists and games, which only internal notes may do. |
| D21 | 2026-12-29 | Key switches: notes 96 to 105 follow the `Articulation` order, 106 strums down, 107 up | Provisional until the first release. |
| D22 | 2026-12-30 | One shelf of 28 pedals, two boards (guitar and bass); see CONTRACTS.md | "Each type can be used twice, so there are 28 pedals in all" and the bass needs pedals too. |
| D23 | 2026-12-30 | Pedals after the amp work on the stereo sum of both guitar takes | Wide echoes, and half the CPU of one per take. |
| D24 | 2026-12-30 | Pedals have no latency | Keeps the reported latency the same for every order, and the effect playable live. |
| D25 | 2026-12-30 | A mode switch on eight pedals, beside the six knobs | Covers a treble-booster drive (Pakkanen) and an equalised saw distortion (Ahjo) from the tone study without adding pedals. |
| D26 | 2026-12-30 | The FL shell drives the same `PluginProcessor` as the VST3; the window is resized only from its own corner | Sample-identical sound, one state format, and the JUCE window works inside a host's. |
| D27 | 2026-12-30 | A new pedal order copies the pedals, plays the copy unheard for 50 ms, then fades over 20 ms | Overshoot on a loud riff was 3.2, 0.6 and 0.2 dB with 0, 50 and 100 ms unheard. 50 ms is enough and still feels immediate. |
| D28 | 2026-12-30 | Every amp has the same latency, and so has every bass rig; the Engine fades between kinds in 20 ms | Changing an amp never changes what the host is told. |
| D29 | 2026-12-30 | The machine layer plays like an instrument and joins the strings before the gate | It follows every stroke, bend and palm, and hits the same pedals and amp as the guitar. |
| D30 | 2026-12-30 | Phase 3 is built on branch `phase3` until listening point 2 is answered | The test build the owner has stays what the package describes. |
| D31 | 2026-12-30 | The keys play the instrument on screen (`keys_play`) | Whoever picks a bass expects to hear it from the keys too. |
| D32 | 2026-12-30 | Macros add to parameters on the way to the engine and never move them | No fight with a hand or with automation, no second recording of the same movement, and a macro at rest changes no bit. |
| D33 | 2026-12-30 | A preset leaves the input level, the strum mode, the riff, the controllers and the own cabinet alone | They belong to the player and the computer, not to the sound. |
| D34 | 2026-12-30 | `palm_depth` also scales the mutes of a riff | The knob did nothing while a riff played. At its default nothing changes. |
| D35 | 2026-12-30 | The instruments are drawn in manga ink: white shapes, solid black, dots between; the main nine-string is a skull. Strings swing wide, with lightning, lines of speed and burning eyes, behind one switch that is on at first | Owner: "Frost engraving, but let's shape the guitar closer to the shape of a skull", "I like the look, let's make it manga/anime-like", "We could animate the string when it is playing as well. And have anime lightning effects as a toggle there too." |
| D36 | 2026-12-30 | Lightning moves 12 times a second, with at most three large bolts a second and nothing that lights a whole area up | Twelve is how anime moves. Three flashes a second is the usual limit for people whom flashes make ill. |
| D37 | 2026-12-30 | A solo is checked like a riff, except that it does not have to lead back to its beginning | It is played once. |
| D38 | 2026-12-30 | Two more cabinets, Old four and Fifteens. Own is still the last choice and is number 5 now, not 3 | Owner: "a lot of the guitar presets had quite a hollow sound. Let's get some beefier and differently EQ:d examples out there as well." The cabinet shapes a guitar most. Nothing is released, so the numbers may still move. |
| D39 | 2026-12-30 | The first eleven presets stay as they are; new ones come beside them, each shaped towards a spectrum of its own | Owner: "We don't need to "fix" those presets, just need more variance." |
| D40 | 2026-12-30 | A solo comes with its chords and its bass, in `content/chords` | Owner, on two of the first solos: "Musicality here is a concern as it stands alone, next listening, accompanying chords". |
| D41 | 2026-12-30 | A riff goes on when another tab, preset or list is shown; closing the window stops it | Owner: "Don't stop playing when switching tabs." A sound that nobody can see how to stop is worse than one that stops with its window. |
| D42 | 2026-12-30 | "To piano roll" adds to the open pattern and never deletes | Owner: "We need a "to piano roll button" for FL Studio for riffs". One undo in FL takes it back, and nobody loses notes. |
| D43 | 2026-12-30 | In FL Studio a note's colour is its technique; the last six colours are plain | Owner: "more advanced FL studio plugin functionality, like per note pitch bending". Slides and fine pitch were there. Colours let every note have a technique, and let a slide bend one string of a chord. |
| D44 | 2026-12-30 | The Windows installer is built on the one of the owner's TapparSAW | Owner: "Let's create a windows isntaller for the next build too" and "look at my other plugins". It finds every FL Studio, closes no program and is tested with real installs. |
| D45 | 2026-12-30 | Vibratos, slow bends, and falls belong to the stroke, and `guitar_touch` lets the finger move by itself. It is 0 by default and up in Kaukovalo | Owner: "sounds like being played on a keyboard, which we want to avoid. more human touches to longer sustains, the finger is on the string, usually it does something rather than just pressing down to hold". |
| D46 | 2026-12-30 | Takes can be one, and Kaukovalo plays as one. The numbers of the choices moved: one 0, two 1, four 2 | A soloist is one person; two takes blur what one finger does. Nothing is released. |
| D47 | 2026-12-30 | Hiisi, Kelo and Rakka are changed in place; no other rhythm preset is touched | The owner marked these three as needing tuning, with reasons. D39 is about the first eleven. |
| D48 | 2026-12-30 | Three patterns for each newer preset and a low and a high one for all, in `content/patterns`, written by `tools/riffs/make_patterns.py`. They are played once, so they need not lead back to their beginning | Owner: "we need 3 varied patterns suited for each preset to get a better grasp of its utility" and "let's do two short patterns, one high one low". |
| D49 | 2026-12-30 | Bends, slides and vibratos follow what players do in recordings, not smooth curves. A bend may wait at its fret first (`wait=` in a riff) | Owner: "slides are not natural sounding yet", "Work needs to be done on getting the slides natural sounding, longer sustains could use a bit of vibrato/character". Read as bends too, by the places the owner named. Measured numbers are in the ledger. |
| D50 | 2026-12-30 | Suo, Jääsaha, Kuura, Kelo and Mursu are changed in place | The owner asked for it, with reasons: muddy distortion, too much reverb, a comical slap, more character. |
| D51 | 2026-12-30 | Every pattern has a bass line, and one of single notes has chords for a second guitar. The listening page plays them in a mix first | Owner: "really hard to tell without hearing these in a mix" and "Hard to say on the first bit as there is only accompanying drums". |
| D52 | 2026-12-31 | Development of Takatalvi FX, the separate effects version, stops here. Its code stays, and it goes on being built and tested as it is, because it shares its core with the instrument. The pedals and amps inside the instrument go on | The owner decided that a pedal plugin in another project replaces it, passed on from there. |
| D53 | 2026-12-31 | Takatalvi FX is left out of the downloads and the installer from test build 7 on. An update leaves an FX that is already there; removing Takatalvi removes it too | Owner: "Let's leave it out from the one after." Songs that use it still open. |
| D54 | 2026-12-31 | Licks, solos, patterns and their chords are in the Riffs view with the riffs, 42 in all. A riff keeps its old id in saved projects, the others have their folder before it (`solos/kiskot`) | The owner marked all of them good in round four, and asked for a solo as MIDI, which the view gives for every one. |
