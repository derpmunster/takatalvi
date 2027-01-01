# Change a sound, or prove that none has changed

Read this before you touch strings, amps, cabinets, pedals, the machine layer, the takes or the master. The commands need the core build ([CLAUDE.md](../../CLAUDE.md#build-and-test-without-juce-linux)).

## Prove that the default sound is unchanged

The owner approved the default sound as a base. No test holds a reference of it, so compare with the commit before, on the same machine with the same compiler:

```sh
git worktree add /tmp/before HEAD        # or origin/main: what you compare with
cmake -G Ninja -S /tmp/before -B /tmp/before/build -DTKT_BUILD_PLUGINS=OFF -DTKT_BUILD_TESTS=OFF
cmake --build /tmp/before/build -j2
cmake --build build -j2
for b in /tmp/before/build build; do
  $b/tools/takatalvi-render --riff content/riffs/murtuma.riff --bass content/bass/murtuma.riff --out $b/same.wav --json $b/same.json
done
cmp /tmp/before/build/same.wav build/same.wav && echo same
git worktree remove --force /tmp/before
```

A render takes a few seconds. `cmp` says nothing but `same` when every sample is equal.

**What it cannot see:** everything that is not at its default. For a pedal, amp, cabinet or preset render it as well: `--preset FILE`, or `--set 0 cab_model 2`. It never runs `plugins/`: keys, host parameters, saved projects and the window have tests of their own.

## Change a sound on purpose

1. Say first what shall move and what must not. Find out whether the owner has approved it: the [ledger](../LEDGER.md) has the words.
2. Render before. `--json` has loudness, true peak, spectrum in third octaves, pitch, decay, noise in gaps, clicks and load; `--stems` writes each part, also before the amp.
3. Change one thing. Render again, on real riffs behind the cabinet and at hard strokes, not only on tones: steady tones have hidden a fault that could be heard ([T1](../TRAPS.md#sound)).
4. A limit in a test is raised only if the old one was wrong, and the ledger says why.
5. Presets that use it: `python3 tools/presets/check_presets.py --quick`.
6. The entry in the ledger: what moved, what did not, before, after, kept or dropped. Then the owner's ears. "Measured only" stays there until the owner has heard it.

An approved sound that changes only a little is still changed: tell the owner.

## Benches

| Call | Shows |
| --- | --- |
| `tools/tone/run.sh proof` | amps, cabinets, bass rigs, gate and master in tables; a section's name after it gives only that one |
| `tools/pedals_a/run.sh proof` | the gate, dynamics, drives and octaves |
| `tools/pedals_b/run.sh survey` | movement and space: level, bands, width and clicks of each mode |
| `cpu` after any of the three | load in blocks of 128 |
| `tools/bench/techniques.sh levels`, or `cost` | pickups, hands and techniques |

**The section `cabinets` of `tools/tone/run.sh proof` names the wrong boxes.** It was written for three and chooses by halves: "open two" is Boxy, "small and boxy" is Fifteens; Open two and Old four are missing. Until the script is mended, compare cabinets with `--set 0 cab_model N`.

They build into `/tmp`, the last one into a `build/` that CMake has configured, and need `g++`, `make`, CMake and Ninja; `proof` also numpy and scipy. `tools/bench/notes.sh table` gives levels, decays and brightness of single notes. `tools/bench/run.sh` belongs to the first study of the strings and wants recordings that are not in the repository.

## Load

The aim is 25 % of a core for two guitars and bass with six pedals. The renderer's JSON has `cpu` as percent of real time, for one run: repeat it, and compare old and new in turn, in the same minutes. Four takes cost about twice as much as two.

**Check:** the groups of what you touched, `repeatability` and `allocation`; the same samples where nothing was meant to move.

## A complete answer or change also covers

- 44.1 to 192 kHz (`rates`), any block size, two and four takes, guitar and bass board.
- Changes while a note rings: knob, model, pickup, reorder.
- Loudness, which makes a sound seem better. Compare at the same loudness: `--match`.
- Poljin, if it is a pedal, amp or cabinet.
