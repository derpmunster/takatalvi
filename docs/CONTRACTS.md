# Interfaces between parts

What each part promises the others. Read the section of the part you change; the map of files is in [ARCHITECTURE.md](ARCHITECTURE.md), the steps for a task are in [playbooks/](playbooks/). Change this file before you change an interface. If several agents work at once, only the one who leads them edits it.

The sections were written phase by phase. Where a later one adds to an earlier one, the earlier one says so. "PERMANENT" means: from the first public release on (D58).

## Rules for `core/`
- C++20, namespace `tkt`, headers in `core/include/tkt/`, no JUCE, no platform headers. Library target `takatalvi_core`.
- `prepare(sampleRate, maxBlock)` may allocate. `process`, `reset` and note calls may not allocate, lock, throw or touch files.
- Every random value comes from a seeded `tkt::Rng` (`Rng.h`). Same seed and input, same output, bit for bit, at any block size.
- Denormals are handled by a scoped guard in `Engine::process`.

## Performance events (`Performance.h`)
Mouse, MIDI and riffs all become the same thing, so they sound the same.
- `struct Stroke { int sampleOffset; uint8_t string; uint8_t fret; float velocity; Articulation art; float palm; bool up; float position; float bendCents; Finger finger; }`. For `Finger` see "The finger" below.
- String 0 is the LOWEST string. `palm` is 0 open to 1 tight. `position` is 0 at the bridge to 1 at the neck.
- `palm_depth` scales every palm mute, whether a key, a riff or the mouse asks for it. At its default of 1 a riff sounds as it is written. `lessMuted()` does it for a riff's strokes; the others arrive scaled.
- `struct Release { int sampleOffset; uint8_t string; }`
- `struct Kill { int sampleOffset; bool down; }`: the guitar's kill switch, see "The kill switch" below.
- `Hand` turns MIDI notes, chords and strums into strokes and releases, and enforces one note per string and one hand position.

## String instrument (`StringInstrument.h`)
- `prepare`, `reset(seed)`, `stroke(const Stroke&)`, `release(const Release&)`, `process(float* mono, int n)`.
- Output is the pickup signal before any amp. A full-force open low string peaks near -12 dBFS.
- Tuning is a table of MIDI note numbers plus cents per string. Guitar D7, bass D8.

## Processors (`Processor.h`)
- Amps, cabinets and pedals: `prepare`, `reset`, `setParam(int index, float normalised)`, `process(float* l, float* r, int n, const Context&)`, `latencySamples()`.
- `Context` carries sample rate, tempo, position in beats, playing flag, and the clean input for sidechains.

## Riff text files
One riff per file in `content/`. Header lines `key: value` (format, name, type, bpm, meter, bars, tuning, root), a blank line, then one event per line:
`bar.beat.tick string fret stroke palm length accent [articulation]`
960 ticks per beat; bars and beats count from 1; string 9 is the lowest, as players count; stroke is `d` or `u`; palm 0 to 1; length in beats; accent 0 to 1. `#` starts a comment.

## Renderer
`takatalvi-render --preset P --riff R --out X.wav --json X.json [--rate 48000 --block 128 --seed 1 --stems --tail 2]`
JSON holds: integrated loudness, true peak, sample peak, third-octave spectrum, decay per note, gap noise, pitch, CPU time as percent of real time. Aliasing is its own mode, `--alias-test`.

Settled in phase 0:
- `--riff` metre: a beat is the metre's lower number, and bpm counts quarter notes. Ticks run 0 to 959.
- `#` starts a comment only at a line start or after a space, because of names like C#1.
- `type` is riff, bass or solo. `tuning` is standard, drop (guitar) or a list of notes.
- Articulations: open, mute, dead, hammer, pull, slide, vibrato, harmonic, pinch, scrape, `bend=<cents>`. What the finger does may follow, see "The finger".
- Velocity = 0.5 + 0.5 x accent. Notes past the end and stretches over 5 frets are errors.
- `bar.beat.tick kill <beats>` holds the kill switch down for so long. Never two at once, never past the end, and not in a bass line. `Riff::kills`, `scheduleKills()`; cuts that touch are one.
- Preset text: `format: 1`, `name:`, then `<parameter id>: value`.
- Each plugin copy gets a random performance seed, saved in the project.
- Drive choices per stroke and audio-rate noise from separate generators, or the performance changes with the sample rate.

## Models (`Models.h`)
Each sound model is created by a named function there. Strings live in `core/src/strings/`, amps, cabinets, gate and master in `core/src/tone/`, pedals in `core/src/pedals/` (named in `Pedals.h`), the machine layer in `core/src/machine/`, the riff player in `core/src/play/`. CMake picks up every `.cpp` in these folders; a new file directly in `core/src/` has to be named in `core/CMakeLists.txt`.

## Parts (Engine, instrument mode)
- Five parts (`Part` in `Engine.h`): guitar left, guitar right, bass, and two inner guitars that play only with four takes. Each has its own strings, seed, chain, level and pan.
- Guitar chain: gate, one of the amps, one of the cabinets. Bass chain: one of the two bass rigs. Then one master.
- All guitar takes get the same strokes, but a `TakeHumaniser` gives each its own timing (0 to about 12 ms late, bass included), velocity and pick place. The spread is seeded and is not a fixed offset.
- `Context::clean` is the part's own string signal.
- `perform`, notes and strums go to the guitars; `performBass` goes to the bass.
- The bass plays the riff's own bass line, or follows the guitars (`bass_lock`), or the keys (`keys_play`).
- Pan is equal power, and each chain is folded to mono before panning.

## Drum patterns (tools only)
Header `format`, `name`, `type: drums`, `meter`, `bars`; then `bar.beat.tick kick|snare|hat|crash velocity`. The tempo comes from the riff. Bass and drums need the riff's metre, and their bar counts must divide the riff's.

## Bending and note controls
- `StringInstrument::bend(int string, float cents)` moves a ringing string to `cents` from its fretted pitch, smoothed, on the 32-sample grid, up to 36 semitones either way.
- `NoteTouch`: ids from 128 up are notes that are not MIDI keys; palm -1 open to 1 tight; position -1 bridge to 1 neck; `technique` is an `Articulation`, or -1 to leave it to the articulation keys. A hammer-on, a pull-off and a slide with a technique of their own go on from the nearest held string, except in strum mode.
- FL Studio parameter numbers are their place in `plugins/fl/ParameterOrder.h`: append only. FL state is `TKT1`, an int32 size, then the same bytes as the VST3's.

## Pedals and boards (`Pedals.h`)
- 28 pedals: 14 types, two copies of each. A pedal stands on the guitar board, on the bass board, or on neither. A board holds up to 12.
- Signal: pedals before the amp, then the built-in gate, amp and cabinet, then the pedals after it. On the bass board the bass rig stands in the amp's place. An empty board sounds exactly as it did before there were boards.
- Pedals before the amp exist once per guitar take. Pedals after it exist once, in stereo, on the sum of both takes, so a delay or reverb can be wide. There `Context::clean` is the mean of the two takes' strings.
- Every pedal has latency 0, so no order changes what the host is told. The Engine adds up gate, amp, cabinet and master only: a pedal that reported a latency would be late without the host knowing.
- Parameters: `ped_<type>_<copy>_<knob>`, `ped_<type>_<copy>_on`, and `ped_<type>_<copy>_mode` where there is a switch. All 28 exist from the start and are independent of the order. The order is not a parameter; it is saved with the project and the preset, and can be undone.
- Preset text: `board: routa.1 pakkanen.1 | kaiku.1` and `bass_board: ...`. The bar is the amp. A line without a bar is an error unless it is empty.
- A new order is built off the audio thread, swapped in and crossfaded. Echoes that are ringing do not break off.
- Every pedal implements `copyStateFrom`, which runs on the audio thread: no pointers into itself, and every buffer gets its full size in `prepare`.
- A pedal does not invert polarity. The echo (Kaiku) and the reverb (Usva) add to the untouched sound.
- Behind the amp, `Context::clean` is ahead of the sound by the amp's latency: 20 samples at 44.1 and 48 kHz, 9 at 96, 0 at 192 (`Engine::partLatencySamples()`). The 116 samples that a host is told at 48 kHz are the amp's 20 and the master's 96, and the master comes after all pedals.
- The guitar and bass level controls come after the pedals behind the amp.
- In preset text a pedal's mode counts from 0, and `_on` is 0 or 1.

## Phase 3: the full instrument

Everything below keeps today's sound at its defaults, bit for bit: `takatalvi-render` on Murtuma with its bass gives the same samples as before.

**Kinds.** `StringInstrument::setKind` changes the pickup or the bass hand from the next stroke. `makeGuitarAmp`, `makeBassRig` and the cabinet's model parameter are in `Models.h`. All amps are equally late, and so are both bass rigs. The Engine owns one of each kind per take and fades between two of them in 20 ms; the one that is not heard does not run. A new one starts from silence and runs unheard for the first 8 ms, with `Processor::hurry (true)`: whatever follows the level of the playing has to catch up in that time, or a ringing note counts as a fresh stroke. The 8 ms are part of the 20, so the unheard time has to stay shorter than the whole change: the fade is what is left. The Rig template asks every circuit for `hurry`.

**Machine layer** (`MachineLayer`). One per guitar take, with that take's strokes, releases, bends and tuning. Its output is added to the take's strings before the gate. `Context::clean` stays the strings alone.

**Riff player** (`RiffPlayer.h`). Its strokes go through `Hand::perform`, like a riff in the renderer. The riff keys are MIDI notes 0 to 23, and 12 plays the riff at its own pitch. A key that the instrument can play is always the instrument's. Which one is chosen is saved with the project (`riff`): the file's name for `content/riffs`, and `solos/kiskot` for the other folders. The view offers `riffs`, `patterns` (not the `row-` ones), `chords`, `licks` and `solos`; a file of the type `bass` is a part of the entry it belongs to.

**New parameters.** IDs are permanent from the first public release. Choices count from 0. FL numbers are appended to `ParameterOrder.h`.

| ID | Values | Default |
| --- | --- | --- |
| `guitar_pickup` | tight, thick, clear | 0 |
| `guitar_takes` | one, two, four | 1 |
| `guitar_touch` | 0 to 1 | 0 |
| `guitar_kill` | off, on | 0 |
| `amp_model` | clean 0, crunch 1, modern 2, industrial 3; 4 to 15 spare | 3 |
| `cab_model` | closed four 0, open two 1, boxy 2, old four 3, fifteens 4, own 5; 6 to 15 spare | 0 |
| `guitar_model` | nine-string 0, six-string 1; 2 to 15 spare; not in the effect | 0 |
| `strum_mode` | off, on | 0 |
| `bass_hand` | pick, finger, slap | 0 |
| `bass_amp` | clean, driven | 1 |
| `bass_lock` | off, on | 0 |
| `keys_play` | guitars, bass | 0 |
| `macro_1` to `macro_8` | 0 to 1, in both plugins | 0.5 |
| `machine_level`, `_sine`, `_saw`, `_noise`, `_octave`, `_decay`, `_tone` | 0 to 1; `_octave` down, as played, up | 0, 0.5, 0.5, 0.2, 0, 0.5, 0.5 |

`amp_model` and `cab_model` are in the effect too. `ParamInfo` gets `steps` (0 for a knob) and the names of the choices.

**Spare places** (D55, D67). `amp_model`, `cab_model` and `guitar_model` have 16 places in a host (`ParamInfo::places`), so that a new amp, cabinet or guitar moves no automation. `steps` is how many there are now.
- A new one takes the first spare place, after "Own" too: "Own" stays 5. `steps` goes up by one, `places` and the range never change. For a cabinet that is not enough, because the code counts the modelled ones up to "Own": see [playbooks/amps-and-cabinets.md](playbooks/amps-and-cabinets.md).
- No other list has spare places (OPEN (Q1)).
- A spare place sounds like the parameter's default (`settled()`). The window does not offer it and lights the default instead. A controller's way ends at the last real choice, and a preset that names a spare place is an error.
- Only the host's own lists show them, as "Spare 5" and so on.

**The six-string** (`guitar_model` 1, D67). A short neck (24.75 inches), strings .056 to .012, tuned C#2 F#2 B2 E3 G#3 C#4 (`Tuning::guitarSix`): the nine-string's six lowest strings an octave up, with the same fingers.
- `guitar_pickup` means its own pickups: tight is the humbucker at the bridge, thick the one at the neck, clear one coil at the bridge. `guitarKind()` in `Models.h` joins both parameters into one kind of string. The model changes from the next stroke, as a pickup does.
- `Engine::setRiff` keeps two versions of a riff, the written one and `onSixStrings()` (`SixStrings.h`), so that the change needs no work on the audio thread. What a six-string has at its pitch stays there; lower notes go up an octave, and notes past the end of its neck come down one. Notes that are held or slurred together move together. The bass line stays as written.
- The Riffs view, "To piano roll" and riffs as MIDI give the version of the guitar that is chosen. The renderer does the same with a preset or `--set 0 guitar_model 1`.
- The chord keys keep the chosen root; a chord with no room below goes up an octave (`Hand`).

**One take.** A single player in the middle, as loud as two. The second take plays on unheard.

**The finger** (`Finger` in `Performance.h`, part of a `Stroke`). `waitSeconds` is how long the note stands at its fret before the stroke's bend, `bendSeconds` how long the bend takes (0 is the usual 0.14 s), `backSeconds` when it goes back, `shakeCents` how wide a vibrato grows, which starts after the bend has arrived, and `fallCents` how far the pitch slides down as the note is let go. The machine layer follows the same curves. In a riff's text they stand after the articulation, timed in beats of the metre: `bend=200 wait=0.2 over=0.5 back=2 vibrato=40 fall=300`. A riff turned into MIDI loses them, except the bend itself. The curves are `bendCurve` and `vibratoPush` in the same file, from recordings of players (D49): a bend is fastest at a third of its way and creeps up to its pitch, a vibrato rises slowly and falls fast. A slide steps from fret to fret in about 25 ms each, and every fret takes a little from all partials above the lowest.

**Touch** (`guitar_touch`, `StringInstrument::setTouch`). What the finger does by itself: a fretted, open-handed note lands a little under its pitch and settles, and if it rings alone, it starts to shake after about 0.4 s, 34 to 48 cents wide at 1. At 0 every sample is as before.

**The kill switch** (`guitar_kill`, D65). A button in the guitar that cuts it off while it is held.
- It lies right behind the strings and the machine layer, before pedals, gate and amp: a delay or reverb rings on through the cut. The strings ring on too, and are back in the middle of their note. A contact takes 1 ms, and all takes cut at the same sample: one thumb, one switch.
- Three can hold it: the parameter, the key `Hand::kKill` (108), and a riff. It is down while anybody does. All-notes-off and a reset let go the key's and the riff's, and a riff that is let go lets go its own.
- Basses have none: whoever plays the bass hears nothing of it. Off, every sample is as before.
- `PerformanceObserver::killed` tells the window. A preset leaves `guitar_kill` alone.

**Four takes.** Two more performances of the same strokes with their own seeds, panned inside the first two. As loud as two.

**Lock to guitar** (`bass_lock`). The bass plays what the guitars play, with its own timing and picking: of notes struck together the lowest, on the bass string and fret that sound it in unison with the ninth string; one octave up where the bass has no such note. A riff's own bass line wins over the lock.

**Playing by hand.**
- Wheel and pedal as now. Channel pressure: vibrato on what is held, up to 50 cents. CC 2 or 74: pick position. CC 11: volume of the performance, before the amp.
- `strum_mode`: keys finger the chord; the strum keys, CC 16 (down and up as it moves) and the window strike it. If nothing is held, the strike plays a power chord on the last root, at first the tuning's lowest string.
- Any controller can be tied to any parameter: "learn" in the window, then the next controller that moves. Ties are saved with the project (`controllers`) and as a small text file for each controller, one line per tie: `cc 21: amp_drive 0.2 0.8`. A tied controller loses its usual role. The effect hears no MIDI, so it has no "learn".

**The user's own cabinet.** `Engine::setOwnCabinet` takes an `Impulse` of one or two channels, up to 200 ms, which is saved with the project (`cabinet_*`). Loading one does not choose it: `cab_model` 5 does. Until there is one, the closed four plays in its place.

**Boards and blocks.** `Board::begin()` comes before `longestRun()`: an order is taken first, and then the block is cut where its fade ends.

## The window's views
- `ui/Parts.h` is all that the window knows of the plugin: `PlayModel`, `RiffModel`, `CabinetModel` and `ControllerModel`. `PluginProcessor::parts()` gives them, and nullptr for what a plugin has not. A view that lacks its part is not made, and has no tab.
- `Window` is laid out once, 1180 by 740 with a bar of 48 at the top, and zoomed. Every view gets the 1180 by 692 below the bar and draws in those units.
- Colours, fonts and controls come from `Look.h` and `Controls.h`. The accent shows only what is active or sounds.
- Views are tested without a screen, as in `tests/ui_tests.cpp`: fake models, mouse and key events as JUCE sends them.
- Everything can be reached with the keyboard and has a name for a screen reader.
- A view draws again only what has changed, and nothing at all when nothing moves. A still window costs no CPU.
- The look is manga ink (D35). The drawing of the body stays apart from the places of strings and frets, from the hands and from what lights up, so that another look replaces one file.
- `offerControllers (parent, model)` gives a component and all in it the menu to learn a controller; the window calls it once.
- `InstrumentPicture` alone is the look. `InstrumentStage` has the hands and what lights up, `InstrumentStrings.h` the places and the swing. The instrument on screen follows the parameters that make its sound and `keys_play` (`InstrumentChoice`).

**The mouse on the strings.** The string that the button goes down on is struck alone. Once the hand crosses another, it is a strum of the chord, once for each direction, and again after a turn or a rest of 0.15 s. A click beside the strings damps what the window struck. What is let go rings until 2 s after its stroke, or as long as it was held if that is longer, and the pedal holds it. What keys, riffs or a controller take over is theirs. A fret above 24 means "as fingered, or open". The mouse and the keys play the same instrument, the one on screen. The kill switch on a guitar's body (`Instrument::kill`) is down while the button is held on it, as one gesture of `guitar_kill`, so that a host can record it; it lights up whoever holds it. In the tab, `TabStaff` dims what a riff cuts off.

**Presets.** A preset sets all that makes the sound: every parameter, both boards and the macros. What belongs to the player stays: `input_gain`, `strum_mode`, `guitar_kill`, the riff, the controllers and the own cabinet. The project keeps the sound itself; a preset's name in it is only shown.
- Text, beside what was there: `group: rhythm` (rhythm, lead, clean, bass, industrial, wall; the effect's are all in `effect`), `use:` in one sentence of 20 to 110 letters, and `macro 1: Weight 0.4 | amp_low 0.5 | ped_napa_1_mud -0.3`: a name of at most 11 letters, where the knob rests, and what its whole way adds to each parameter.
- **Macros add, they do not move** (`Macros.h`). `PluginProcessor::passParameters` adds them on the way to the engine, so `core` and the native FL Studio shell need not know them. At rest they add exactly 0. They turn knobs only, no choice and no switch, and a factory macro stays inside every parameter's range from end to end.
- `content/presets/instrument` and `effect` are compiled in. `ensilumi` is what a new plugin has: its own defaults, bit for bit, and all macros resting at 0.5, where a project from before the presets has them too.
- The user's own are files of the same kind in `Documents/<plugin>/Presets`, read when the list opens.
- The bar at the top has the name and the arrows, `PresetsView` the list. The macros are on the Play view, or on the effect's Mix.

**A new factory preset** goes in `content/presets/instrument/` and has to pass `tools/presets/check_presets.py`; its limits are in [playbooks/presets.md](playbooks/presets.md). It plays the riffs in `tools/presets/riffs/`, which are for measuring only.

**A riff as MIDI** (`RiffMidi.h`). Guitar and bass are two files of one track each. Played back into the instrument, pitches, techniques and places are those of the riff player. Notes cannot say: the string, where a pitch lies on several; the direction of a stroke; a palm mute together with a technique; two techniques in one chord; in a file also a hammer-on or pull-off to a pitch that lies on several strings, which is picked instead. Natural harmonics go out as plain notes at the pitch that sounds. The kill switch goes out as its key, held, in the file and in the piano roll.

**Who plays the keys.** `keys_play` (guitars, bass; default guitars) says whom every key, wheel, pedal, strum and controller plays, in all formats and in FL Studio's piano roll. With the bass, a bass hand plays one note at a time or what the hand can hold, with the bass's own tuning and reach, and the guitars rest. A change lets go of everything that is held, and what rings dies as after a key that is let go. The riff keys play riffs as before. `bass_lock` does nothing while the bass is played. The instrument on screen follows this parameter, and picking one on screen sets it. A power chord on a bass is root and fifth, because three low notes of a bass are a rumble. The last root carries over, octaves away if the other instrument has not got it. What a riff has struck stays the riff's when the instrument changes. Riff keys are those below the lowest note of the instrument that is played, so with the bass key 23 is its low B and no riff key. CC 11 is the volume of all parts.

**A riff goes on over tabs.** What plays from the Riffs view goes on while another view, the preset list or another preset is shown, and stops when the plugin's window is hidden or closed. While the Riffs view is not on screen, the bar at the top has a Stop.

## FL Studio's piano roll (`plugins/fl/PianoRoll.h`)
- **A note's colour is its technique**: 1 plain, 2 to 10 the `Articulation` order from palm mute to scrape, 11 to 16 plain. A slide note of FL's moves only the notes of its own colour, so one string of a chord is bent alone by a colour of its own. FL shows the names of the colours, and of the keys that strum, choose a technique or play a riff. Mod X is the palm, Mod Y the picking place, and fine pitch and slides bend. PERMANENT from the first public release.
- **"To piano roll"** adds the riff, or its bass line, to the open pattern on the plugin's own channel. It never deletes a note. The carrier is `RiffCarrier::Roll`: a technique for each note, no wheels, and no keys beside the notes but the kill switch's. A bend is lost, because FL's message has no slide notes: such a note lies on the pitch where the bend ends.
- FL reads `TNoteParams::Vol` as a float from 0 to 1, against its header. A whole number arrives as silence. A note that rings past the last bar line would make the pattern a bar longer, so it is cut there. Ticks for a quarter come with the time signature, or follow from the length of a tick.
- `RiffModel::hasPianoRoll()` is false in every other host, and then there is no such button.

## The Windows installer (`installer/windows`)
- `setup.iss` makes the Setup of Takatalvi from the same folder that a test build's download is packed from. Takatalvi FX is not in it (D53): an update leaves an FX that an older test build installed, and removing Takatalvi removes it too. One page: every FL Studio that was found, the VST3s, the apps, a desktop shortcut. `AppId` is PERMANENT: Windows and later versions know an installed one by it.
- It names a program that holds our files and changes nothing (exit code 7). It never closes one. Removal takes only files that it put there, and nothing of the user's in `Documents`, `%APPDATA%` or the registry.
- `test.ps1` installs, updates and removes it for real on every push, into stand-in FL Studios, and plays the plugins that were installed. `screenshots.ps1` takes a picture of every page, also as text in the log. Neither runs anywhere but on GitHub's machines.
- The version is the project's, with the number of the run on GitHub behind it. The installer is not signed, so Windows warns about it.
- The icon and the pictures come from the window's own drawing of the skull guitar, by `pictures.py`. `installer/guide.html` is the guide that goes along.
