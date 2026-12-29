# Interfaces between parts

Change this file before changing an interface. Only the orchestrator edits it.

## Rules for `core/`
- C++20, namespace `tkt`, no JUCE, no platform headers. Library target `takatalvi_core`.
- `prepare(sampleRate, maxBlock)` may allocate. `process`, `reset` and note calls may not allocate, lock, throw or touch files.
- Every random value comes from a seeded `tkt::Rng` (`Rng.h`). Same seed and input, same output, bit for bit, at any block size.
- Denormals are handled by a scoped guard in `Engine::process`.

## Performance events (`Performance.h`)
Mouse, MIDI and riffs all become the same thing, so they sound the same.
- `struct Stroke { int sampleOffset; uint8_t string; uint8_t fret; float velocity; Articulation art; float palm; bool up; float position; float bendCents; }`
- String 0 is the LOWEST string. `palm` is 0 open to 1 tight. `position` is 0 at the bridge to 1 at the neck.
- `struct Release { int sampleOffset; uint8_t string; }`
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
