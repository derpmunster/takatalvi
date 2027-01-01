# Change the window

Read this for anything in `ui/`. What the views promise is in [CONTRACTS](../CONTRACTS.md), "The window's views". Read from the code on 2026-12-31; the window cannot be built without JUCE.

## Where to change what

| Wanted | Place |
| --- | --- |
| A knob or choice in the Mix view | the `add (row, "Group", { ids })` lines in the constructor of `ui/MixView.cpp`. Every parameter that is on no pedal has to be there, but `output_gain` (in the top bar) and, in the instrument, the macros |
| A knob on the Play view | `fill (knobs_[...])` in `ui/PlayView.cpp`: row 0 the guitar, 1 the bass, 2 the macros |
| Knobs, choices, switches, menus themselves | `ui/Controls.h` |
| Colors, fonts, text in one line | `ui/Look.h`. The letters are a Latin subset of Inter in `ui/fonts/`; a new sign may be missing, and then another font stands in |
| The top bar, tabs, sizes, a new view | `ui/Window.h`: `View`, `everyView`; the tab is named by the view's title |
| Pedals | `ui/PedalArt.cpp` how they look, `ui/PedalTile.cpp` one pedal, `ui/PedalsView.cpp` the boards and the shelf |
| Tab of a riff, the list, files | `ui/TabStaff.cpp`, `ui/RiffsView.cpp`, `ui/RiffFiles.cpp` |
| How the guitars and basses look | `ui/InstrumentPicture.cpp` alone; where strings and frets lie: `ui/Instrument.cpp` |
| One more instrument on screen | also `kNumInstruments`, `InstrumentKind`, `ui/InstrumentChoice.cpp`, the words in `PlayView::describe`, and `wanted` in `tests/play_view_tests.cpp` |
| Lightning | `ui/Lightning.cpp`. Its limits protect people (D36): do not loosen them |

A new file is named in `ui/CMakeLists.txt`; nothing there is found by itself.

## Rules

- The window knows the plugin only through `ui/Parts.h`, `ui/BoardModel.h`, `ui/ControllerModel.h` and the parameters. Something new gets a function there, `plugins/` implements it, and a part that is nullptr has no view. No test guards this.
- Everything runs on the window's thread. What the hand does goes to the sound through `plugins/WindowHands.h`, never straight to the engine.
- Draw in the window's own units, 1180 wide; `Window::resized` zooms. Draw again only what changed: `playview` test "at most 60 pictures a second".
- A control tells the host in one gesture (begin, value, end) and shows what the host changes. `Knob` and `Choice` do both.
- An open window has to follow a project that is loaded. Parameters come through their attachments. Everything else: `load` of the class in `plugins/` calls `sendChangeMessage`, and the view is a `juce::ChangeListener` of it and reads everything again in `changeListenerCallback`. New state without that message shows the old project.
- It can be reached with the keyboard and has a title for a screen reader. `ui`, `views` and `playview` test it for what is there; add yours.
- What a person set up (size, view, lightning, macros or hands) is kept in static variables (`ui/Window.cpp`, `ui/PlayView.cpp`) while the host runs, and nowhere on disk. All instances in one host share them: the next window that opens takes what was set last, and a window that is open does not follow. Nothing that belongs to a project goes there. Whether some of it should be kept is open ([STATUS](../STATUS.md)).
- Text is US English. No test reads the window's own words; the one in `text` sees names and hints of parameters and pedals only.

**Check:** `ui`, `views` for both plugins and `playview`. Look at pictures at all sizes: `TKT_UI_PICTURES=/tmp/looks` ([build-and-test](build-and-test.md#tests)). Inside FL Studio's window: `tools/wine/run.sh`, or CI.

## A complete answer or change also covers

- Takatalvi FX has the same Mix and Pedals views with fewer parts: its tests run too.
- Keys that belong to the Mac or to the host ([T8](../TRAPS.md#mac)); the typing keyboard should stay with FL Studio.
- The icon and the installer's pictures, if the skull guitar changed ([ARCHITECTURE](../ARCHITECTURE.md#generated-never-edited-by-hand)).
- The guide, which names the tabs and buttons. The owner's eyes: the look is theirs (D35).
- Poljin has copies of parts of the window.
