# Test builds and releases

**There has never been a release, and no process for one exists.** This is what is known; what is missing is marked. Nothing is tagged, published or uploaded without the owner's yes (D61).

## A test build

1. Push. CI builds both systems and leaves three files to download for a while: `takatalvi-windows-setup` (the installer), `takatalvi-windows-x64` and `takatalvi-macos-universal` (a zip).
2. Both jobs have to be green ([build-and-test](build-and-test.md#ci)).
3. Tell the owner the number of the run: it is the last part of the installer's version. "Test build 7" and the like are counted by hand.
4. Say what is new, what to listen for, and that projects from it may not open in a later one, if a number has moved.

Takatalvi FX is built but not collected (D53). To hand it out again would be the owner's decision.

## The version

It is written once, in `project(takatalvi VERSION ...)` in `CMakeLists.txt`. CI reads it from there. The product's **name** is not, though the comment there says so: `installer/windows/` (three scripts), the workflow, the guide, `LICENSE.txt` and `tests/fl/StandInHost.cpp` have it too.

## The guide

`installer/guide.html` is written by hand. CI puts it into the Windows download and installer, not into the Mac's zip. It is in US English, names no GitHub address, and calls itself a test version: that has to go with the release. Still missing in it: presets, macros, pedals, controllers, the Mac.

## Before the first release

- **The freeze (D58).** With the release, IDs, order, numbers, ranges and defaults are frozen. So before it: decide on spare places (OPEN (Q1)); let a test hold the whole of `ParameterOrder.h`, since the one there is checks 13 places; read the moves in `docs/DECISIONS.md` once more. The day after, change the words "until the first public release" in `CLAUDE.md`, the playbooks and the code's comments.
- The list "Before any release" in [STATUS](../STATUS.md).
- What 0.1.0 has to have is OPEN (Q2): how many presets, a Mac installer, a reel, the name of the tag.
- Licenses that ship: `LICENSE.txt` and Inter's go into the download already. The terms of FL Studio's SDK are still to be read ([LICENSES](../LICENSES.md)).

## How the owner's other products do it

An assumption for here until Q2 is answered: GitHub makes a draft release with the files, and the owner publishes it. Users are sent to https://eetusalin.fi, not to GitHub; direct links to files are fine (D59). If there is a reel, a script makes it and the owner approves it (D61).

**Check:** every file downloaded and opened once; the installer over an older one and removed again (CI's `installer/windows/test.ps1` does it on its machine; never run that script elsewhere, since it installs and deletes in Program Files, and it refuses).

## A complete answer or change also covers

- The guide, the website's text, the license, `docs/STATUS.md` and a note of what is new.
- What nobody has tried: Logic, Live, Reaper, FL Studio on a Mac.
- Songs of the owner's that were made with test builds.
