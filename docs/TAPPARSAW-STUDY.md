# The string engine: what TapparSAW teaches, and what to build

> History, 2026-12-29. Its recommendation was followed: the strings are built as a bank of partials (D16). Read it only before you change how strings are modeled.

Written for the engineer who builds the Takatalvi strings. Nobody has listened to anything here. Every number is marked:
**[M]** measured in this study, **[E]** estimated or calculated, **[Q]** quoted from TapparSAW's own notes and not checked again.

## Recommendation

**Build the string as a bank of partials (modal synthesis), with every partial up to 5 kHz or more, on every string of guitar and bass.**
Don't build a waveguide or a hybrid.

| 48 kHz, blocks of 128 **[M]** | (a) bank | (b) waveguide, 32 / 64 / 128 allpasses | (c) 24 / 40 exact partials + guide of 32 |
| --- | --- | --- | --- |
| One C#1, % of a core, AVX2 | **0.098** | 0.061 / 0.132 / 0.200 | 0.141 / 0.139 |
| Nine strings x 2 takes, AVX2 | **1.11** (1.04 to 1.17) | 1.41 / 2.27 / 3.32 | 2.63 / 2.49 |
| One C#1, plain SSE2 | **0.129** | 0.135 / 0.226 / 0.408 | 0.134 / 0.237 |
| Nine strings x 2 takes, SSE2 | **1.41** (1.21 to 1.68) | 2.52 / 2.38 / 6.37 | 2.33 / 3.90 |
| Pitch error, cents rms, under 500 Hz | **0.03** | 23 / 3.5 / 6.4 | 0.03 / 0.03 |
| the same, 500 Hz to 2 kHz | **0.00** | 108 / 33 / 40 | 98 / 48 |
| the same, 2 to 5 kHz | **0.00** | 100 / 42 / 40 | 100 / 100 |
| Fade error, median, the same three bands | **0.8, 0.1, 0.1 %** | 42, 22, 19 % (32 allpasses) | 0.8, 10, 19 % (24 partials) |

Accuracy is for C#1 against the target below. CPU is the median of five runs, each the median of nine; brackets are the lowest and highest. The machine is an
"Intel Xeon @ 2.10 GHz" (family 6, model 207, virtual, 4 cores) shared with another agent, so single runs differ by up to a factor of two and small
differences between rows mean nothing. It isn't the owner's computer. **Reproduce: `tools/bench/run.sh`** (about 5 minutes).

Why the bank wins:

1. **It costs 1 to 1.5 % of a core for everything ringing at once**, against a budget of 25 % that also has to hold the bass, amps and pedals.
2. **Stiffness makes it cheaper, not dearer.** The prompt expects about 140 partials to 5 kHz. That is a string without stiffness (144). The real ninth
   string's partials spread upwards, so 84 reach 5 kHz **[E, from B below]**. All nine strings together hold 417.
3. **The same spreading is what a waveguide is worst at.** By the phase a loop has to turn, this string needs at least 66 first-order allpasses **[E]**. With one shared
   coefficient the best was 96: 3.6, 17 and 11 cents in the three bands **[M]**. More didn't help. A better filter design might, but not for less than the bank costs.
4. **The palm is a fade per partial**, which the bank takes directly. A one-pole loss filter missed the open string's low fades by 42 to 48 % **[M]**.

**Main risk:** the bank is a linear string. It plays the target exactly, but the target can be wrong: no recording of a guitar this low was found, and the bank won't make
fret slap, a pick dragging on the winding or a string choking against the palm by itself. Those must be added as events, and they may be what makes a chug
sound crushing. If listening point 1 fails on "sounds like a synth", look at the pick and the contact first, not at the resonator.

## The strings

`python3 -I tools/bench/physics.py` prints this. Pitch from the tuning, scale 28 inches (a production nine-string has 28 [1]).

| String | Hz | Gauge, inch | Core, inch [E] | Tension, lb (N) | B | Partials to 5 kHz |
| --- | --- | --- | --- | --- | --- | --- |
| 9 C#1 | 34.65 | .100 wound* | .0226 | 17.5 (78) | 26.8e-5 | 84 |
| 8 F#1 | 46.25 | .074 wound | .0199 | 17.2 (76) | 16.3e-5 | 77 |
| 7 B1 | 61.74 | .056 wound | .0180 | 17.8 (79) | 10.5e-5 | 66 |
| 6 E2 | 82.41 | .042 wound | .0165 | 17.8 (79) | 7.5e-5 | 54 |
| 5 A2 | 110.00 | .032 wound | .0152 | 19.0 (85) | 5.0e-5 | 43 |
| 4 D3 | 146.83 | .022 wound | .0132 | 16.1 (71) | 3.4e-5 | 33 |
| 3 G3 | 196.00 | .016 plain | .0160 | 17.7 (79) | 6.6e-5 | 24 |
| 2 B3 | 246.94 | .012 plain | .0120 | 15.8 (70) | 2.4e-5 | 20 |
| 1 E4 | 329.63 | .009 plain | .0090 | 15.8 (70) | 0.7e-5 | 15 |
| 9 dropped to B0 | 30.87 | .100 wound* | .0226 | 13.9 (62) | 33.8e-5 | 86 |
| Bass F#0 (35 inch) | 23.12 | .145 wound* | .0274 | 25.6 (114) | 25.2e-5 | 108 |
| Bass B0 | 30.87 | .130 wound* | .0258 | 36.7 (163) | 13.9e-5 | 103 |
| Bass E1 | 41.20 | .105 wound* | .0232 | 42.7 (190) | 7.7e-5 | 93 |
| Bass A1 | 55.00 | .080 wound* | .0205 | 44.1 (196) | 4.6e-5 | 79 |
| Bass D2 | 73.42 | .065 wound* | .0189 | 51.9 (231) | 2.8e-5 | 64 |
| Bass G2 | 98.00 | .045 wound* | .0168 | 44.3 (197) | 2.1e-5 | 49 |

- Partials: `f_n = f1 n sqrt((1 + B n²) / (1 + B))`. Partial 10 of C#1 is 23 cents sharp, partial 40 is 309.
- Tension: `T = UW (2 L f)² / 386.4`, UW from a maker's chart [2]. * is beyond that chart or a bass string: UW = 0.1797 gauge².
- Stiffness: `B = π³ E d⁴ / (64 T L²)`, E = 200 GPa, d the core. Makers don't publish cores, so d is worked back from B in recordings (method in the script).
  **Trust B within a factor of about 1.5.** The gauges are my choice for even tension, not a maker's set.
- Two laws the engine should use, both seen on the recorded bass **[M]**:
  a fret multiplies B by 2^(fret/6) (B0 16.8e-5, two frets up 19.0; the law says 21), and slackening a string raises B as 1/f² (the same string from B0 down to E0:
  16.8 to 37.0e-5; the law says 37.3). So drop tuning must recompute B.

## Recordings

No raw recording of an 8-string or 9-string guitar with a clear licence turned up (Zenodo's own search, and web searches that covered Freesound and GitHub; Freesound's own search was not reachable). **The ninth string itself has
no reference.** What was found, for measuring only, kept outside the repository:

| Source | Licence | What | Lowest note |
| --- | --- | --- | --- |
| Black And Blue Basses 1.002 [3], `github.com/sfzinstruments/karoryfer.black-and-blue-basses` | CC0 1.0 | Two five-string basses, single notes: one with a pick and the bridge pickup, one with fingers | **E0, 20.7 Hz**: the low B physically tuned down. Also F#0, B0, C#1 |
| Guitar-TECHS [4], `zenodo.org/records/14963133` | CC BY 4.0 | Two players' six-string electrics, direct signal: open notes and palm mutes on every string | E2 |

The bass is close to ideal for our F#0 bass, and the nearest thing to the ninth string: the same pitch, a pick, a bridge pickup. Its scale, gauge and pickup are a bass's.
Not used: TapparSAW's own references, because IDMT-SMT-Bass is non-commercial with no derivatives (its guitar set was not checked) and the amp-training signals state no licence for the audio.
**Ask the owner** whether they can get ten minutes of a nine-string recorded straight into an interface: open and palm-muted ninth string, light to firm, single strokes and riffs.

What they measure **[M]** (`measure_refs.py`). Levels are 30 ms around the time given, against the first 50 ms:

| | 0.1 s | 0.3 s | Share over 1 kHz at the start, then at 0.15 s |
| --- | --- | --- | --- |
| Palm-muted low E string, frets 0 to 4, player 1 (5 notes) | -2.5 to -3.1 dB | -7.5 to -13.4 | -26 to -35 dB, then -44 to -55 |
| the same, player 2 (4 notes) | -4.4 to -5.8 | -11.8 to -16.5 | -33 to -38, then -46 to -49 |
| Picked bass, open B0 (8 strokes) | -0.3 | -0.5 | -28, then -51 |
| Picked bass, C#1 (8 strokes) | +0.3 | -0.2 | -30, then -43 |

| Fades, dB a second, around | 60 Hz | 175 | 375 | 750 | 1,500 | 3,000 |
| --- | --- | --- | --- | --- | --- | --- |
| Picked bass B0 to F#1 | 1 to 5 | 3 to 10 | 7 to 15 | 13 to 31 | 26 to 77 | unsure to 300 |
| Palm-muted low E string, player 1 | 12 to 29 | 27 to 65 | 42 to 94 | 127 to 213 | 71 to 413, unsure | - |
| the same, player 2 | 28 to 53 | 90 to 157 | 307 to 407 | 390 to 630 | 330 to 750 | - |

These players mute more gently at 0.1 s than the prompt's 7 dB and land around its 13 dB at 0.3 s. **Keep 7 and 13 as the default chug** (they come from metal playing **[Q]**) and
let palm depth run from about -3/-8 to -8/-17. The open guitar notes and the fingered bass's B were too noisy or too few to use for fits.

## The target, and how the bench string stands against it

`fade(f) = 3 + 22 k + 10 k²` dB a second, k = f in kHz, drawn through the bass rows above; plus TapparSAW's palm. The bank's C#1, measured the same way **[M]**:

| C#1 | 0.1 s | 0.3 s | Over 1 kHz: start, 0.15 s |
| --- | --- | --- | --- |
| Open | -1.8 | -4.6 | -5, -16 |
| Palm .3 | -4.2 | -9.8 | -7, -56 |
| Palm .6 | -5.7 | -13.1 | -10, -96 |
| Palm 1 | -7.6 | -16.5 | -15, -118 |

- The palm range already covers the target: about .6 to 1 is the chug. Its pitch factor below E2 is an extrapolation **[E]**.
- **The start is some 20 dB too bright** next to the recordings, and the muted highs then vanish too completely. The pick and pickup curves in the bench are placeholders. Fit them first.

## In the middle of a note

Loudest sample over 9 kHz, where the string has nothing, in dB under the note's peak **[M]**. The first stroke out of silence is the yardstick: a pick is a sharp thing.

| | (a) bank | (b) waveguide |
| --- | --- | --- |
| Quiet stretch of the note | -131 | -150 |
| First stroke, out of silence | -51 | -64 (a 1 ms push) |
| Picked again while ringing | -52, the same as a first stroke | -64 |
| Palm lands at once; over 5 ms | -105; -119 | -68; -78 |
| Bend of 2 semitones, steps of 128; of 32 samples | -111; -119 | not run; -138 |

- **Palm and bend:** change the bank's coefficients only, never its state. The sound stays continuous. Nothing here is a click.
- **Re-pick:** add the new stroke to the ringing state. Resting the pick for 2 ms first (26 dB off the old ringing) didn't change the click figure, but keep it: it sounds
  the gap a real pick makes, and it stops new and old partials from cancelling at random. TapparSAW instead crossfades to a second bank, which costs double for 30 ms.
- **Retuning every 32 samples costs nothing measurable** with a short series for sine and cosine (`Bank::move`): 1.16 % against 1.11 % for 18 strings.
- **A stroke** costs about 4 µs of a 2,667 µs block, without the pick and pickup curves.
- The hybrid was not run through these events. It has the waveguide's behaviour above its crossing.

| Bank at each rate **[M]** | 44.1 | 48 | 96 | 192 kHz |
| --- | --- | --- | --- | --- |
| C#1 and F#0, worst partial, cents | 0.0008 | 0.0007 | 0.0006 | 0.0005 |
| Worst fade error | 0.2 % | 0.3 % | 0.4 % | 0.8 % |
| Nine strings x 2 takes, AVX2 | 0.98 % | 1.02 % | 2.27 % | 4.02 % |

F#0 at 23.1 Hz is no special case for the bank: 108 partials, about the cost of C#1. The waveguide gets worse there (best 3, 13 and 28 cents rms).

## What to build

One `Bank` per string and take. `tools/bench/strings.h` has a working version; it is a sketch, not production code.

1. **State** `re, im` and coefficients `c, s` in separate aligned float arrays, four vectors at a time. Compute coefficients in double, or with the short series: at 192 kHz a
   sine that is off by a few millionths changes the fades (TapparSAW had to correct this in 1.17 **[Q]**).
2. **Room for 160 partials a string**: 108 for F#0, plus second planes. A held note swells because the string moves in two planes; TapparSAW doubles the first 20 partials a fraction of a
   hertz apart. That adds roughly 40 % **[E]**. The palm-muted chug can do without.
3. **Vectors:** 4 wide everywhere (SSE2, NEON), 8 wide with a run-time check. 4 wide alone is fast enough to ship first.
4. **A fixed grid of 32 samples, counted from the start of the stream and not from the host's block.** Retune, palm moves and dropping dead partials happen only there, and strokes split it at
   `sampleOffset`. The contract asks for the same bits at any block size; the bench drops dead partials at the end of a block and would break that. Fused and unfused arithmetic also differ in the last bit, so
   compare renders on one code path.
5. **Stroke:** level of partial n = pick place comb x pick corner x pickup comb x coil, then added to the ringing state from the zero of its swing.
   Frets move the partials along fixed places, as in TapparSAW's bass.
6. **Contact events on top**, each a short burst: pick click, palm thud, fret slap on hard low strokes, pick on winding. Build these before polishing the resonator.
7. **Pitch glide** on hard strokes (a slack ninth string starts sharp): a few cents through the same retune. Fit it to the CC0 bass.

## TapparSAW: take over, adapt, build new

All files MIT; carry the notice and record each reuse. Its code is dense and tied to its own parameters: port the ideas and constants, not the files.

| Part | Verdict | Why |
| --- | --- | --- |
| `Models.h`, `Modes` | **Adapt** | The same bank, proven. But 128 modes for both planes, and coefficients from a slightly long sine. Use the layout above |
| `GuitarString.h`, 40 partials | **Replace** | Ends near 1.5 kHz on C#1 |
| `palmLoss` | **Take over** | Loss grows with n², up to 1,000 dB a second: thump stays, brightness goes in 20 ms. Fitted to 400 muted notes **[Q]**, and in range of our recordings **[M]**. Refit the pitch factor under E2 |
| `handLoss` | **Take over** | A let-go string silent within 0.16 s **[Q]** |
| `GuitarPluck`, `tilt`, `combSigned`, fixed picking place | **Adapt** | Right shape: signed combs keep the pulse, wound strings darker. Constants are for six strings |
| `GuitarPickup::shape` | **Adapt** | Three pickups are needed, and scale and pickup places for 28 inches |
| Dice for each stroke in `Guitar::strike` | **Take over** | Neighbouring strokes differ in place, edge, level and each partial (3 to 6 dB up high **[Q]**). A fret keeps its own fixed character. Aim for 2 dB apart after the amp |
| `Guitar::shake` | **Adapt** | Treble dips and wears under a bending finger. Leads only |
| `GuitarBass.h`, `BassString` | **Adapt** | The best model in the repository: hand and pickup as two fixed places. Add F#0, B rising as strings slacken, and fades from the CC0 bass |
| `BassRig::bottom` | **Take over** | Clean under 130 Hz with a crossover that stays in step. For the tone engineer |
| `GuitarHuman.h` | **Adapt** | Keep the muted click behind a pickup, landing thud, winding scrape and rare buzz. Leave out squeaks except on real slides |
| `Effects.h`: gate, `ampFine`, `cabinet` | **Adapt** | For the tone engineer: gate before the drive, 4x oversampled amp with sag. Its gain and `tight` corner were set for E2 |
| `GuitarBody.h`, courses, acoustic kinds | **Leave** | No use here |
| `licks_116.txt` | **Idea only** | Tab that a script checks for playability. Our format is in CONTRACTS.md; whether its riffs may be reused is the owner's call |
| `realguitar.py`, `chugs116.py` | **Adapt** | Good measures, but pitch stops at 78 and 62 Hz and FFTs are short. `measure_refs.py` works at 20 Hz |
| Nine strings, contact events, second takes, strumming | **Build new** | Not there, or tied to its synth voices |

Lessons that cost TapparSAW rounds **[Q]**: fit to raw signals of players, not to sample libraries (so use the bass for physics, not for playing style); accents on driven riffs were three times too strong
at first; cutting a muted note at its written end sounds like a synth, so let the palm end it; a click behind a high-gain amp is what gives a model away.

## Not settled

- B, gauges and palm law for the ninth string are estimates until a recording exists.
- CPU on the owner's computer and on Apple Silicon isn't measured.
- The waveguide was a fair basic one (shared allpass coefficient, one-pole loss), not the best in the literature.
- Fades over 2 kHz in the recordings sink into their noise and are uncertain.

Sources: [1] en.wikipedia.org/wiki/Nine-string_guitar. [2] logosfoundation.org, "EverTune-Tension-Chart.pdf", unit weights; read through a summarising tool, spot-check before relying on it.
[3] its user guide and licence file. [4] its Zenodo record; Pedroza et al., ICASSP 2025.
