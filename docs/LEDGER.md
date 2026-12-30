# Sound ledger

One entry per change of sound: what should move, what must not, before, after, kept or dropped. The owner's words are copied exactly.

## 2026-12-29: first real chain (seed 1, 48 kHz, defaults), measured only

| | Result | Target |
| --- | --- | --- |
| Ninth-string chug at 0.1 / 0.3 s, before the amp | -6.8 / -12.7 dB | -7 / -13 |
| Loudness of each listening file | -16.0 LUFS, highest peak -1.7 dBTP | equal, under -1 |
| Worst gap, Murtuma alone | -64 dB | -60 |
| Bass over guitar under 100 Hz | +12 dB | bass carries it |
| Correlation of the two takes, Murtuma | 0.10, strokes 3.4 ms apart (spread) | never a copy |
| Pitch on the strings, Murtuma, median / worst note | 1.0 / 7.1 cents | 3 |
| CPU, two guitars and bass, on a shared 2.1 GHz Xeon | about 10% of a core | 25% with six pedals |

Open:
- After the amp an open C#1 reads 8.4 cents sharp, against under 3 on the string. Stretched partials pull the reading up. Bass against guitar has to be checked after the amps.
- The amp without its cabinet has its worst false tone at -59.5 dB (at 23 kHz), just over the -60 limit; with the cabinet it is -63.7.
- The click detector marks 4 to 7 spots per riff after the amp, about 40 dB under the music and just over its threshold. Cause not known.
- The tone study's reference amp and cabinet have more at 2.5 to 4 kHz than ours.

**Listening point 1, the owner's words (2026-12-29):** "promising start we can fine tune the sound later"

## 2026-12-30: 14 pedals and the two boards, measured only

| | Result | Target |
| --- | --- | --- |
| Level at the defaults, every pedal and mode, before and after the amp | -0.91 to +0.96 dB | within 1 dB |
| 1000 random reorders during a riff: clicks / allocations on the audio thread | 0 / 0 | 0 / 0 |
| Level outside the room between before and after a reorder: middle / 99% / worst | 0.02 / 0.6 / 1.3 dB | 1.5 dB |
| Clicks when any knob, mode or on-switch moves | 0 | 0 |
| Same bytes at blocks of 1 to 2048, also with reorders | yes | yes |
| Latency added by any pedal or order | 0 | 0 |
| False tones of the drives, 5 kHz at full drive | under -60 dB | -60 dB |
| An empty board against the sound before boards | the same samples | the same |
| Native FL Studio version against the VST3, with synced pedals at 130 bpm | the same samples | the same |

Found while joining the parts: after many quick reorders a pedal could be handed the memory of another type, and crashed. The place of an echo that was still ringing was given away in the middle of the count. Fixed, and random boards of the real pedals run clean, also under the address and undefined-behaviour checkers.

Known limits:
- Railo (octave down) follows single notes and fifths. It is poor on minor and dissonant chords.
- Paine takes 1.5 dB off the fast riff Kiskot at its defaults.
- Ahjo and Halla take about 1.2% of a core each at 96 kHz. Usva, Tuisku and Kaiku are over their CPU budget only at 192 kHz.
- Revontuli's phaser differs by up to 0.9 dB at 8 kHz between sample rates.
- Ahjo raises the hum of the strings, so it wants a gate before or after it.

What to listen for: Routa, sudden silence between chugs. Paine, full chugs with the pick still snapping. Isku, harder strokes, best after the cabinet. Pakkanen, woolly to tight, and Bite snarls. Ahjo, Forge is a finished sound with the amp off, Saw is a chainsaw. Halla, it swells, tears and chokes. Railo, a deeper second guitar. Kide, teeth but still a pitch. Avanto, opens on every chug. Tuisku, the pulse lands on the beat after a stop or a loop. Revontuli, moves across the sides while the low string stays. Napa, tighter without going thin. Kaiku, the echoes step back while playing. Usva, a dark room, and Frozen holds like ice.

## 2026-12-30: a digital tick on hard strokes, Paine and Isku behind the cabinet

- Found while packaging listening point 2: on hard strokes both pedals made a step of one sample, up to -15 dBFS above 12 kHz, where the cabinet lets nothing through. The tests had looked only at knobs that move and at steady tones.
- Cause: their shared ceiling (`DriveCeiling`) worked the gain out anew for every sample, which squares the wave off where it crosses zero.
- Changed: the ceiling lets go over 0.6 ms and the gain glides over 0.04 ms.
- Above 12 kHz, under the peak, before and after: Paine -32 to -41 dB, Paine at full -16 to -31, Isku -25 to -41, Isku at full -10 to -33. The distortion pedals lie at -32 (Pakkanen, Halla) and -39 (Ahjo).
- What must not move: before the amp Isku still hits 2.1 dB harder than the rest of the note (2.2 before). After the cabinet its highest peak rises by 0.7 dB instead of 0.4, inside its limit of 0.8.
- A first version glided over 0.05 ms and needed that limit raised to 1.5 dB. That was wrong, and this one replaced it.
- Kept. A test holds it: at most -40 dB at the defaults and -30 at full.
