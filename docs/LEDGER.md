# Sound ledger

One entry per change of sound: what should move, what must not, before, after, kept or dropped. The owner's words are copied exactly. New entries go at the end.

History, never required reading. Each entry holds for its day: "nobody has heard it yet" in an older one was overtaken by the listening rounds below it. What was decided is in [DECISIONS.md](DECISIONS.md).

| Looking for | Entry |
| --- | --- |
| First levels, tuning, load, the two takes | 2026-12-29: first real chain |
| Pedals: levels, latency, load, known limits, what to listen for | 14 pedals and the two boards |
| Ticks on hard strokes | a digital tick on hard strokes |
| Amps, cabinets, machine layer; an amp changed under a ringing note | phase 3, the first parts joined |
| Cost of drawing, random mouse and key events | phase 3 in the window |
| Presets in numbers; tests that failed by chance; faults only a Mac has | presets and the keys of the bass; the first batch of presets |
| The owner on the look | Listening point 2 |
| The owner on sounds, preset by preset | the first round, then rounds two, three and four |
| Bends, slides, vibratos of real players; mud | round three |
| Riffs sent to the piano roll | riffs in FL Studio's piano roll |
| Riffs of the library: likeness, what the checker found, the owner's words, human dynamics | the library's first batch, batches two to seven, how solos move, and rounds five to fourteen |
| The kill switch, measured | the fifth and the sixth batch |
| The six-string: levels, tone of its pickups, tuning, its presets | the six-string |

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

## 2026-12-30: phase 3, the first parts joined, measured only

| | Result | Target |
| --- | --- | --- |
| Today's sound at the defaults | the same samples | the same |
| Natural harmonics, distance from the true pitch | up to 0.91 cents | 1 cent |
| Vibrato | 5.36 Hz, 23 to 37 cents, from 0.35 s on | |
| Level of the pickups and bass hands against the default | within 0.56 dB | |
| Level of the 4 amps on riffs / power chords / single notes | within 1.08 / 2.7 / 3.6 dB | 1.5 dB on riffs |
| Latency of every amp and bass rig | equal | equal |
| Worst false tone of the new amps and the small cabinet | -60.3 dB / -55 dB | -60 dB, missed by the cabinet |
| An own cabinet against the exact calculation | -133 dB | |
| Machine layer: pitch, and level at 0.5 | 0.002 cents, -0.38 to +1.09 dB | 1 cent, 1.5 dB |
| 12 settings on one riff: loudness / highest true peak | -11.5 to -13.6 LUFS / -1.49 dBTP | |
| CPU of the whole at 48 kHz: two takes / four takes | 4.8 to 8.6 % / 14.3 % of a core, without pedals | 25 %, with six pedals |
| Same bytes at every block size, with every change of kind, board and controller | yes | yes |

- The small cabinet reads -55 dB because it cuts the 5 kHz test tone itself, not because it adds more.
- Slap and pick scrapes have no recording to compare with. They follow descriptions only.
- Artificial harmonics sound a partial of the open string, whatever key is held.

**An amp that is changed under a ringing note** was too loud at first, 1.0 dB on average in the first 10 ms (worst 3.2). Three things were tried. All followers of the level catch up in a hurry while nobody hears the amp yet: 0.7 dB. The new amp runs unheard for 40 ms instead of 8: 0.7 dB, no better, and dropped. The last follower found, the one that gives a stroke its front, hurries too: 0.2 dB (worst 2.2). Kept, and the change still takes 20 ms.

## 2026-12-30: phase 3 in the window, measured only

| | Result |
| --- | --- |
| Play view, one picture at 1180 by 692 / 2.5 times that: still | 2.2 / 5.0 ms |
| The same with nine strings swinging | 2.5 / 8.4 ms |
| Riffs view, whole / while a riff plays, at 200 % | 4.5 / 0.02 ms |
| Pictures drawn while nothing moves | 0 |
| 10,000 random mouse, key and host events, 120 runs | nothing hangs |
| The same strum by mouse and by controller | same times, force within 2e-7 |
| 3 riffs as MIDI against the riff player | same pitches and techniques, 0 samples apart, force within 0.003 |
| Window opened and closed 100 times in the stand-in FL Studio (Windows, under Wine) | 0 KB kept |

- The random events found a real hang: a strum key over a string that the window had let ring. Fixed, with its own test.
- Lightly muted notes need a harder stroke as MIDI, up to 0.8 dB. Slides on higher strings may be picked again.

## 2026-12-30: presets and the keys of the bass, measured only

| | Result |
| --- | --- |
| The first preset against the defaults, whole render | the same bytes |
| Two macros turned against their parameters turned by hand, 100 blocks | 1.2e-7 apart |
| 300 random choices of presets and macros while it plays: allocations / loudest sample | 0 / 0.84 (effect 0.99) |
| A preset saved, read and played by another plugin | the same bytes |
| 96 storms of 10,000 events with `keys_play` changing | nothing hangs |
| Window opened and closed 100 times on the stand-in FL Studio, before presets | 0 KB kept |

- **The Mac's window test** was wrong, not the window: macOS sent the real pointer's place in the middle of the test's drag. With that pointer parked and its messages left out, 20 of 20 runs pass on a Mac, and `main` is green on both systems.
- The test that a controller learns failed once on a busy computer. It waited a fixed 40 ms for a clock that a thread of JUCE's drives. It now waits until the clock has come.

## 2026-12-30: the first batch of presets, measured only

| Eleven presets, each on the riff of its group | Result |
| --- | --- |
| Loudness | -12.9 to -12.5 LUFS |
| Highest true peak | -1.5 dBTP |
| The two most alike in a group (3.0 is the least allowed) | 4.6 |
| The weakest of 88 macros, from end to end (1.0 is the least allowed) | 1.0 |
| Four presets moved towards the bands of the tone study, average distance before and after | 8.3 to 4.3, 4.2 to 1.6, 7.1 to 5.2, 5.0 to 2.9 dB |

- Nobody has listened to them. The numbers say that they differ and are equally loud, not that they are good.
- The pick position did nothing in the renderer when it was turned with `--set` or a macro, and `palm_depth` did nothing to a riff anywhere. Both fixed.
- **Tests that failed by chance, not the plugin:** the board test on Windows looked whether all changes were over while the random playing had just begun one (3 to 4 in 100 block ends). It now lets the engine settle first. Two test programs at once could share a folder of presets; each has its own now.
- With the presets in: strict plugin test passes on both VST3s, the Windows version passes all 87 checks of the stand-in FL Studio under Wine with 0 KB kept per window, and the address and undefined-behaviour checks find nothing in the preset, plugin, render and allocation tests.
- **Two faults that only a Mac has**, in phase 3 since before the presets: a comparison of `size_t` with `uint64_t`, and our `ui/Strings.h`, which a Mac takes for the system's `strings.h`. `tools/mac_types.py` finds both kinds on Linux in a minute.
- **Two more on the Mac:** Ctrl and an arrow strummed the guitar, though those keys are the system's there. Fixed. The test for clicks during 1000 changes compared two random performances, and another compiler draws them in another order. In 40 such runs the 1507 breaks that the detector finds come at any time after a change (chi-square 13.0, limit 19.7), so they are edges of the distorted sound and not ours. The test now asks whether breaks gather at one time after a change; it notices 10 clicks planted in 1000 changes.

## Listening point 2: the look

2026-12-30, the owner's words: "Frost engraving, but let's shape the guitar closer to the shape of a skull".

Then, the same day: "I like the look, let's make it manga/anime-like", "We could animate the string when it is playing as well. And have anime lightning effects as a toggle there too.", and after a video of it: "Looks great!" On the sound: "good starting point I will listen more and we can fine tune the sound with a listening page for the presets, riffs, licks, and solos."

| Manga ink and lightning | Result |
| --- | --- |
| Every string struck 25 times a second for 4 s: large bolts, the least time between two | 12, 0.35 s |
| The same with a palm on the strings | 5, 0.7 s |
| Drawn in ten seconds of silence | nothing |
| One string that swings with the lightning off: what is drawn again | 536 by 18 of 1180 by 424 points |
| A picture with nine strings that swing, at 1 and 2.5 times the size | 5.6 and 21 ms, on one slow core without a graphics card |
| An instrument that is shown for the first time | 55 to 165 ms, once |
| Four licks and three solos: `check_riffs.py` | all pass |

## 2026-12-30: the first round on the listening page, the owner's words

Marked good without a word: all three riffs, all three bass lines, all four licks, and the presets Kaivos, Kallio, Kaukovalo, Kuura and Tunturi.

| What | Mark | Words |
| --- | --- | --- |
| Ensilumi | good | "Very good base sound" |
| Pakkasyö | tune | "The filter has some hollow overtunes, which are audible at sound initiation, let's work on that" |
| Jääsaha | tune | "there are a couple of louder chords that sound maybe too muddle" |
| Hautakivi | tune | "The hollow edge needs tuning down a bit, sounds too "tube convolver"-like" |
| Sulatto | good | "Maybe tune the initial hit a bit lower, so on shorter notes, we get more musicality" |
| Vika | good | "good" |
| Kajastus | good | "good, maybe a crescendo/climax portion would be good to add" |
| Terä | tune | "Musicality here is a concern as it stands alone, next listening, accompanying chords" |
| Huurre | none | the same |

Afterwards: "a lot of the guitar presets had quite a hollow sound. Let's get some beefier and differently EQ:d examples out there as well", and then "DOn't get me wrong, that hollow sound is very present in metal, just there are other sounds as well. We don't need to "fix" those presets, just need more variance."

What the hollow sound is, in numbers: the presets called hollow have 2 to 2.5 kHz at -8.3 to -8.4 dB of the whole and a valley of -18 to -28 dB between 630 and 1600 Hz. Ensilumi, which was liked, has -15.4 and -14.7 to -20.3 dB. The closed four alone has 7 dB less at 800 Hz than at 2.5 kHz (third octaves). The new old four has 1 dB more, and the fifteens 4 dB more.

Known and small: recorded as an impulse with the microphone at place 0.8 and distance 0.8, the "Boxy" cabinet comes out 1.03 dB louder than the closed four, where the test's limit is 1 dB. It was found when the cabinets got new numbers. The test holds the places it held before, and each of the five cabinets at the default place.

## 2026-12-30: riffs in FL Studio's piano roll

| What | Result |
| --- | --- |
| Murtuma sent to the piano roll and played from it by the stand-in FL Studio, against the riff key with its bass line turned down | 0.75 dB apart on average over 58 sixteenths, 2.2 dB at the most. Two performances of one riff are never the same |
| The same notes against the riff player inside the core | 0 samples apart, palm 0, force 0.002 at the most |
| A palm mute by colour, its last 0.2 s against the first | -13.1 dB; the plain colours 0.8 dB, both |
| A note bent two semitones by a slide in the twelfth colour, against its own pitch before | 2.3 to 5.1 cents flat in nine runs. The first form of this check took a hard stroke's pitch against the tuning, and one run of three on Windows was 12.8 cents sharp against a limit of 12: a hard stroke is sharp at first, by design |
| Default render of Murtuma with its bass | the same samples as before |

## 2026-12-30: listening page, round two

Good without a word: Vaara, Järkäle and Palo.

| What | Mark | Words |
| --- | --- | --- |
| All presets in a row | good | "good variance, next listen; let's do two short patterns, one high one low. with relative keys for keys and bass with bass of course being lower register overall" |
| Mursu | tune | "not sure, we need 3 varied patterns suited for each preset to get a better grasp of its utility" |
| Suo | tune | "more varied patterns for this one to hear its utility" |
| Kelo | tune | "the slap like element is a bit too hollow, round out" |
| Rakka | tune | "is that reverb or release decay that makes things muddled, in any case; resolve, make it less muddled together" |
| Hiisi | tune | "the noise punch at the start of each not is a bit too strong, let's work on making the sound a bit livelier/warmer too" |
| Kajastus | tune | "more human touch to longer sustains, add vibratos or some kind of human sounding flourish, but subtly" |
| Terä | tune | "the end, make it more human like with the fast movement with the dip to lower registry" |
| Huurre | tune | "end is ok, the whole solo, sounds like being played on a keyboard, which we want to avoid. more human touches to longer sustains, the finger is on the string, usually it does something rather than just pressing down to hold" |

What was changed, measured. Nobody has heard it yet. Attack is the first 30 ms of a stroke, against the level of the note 70 to 150 ms in.

| What | Result |
| --- | --- |
| Hiisi, attack on Murtuma, with the machine's noise 0.08, 0.02 and 0 | 1.2 to 2.4 kHz: -1.9, -6.0 and -10.2 dB; 2.4 to 4.8 kHz: -2.6, -7.4 and -14.8 dB. It is 0.02 now, and the middle is up |
| Rakka, how fast a note is gone after it is let go | 60 dB down after 50 ms, before and now. It has no reverb pedal. What blurred was drive: chords without a hole between them, with most of their energy over 1.2 kHz |
| Rakka, its body on open chords | 300 to 600 Hz from -15.4 to -7.0 dB, 2.4 to 4.8 kHz from -3.6 to -7.4 dB |
| Kelo | closer to Ensilumi than before, 3.2 where 3.0 is the limit |
| A bend of 200 cents over 0.5 s | 105 cents halfway, 200.0 on arrival, 0.1 after going back |
| A vibrato of 60 cents on top of a bend | starts at the bend's pitch, 64 cents wide |
| Touch 1 on a long note | 0.8 cents of movement at first, 30 later; touch 0: 0.3 |
| One take against two | 0.6 LU louder |
| Default render of Murtuma with its bass | the same samples as before |
| Six-string chords through the machine layer | 0.89 % of a core alone, 1.75 % with every other test running beside it, over the limit of 1.5. The test passes when the machine is not crowded |

The check that a window opens and closes 100 times without a leak failed once on the Mac, with 28 KB kept each time against a limit of 20: the memory went from 29.7 to 34.2 MB in the first fifty windows and stayed there for the last fifty, and Apple's `leaks` found none. It had failed so on an earlier run too, with 48. The limit is the same; when it is passed, a second hundred is measured, where a real leak goes on.

### Listening page, round three (2026-12-30)

| Item | Verdict | The owner's words |
| --- | --- | --- |
| All presets | tune | "Suo is a bit too muddy with the distortion, same for Jääsaha. Kuura, too much reverb. Other than that I liked the presets" |
| Hiisi | good | "With the band sealed it, really hard to tell without hearing these in a mix" |
| Järkäle | good | "The last segment is a little bit too drawn out. This preset definitely has its uses, though" |
| Kelo | tune | "Sounds good with chords and high volume, let's subtly tune the slap down a bit, on the second segment it sound a bit comical" |
| Mursu | good | "Much better, we could still work on the character of the sound a bit" |
| Palo | good | "Good to go, longer sustained single notes, need a small dose of human flair/attitude/character" |
| Rakka | tune | "The solo needs more character/human vibe, the last segment is the best. Hard to say on the first bit as there is only accompanying drums" |
| Suo | tune | "The first segment sounded too muddy, the solo, lacks character and human element" |
| Vaara | good | "Best sounding preset so far" |
| Huurre | tune | "Work needs to be done on getting the slides natural sounding, longer sustains could use a bit of vibrato/character" |
| Kajastus | none | "The slides are not natural sounding yet, best one is around 0:21, and the high slides in general sound better at the end" |
| Terä | good | "Still some fine tuning to do on the lower registry slides" |

What was changed, measured. Nobody has heard it yet.

| What | Result |
| --- | --- |
| Players in recordings, bends | the note stands 40 to 200 ms at its fret, the bend takes 200 to 300 ms, is fastest at a third of the way and creeps up to the pitch; back in 80 to 120 ms. Ours took 140 ms at once, evenly |
| Players, slides | step by step, 40 ms a fret for one or two frets and 27 for seven; 500 to 2500 Hz falls by 6 to 10 dB. Ours lost nothing; now 4.2 dB over four frets |
| Players, vibratos | 5 to 5.5 Hz, 25 to 60 cents, slow up and fast down. Ours were 20 to 30 cents |
| Mud: how much of a low power chord at 250 to 800 Hz is neither note's partial | Suo -6.6 and Jääsaha -6.2 dB, every other preset -10.5 or lower. Now -11.8 and -9.8. Jääsaha did not get lower without losing the pedal's character |
| Mursu | a light overdrive before the amp: 2.4 to 4.8 kHz from -42.5 to -20.8 dB; mud -11.1 dB |
| Kelo against Mursu | 3.8 apart, limit 3.0. Mursu against Jääsaha is the closest new pair, 3.2 |
| Slides, over 9 kHz | the first version of the new slide clicked, -58.5 dBFS, louder than a pick stroke. The test found it: the fret's damping went in steps. Now -75.8 |
| Tests changed | halfway through a bend 143 cents is expected instead of 100, and touch moves a note 25 to 60 cents instead of 12 to 40, both from the recordings. The machine layer is compared with the string over three turns instead of one, with the same limit |
| Default render of Murtuma with its bass | the same samples as before |

### Listening page, round four (2026-12-31)

All 15 items of the round are "good", without a word: Suo, Mursu, Kelo, Rakka, Palo, Järkäle, Vaara, Hiisi, Jääsaha, Kuura, all presets in a mix, Kajastus, Terä, Huurre and the Kiskot solo.

The stand-in FL Studio failed once on Windows: "Mod Y is the picking position" compared one stroke near the bridge with one near the neck, 18.6 and 18.2 % of the sound high up, where the run before had 22.6 and 17.2. The strokes are different every time. It compares eight of each now, with the same limit, and also says which way round they have to be.

Another check of the same host failed once on Linux: the pitch of the bass's lowest note, through a driven amp. In 180 tries one reading was 26 cents off and one 19, the rest within 7. It takes the middle one of three readings now, with the same limit of 20 cents: in 240 tries one was 17 off, the rest within 6.

### The library's first batch (2026-12-31)

| What | Found |
| --- | --- |
| 8 riffs, their bass lines and beats, 2 solos: `check_riffs.py` | all pass. The first drafts did not: most did not lead back to bar 1, four had shifts too fast for the hand, and Pyry's bass had a seventh against the guitar |
| Likeness between riffs, mean of rhythm and melody, 0 to 1 | the closest new pair is Kiskot and Laukka, 0.30. The closest pair before was Kiskot and Murtuma, 0.31 |
| Bass check changed | it knew only basses under the ninth string. Under a higher string the bass has to play the same note octaves lower, and a bass with a line of its own must not grate (no second, seventh or tritone) against the guitar's lowest note. On the ninth string it is as strict as before |
| Heard by a person | no. On round five of the listening page |
| In every key, as the riff player plays them (2027-01-01) | in Vino, Syvänne and Viima one chord or note was held right up to a jump further than the hand reaches, so the hand let it go by force. It now lifts 50 ms before, in `make_library.py`; the listening page still has the versions before that. Viima is at home on the eighth string: keys below its root have no room there and play it an octave up |

### Listening page, round five (2026-12-31): the first batch

| Item | Verdict | The owner's words |
| --- | --- | --- |
| Laukka | needs tuning | "fast moving bass parts need more natural playing, varying dynamics to picks, maybe even a slide or two," |
| Jäänmurtaja | good | "Fine tune dynamics to more human and we're good to go" |
| Nietos | good | "Fine tune dynamics to more human and we're good to go" |
| Pyry | needs tuning | "some of the pauses feel a bit abrupt, if we have those, maybe make them a bit longer and less frequent so they seem more intentional, work on dynamics" |
| Vino | good | "Fine tune dynamics to more human and we're good to go" |
| Syvänne | good | "good to go, myabe find a way to "liven up" the long sustains subtly" |
| Naulain | good | "tune just a little to not sound too robotic, some subtle groove and more human dynamics, but very finely" |
| Viima | good | |
| Kaiho | good | "Fine tune dynamics to more human and we're good to go" |
| Viilto | needs tuning | "Sounds a lot like a chiptune synth. Too robotic, increase groove and human feel with dynamics" |

### The first batch, second version (2027-01-01), round six of the page

What was robotic, measured: the accents were all within 0.8 dB of force, and the time was exact but for the take's own few milliseconds.

| | Before | After |
| --- | --- | --- |
| A bass struck with accent 0.1 to 0.9, in the mix's master | 15.3 to 15.5 dB below full | the same: rig and master even it out. So a bass's dynamics have to come from the palm, dead notes and lengths |
| Level of the same note, bass: Laukka, Jäänmurtaja, Nietos, Pyry, Vino | 0.8, 1.0, 1.2, 0.9, 0.8 dB apart (one deviation) | 1.7, 1.8, 1.8, 1.4, 1.4 |
| Brightness of the same note, bass, same order | 0.30, 0.38, 0.56, 0.31, 0.33 octaves | 0.61, 0.76, 0.62, 0.54, 0.48 |
| The same for the guitars | 0.8 to 2.5 dB | 1.0 to 2.3 dB: high gain evens force out. What changed there is the palm, the time and hammered or pulled turns |
| Time | on the grid | up to 6 to 31 ms behind it, by riff (`FEEL` in `make_library.py`) |

Laukka's bass has a part of its own with two slides. Pyry has one pause of a beat instead of three short ones. Syvänne's chords shake by 14 to 18 cents, with a soft high note over them. Viilto is written again, without the even broken chords, and played with Kaukovalo instead of Rakka. Viima is unchanged. **Not heard yet.**

| Found on the way | |
| --- | --- |
| Riff player and renderer | a note that ends where another starts could be let go after that stroke instead of before it, by a rounding error, once lengths were no longer halves and quarters. Both round the last digits away now. Default render of Murtuma with its bass: the same samples |
| As MIDI | a soft stroke with a light palm comes out harder in a file (up to 2 dB in the first draft of Pyry), so the script strikes those a little harder itself: under 1 dB now |

### Listening page, round six (2027-01-01)

Good, without words: Laukka, Jäänmurtaja, Nietos, Pyry, Vino, Syvänne, Kaiho, Viilto. Needs tuning: Naulain, "let's try bring this 2 keys up".

### The second batch (2027-01-01), round seven of the page

Naulain is read as two semitones higher: home on D#1, chugs at fret 2 of the ninth string, the highest notes on the strings above. Two strokes became rests, because the hand has to move where it was open before.

| New | Played with | Guitar alone against the mix, LU |
| --- | --- | --- |
| Railo | Pakkasyö | -2.5 |
| Ahtojää | Palo | -3.4 |
| Tuisku, and the solo Kipinä over it | Hautakivi, Kaukovalo | -2.6 |
| Halla | Ensilumi | -2.3 |
| Lohkare, and the solo Kaarre over it | Suo, Palo | -1.9 |
| Hyrsky | Rakka | -2.4 |
| Jännite | Vika | -3.0 |
| Tykky | Kuura | -2.2 |

For comparison: Pyry -2.2, Vino -2.6, Naulain now -2.8. Most alike of all pairs with a new one (`check_riffs.py`, 0 to 1): Naulain and Railo, 0.32; Kiskot and Murtuma have 0.31. No likeness to known music was noticed while writing, and none was looked up. **Not heard yet.**

### Listening page, round seven (2027-01-02)

Good, without words: Naulain, Railo, Ahtojää, Tuisku, Halla, Lohkare, Hyrsky, Jännite, Tykky, Kipinä. Needs tuning: Kaarre, "Let's change the melodic reach here, the musical variance in our solos needs to be wider".

### The third batch (2027-01-02), round eight of the page

How far the solos reach, by `tools/riffs/solo_reach.py`. Reach: semitones between the lowest and the highest note. 80%: the same without the outer tenths. Leaps: steps of a fifth or more.

| Solo | Reach | 80% | Leaps | Widest |
| --- | --- | --- | --- | --- |
| The seven before, without Kaarre | 14 to 25 | 8 to 19 | 0 to 7% | 5 to 11 |
| Kaarre, before | 17 | 13 | 3% | 7 |
| Kaarre, now | 36 | 27 | 22% | 27 |
| Liekki, new, over Ukkonen | 37 | 27 | 35% | 29 |
| Hauras, new, over Tykky | 26 | 20 | 56% | 12 |

So the owner heard right: every solo lay within about an octave and moved by steps. New solos are measured with the script first. The older ones were marked good and stay.

Riffs: Hanki (Tunturi), Uhku (Kelo), Jyry (Jääsaha), Kaiku (Rakka), Nuoska (Mursu), Ukkonen (Palo), Viiru (Vaara), Pohja (Järkäle). Guitar alone against the mix: -2.2 to -3.6 LU, as in the batches before. Most alike: Jännite and Jyry, 0.33, for their even eighths; in melody 0.04. **Not heard yet.**

### Listening page, round eight (2027-01-02)

Good, without words: Kaarre (the new one), Hauras, Ukkonen, Uhku, Jyry, Kaiku, Viiru, Hanki, Pohja. No mark: Nuoska. Needs tuning: Liekki, "sounds too cacophonic and machine-like".

### The fourth batch (2027-01-02), round nine of the page

Why Liekki was cacophonic, by `tools/riffs/solo_reach.py`. It was not the harmony: only 6% of its time lay a semitone, a major seventh or a tritone from the riff, less than in Kaarre (11%) and Kipinä (18%), both good. It jumped too often for its tempo, and four bars repeated one rhythm.

| Solo | Strokes | Reach | Leaps | Leaps a second | Slurs | Verdict |
| --- | --- | --- | --- | --- | --- | --- |
| Liekki, before | 93 | 37 | 35% | 0.99 | 26% | too cacophonic |
| Hauras | 28 | 26 | 56% | 0.59 | 14% | good |
| Kaarre | 37 | 36 | 22% | 0.28 | 30% | good |
| Liekki, now | 56 | 34 | 5% | 0.09 | 52% | not heard yet |
| Utu, new, over Kajo | 27 | 27 | 19% | 0.27 | 37% | not heard yet |
| Kynsi, new, over Ruoska | 66 | 30 | 11% | 0.28 | 36% | not heard yet |

Riffs: Puuska (Jääsaha), Kohva (Vaara), Kide (Kuura), Valkea (Hautakivi), Ruoska (Pakkasyö), Sohjo (Suo), Kajo (Tunturi), Kuilu (Sulatto). Puuska, Kide and Sohjo are at home on F#, Valkea on E, Kajo on B: until now all but Viima and Naulain were on C#. Guitar alone against the mix: -2.1 to -3.3 LU. Most alike: Ahtojää and Sohjo, 0.36, for their shared swing; in melody 0.10. **Not heard yet.**

### Listening page, round nine (2027-01-02)

Good, without words: Puuska, Kohva, Kide, Valkea, Ruoska, Sohjo, Kajo, Kuilu, and the new Liekki. Still no mark: Nuoska. Two need tuning (names replaced, see rule 13 in `CLAUDE.md`):

- Utu: "Let's have some solos that stutter and use a custom on/off switch in a guitar, want major [a game composer] vibes"
- Kynsi: "take inspiration from [an industrial band], other industrial iconic solos for this one"

### The fifth batch (2027-01-02), round ten of the page

**The kill switch** (D65). Measured on a held note: with a dry preset the gap is silent, more than 100 dB down within a few ms; in Utu, with its echo, it is 12 dB down and the echo fills it. The default sound is the same, sample for sample (`15620e9fc716`).

| Solo | Strokes | Reach | Leaps a second | Slurs | What changed |
| --- | --- | --- | --- | --- | --- |
| Utu, again, over Kajo | 43 | 39 | 0.22 | 40% | The hand holds long notes, the switch makes the rhythm: first at the ends of phrases, then denser up to 32nds |
| Kynsi, again, over Ruoska | 66 | 36 | 0.20 | 18% | Four notes that come back, each time with another mistake in them, over a machine that tears at the end |
| Katko, new, over Virta | 37 | 25 | 0.00 | 27% | One rhythm on the switch is the tune, and the notes under it change |
| Särö, new, over Romu | 30 | 29 | 0.07 | 20% | Few notes, bent until they break off |

A long note had died away before the densest stutter came: in Utu and Katko such a note is struck again at the half bar.

Riffs: Virta (Sulatto), Romu (Vika), Tahko (Mursu), Haka (Ensilumi), Loimu (Rakka), Louhi (Tunturi), Uurre (Kelo), Hile (Kuura). Virta and Romu use the switch. Guitar alone against the mix: -2.3 to -3.5 LU. **Not heard yet.**

### Listening page, round ten (2027-01-02)

Good, without words: Virta, Louhi, Häkä, Tahko, Uurre, Loimu, Hile. Still no mark: Nuoska. Needs tuning:

- Utu: "The on/off needs to be more rapid, machine like stutters."
- Kynsi: "Musicality of the solo needs to be more uplifting/aggressive. not all solos need a kiillswitch"
- Katko: "tone it down on the killswitch, doesn't need to be prevalent everywhere"
- Romu: "remove kill switch"
- Särö: "remove kill switch, what makes it unique is that it is rare"

### The sixth batch (2027-01-02), round eleven of the page

**Why Utu did not stutter like a machine.** Two reasons, both measured. Most cuts came two to four times a beat; now eight a beat is the slowest burst, twelve and sixteen follow. And Kaukovalo's echo filled them. Depth of a cut in the new Utu, its second half against the sound just before, median:

| Preset | Cuts under 20 ms | 20 to 30 ms | 30 to 40 ms |
| --- | --- | --- | --- |
| Kaukovalo, before | -9 dB | -10 | -12 |
| Vika, now | -37 | -60 | -75 |
| Rakka | -32 | -43 | -49 |
| Palo | -31 | -37 | -50 |

| Solo | Strokes | Reach | Leaps a second | Slurs | What changed |
| --- | --- | --- | --- | --- | --- |
| Utu, over Kajo (Vika) | 43 | 39 | 0.22 | 40% | Same notes, other cuts, another preset |
| Kynsi, over Ruoska (Rakka) | 103 | 28 | 0.16 | 30% | A new tune: three strokes, then a leap to a note that sings, higher in each of four throws. No switch |
| Katko, over Virta (Palo) | 49 | 27 | 0.03 | 43% | The switch in bars 8 and 16 only. Where it used to cut a held note there is a melody |
| Särö, over Romu (Rakka) | 30 | 29 | 0.07 | 20% | Same notes, no switch |
| Säde, new, over Jotos (Kaukovalo) | 30 | 28 | 0.05 | 43% | |
| Hurme, new, over Hukka (Palo) | 89 | 27 | 0.22 | 39% | |

Säde's last note was slid into at fret 23 and had died within a beat; it is struck now.

Riffs: Romu without the switch. New: Ahjo (Hiisi), Hukka (Jääsaha), Riite (Kuura), Tuoni (Järkäle), Tiera (Suo), Manala (Hautakivi), Jotos (Tunturi), Korpi (Vaara). Guitar alone against the mix: -2.1 to -3.2 LU. Most alike: Hukka and Valkea, 0.34, for their rhythm; in melody 0.02. **Not heard yet.**

### Listening page, round eleven (2027-01-02)

Good, without words: Riite, Tuoni, Korpi, Tiera, Manala, Säde, Jotos, Hurme, Hukka, Ahjo, Särö, Katko, Kynsi. Still no mark: Nuoska.

- Romu, good: "we can use the switch in select grooves, but use it as a flourish/to add excitement but unexpectly and not very often"
- Utu, needs tuning: "tone down the kill switch, but subtly, let the longer sustains remain with human touches like ascending vibrato per note"

**Utu, changed.** Long notes ring out. Each vibrato is wider than the one before, 25 to 70 cents. The switch comes at the ends of six phrases only (bars 3, 5, 7, 10, 12, 15). 39 strokes, reach 39, 0.11 leaps a second, 36% slurs. Still over Kajo, with Vika. **Not heard yet.**

## 2027-01-02: the six-string

Owner: "Let's also add a 6-string Humbucker pickup guitar to the lineup" (D67). What must not move: everything with the nine-string. The default riff with its bass has the same bytes as before the change, and so has Railo with five presets.

| | Result |
| --- | --- |
| Loudness of each open string | -25 to -26 dB, as the nine-string |
| 2 to 5 kHz: humbucker at the bridge / at the neck / one coil | -25.8 / -29.9 / -17.5 dB |
| Furthest from its pitch | -6.3 cents |
| All riffs, solos, licks, chords and patterns, rearranged | 104 files, 5,532 notes, none lost, 2 pairs out of a hand's reach |

High parts of some solos, such as Liekki and Hurme, lie an octave lower, where its neck ends.

Presets: Korppi (bridge, Crunch), Liito (neck, lead), Hopea (one coil, clean). Guitar alone against the mix: -3.3 to -3.6 LU. Shaped by measurement. **Not heard yet.**

### Listening page, round twelve (2027-01-02)

Good, without words: Korppi (with Valkea, Ukkonen and Loimu), Liito (with Liekki), Hopea (with Hile). So the three presets of the six-string and its sound are approved. Still no mark: Nuoska.

- Utu, needs tuning: "Remove 1/2 of killswitch"

### The seventh batch (2027-01-02), round thirteen of the page

**Utu.** The notes are the same. The switch comes in bars 7, 12 and 15, and no longer in 3, 5 and 10: 38 cuts instead of 74.

| Solo | Strokes | Reach | Leaps a second | Slurs | Clash |
| --- | --- | --- | --- | --- | --- |
| Tuike, over Usva (Kaukovalo) | 26 | 26 | 0.07 | 46% | 5% |
| Isku, over Salama (Rakka) | 77 | 27 | 0.53 | 27% | 19% |
| Havu, over Kontio (Liito) | 35 | 26 | 0.09 | 37% | 9% |
| Taival, over Airut (Kaukovalo) | 56 | 29 | 0.07 | 61% | 0% |

Riffs: Vyöry (Hiisi), Kontio (Suo), Naali, Salama and Airut (Korppi), Ruska (Hopea), Kaira (Vaara), Usva (Tunturi), Halko (Mursu). Guitar alone against the mix: -2.0 to -3.6 LU. Most alike: Vyöry and Virta, 0.35, for the long chord at the start; in melody 0.13. Vyöry was 0.41 at first and got denser chugs. **Not heard yet.**

### Listening page, round thirteen (2027-01-02)

Good, without words: Utu, Vyöry, Kontio, Naali, Ruska, Kaira, Salama, Usva, Halko, Airut, Tuike. Still no mark: Nuoska.

- Taival, good: "Very Finnish,"
- Isku, needs tuning: "too active and chiptune like, let's tone the enthusiasm down in some parts and have longer slides/sustaiins"
- Havu, needs tuning: "Make it more blues/jazz we need different musical tones"

Both written again, for round fourteen:

| Solo | Strokes | Reach | Leaps a second | Slurs | Pitches of twelve | Clash |
| --- | --- | --- | --- | --- | --- | --- |
| Isku, before (Rakka) | 77 | 27 | 0.53 | 27% | 7 | 19% |
| Isku, now (Kaukovalo) | 43 | 34 | 0.19 | 49% | 8 | 1% |
| Havu, before (Liito) | 35 | 26 | 0.09 | 37% | 6 | 9% |
| Havu, now (Liito) | 48 | 29 | 0.17 | 23% | 12 | 9% |

Isku: no run of sixteenths is left; seven notes are slid into, and half the bars have one or two strokes. Havu: offbeat eighths lie about 50 ms late, as a swing. **Not heard yet.**

### Listening page, round fourteen (2027-01-02)

Good, without words: Havu, and Nuoska, which had waited since round eight. Owner, after Nuoska: "Good to go".

- Isku, needs tuning: "too similar to other solos, switch it up with the melodies"

**Isku, a third time.** What no other solo has: no pitch outside natural minor with a flat second (the others all use the natural second, or the flat fifth), and a second voice a third below, in seven of sixteen bars. 54 strokes, reach 31, 0.29 leaps a second, 48% slurs, clash 9%. Most like it among the solos: Taival, 0.11. Still with Kaukovalo. **Not heard yet.**
