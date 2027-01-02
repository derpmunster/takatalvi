# Riff notes

The first three riffs, each with a bass line and a beat: why they are as they are, and the rules they follow. All are
original, written on paper and checked by script. The owner marked all three good on 2026-12-30 (`LEDGER.md`).
Read it before you write a riff; the steps are in [playbooks/riffs.md](playbooks/riffs.md).

| Riff | Feel | Idea |
| --- | --- | --- |
| **Murtuma** ("fracture"), the pick | 108 bpm, 4/4, half time | A figure that stops dead for the snare, and an answer that falls: tritone, fourth, flat second |
| Kiskot ("rails"), spare | 172 bpm, 4/4, snare on 2 and 4 | A stream of downstrokes with a stab every five eighths, so it never lands where the bar does |
| Routanousu ("frost heave"), spare | 78 dotted quarters a minute, 12/8 | One long note a bar, pushed higher each time: flat second, minor third, major third, tritone |

## Why Murtuma

- At 108 bpm the lowest string has time to speak. C#1 swings 35 times a second, so a sixteenth holds about five
  swings here and only three in Kiskot. The first listen should judge the sound, not a blur.
- It shows what listening point 1 asks about: tight mutes, half-open notes, one fully open chord, and hard stops.
  The snare on beat 3 is alone in bars 1 to 5 and bar 7, so the silence can be heard too.
- Its two-bar idea can be tapped (the figure) and hummed (the answer).

## Murtuma, fret by fret

Ninth string, sixteenths. `-` rings on, `.` is silence, `( )` is open, and bar 7 adds fret 3 on the eighth string.

    1  0 - - 0 | 0 - 0 - | . . 6 - | 5 - 1 -      the figure, the snare alone, the answer
    2  0 - - 0 | 0 - 0 0 | . . . 1 |(0)- - .      a shorter answer into the open root
    3  0 - - 0 | 0 - 0 - | . . 6 - | 8 - 7 -      the answer turns upward and hangs
    4  0 0 - 0 | - 0 0 - | . . 1 . | 0 - . .      the figure trips early, then nothing
    5  0 - - 0 | 6 - 0 0 | . . 5 - | 0 - 1 -      the answer pushes into the figure
    6  0 0 - 0 | 6 - 0 - | 5 - 0 0 | 4 - 3 -      no stop: a fret down between the chugs, the palm lifting
    7 (1)- - - | - - . . | . . . . | 0 0 - 0      one open chord, cut off; the snare alone
    8  0 - - 0 | 6 - 5 - | 4 - 3 - | 2 1 . .      down to the flat second, silence, and bar 1

## Rules used in all three

Later solos and patterns do have slides, bends and vibratos (D45, D49). The other rules still help.

- **Palm:** 0.8 to 0.95 for chugs, 0.6 for the first note of a figure, 0.3 where a pitch must be heard, 0 only two or
  three times in a riff. Chugs loosen as a phrase builds (0.7 in Murtuma bar 6), so the open chord is the end of a slope.
- **Accents:** 0.45 to 0.79. The middle 80% lies within 1 dB of velocity, because uneven accents were an earlier complaint.
- **Strokes:** down on eighths, up on the sixteenths between.
- **Lengths:** a mute before a rest is written an eighth long where it should die under the palm by itself, and short where the hand stops it.
- **No slides, bends or harmonics** in these three. Routanousu has one vibrato, in bar 8.
- **Bass:** the same pitches as the ninth string, from the two lowest strings. It leaves out one of most quick pairs and never rings into a rest.
- **Rests:** each riff's last bar has a real silence before bar 1 comes back.

## The library's first batch (2026-12-31)

Kept in short form in `tools/riffs/make_library.py`, which writes the riffs, their bass lines and beats, and the solos with
the bass under them. Change them there, not in `content/`. Original, written on paper, no tab, MIDI or recording looked up.

| Riff | Feel | Idea |
| --- | --- | --- |
| Laukka ("gallop") | 184 bpm, gallop | The melody rides on the last two beats, and the ground under it climbs |
| Jäänmurtaja ("icebreaker") | 84 bpm, breakdown | The same blow over and over; the silence after it is never as long as you expect |
| Nietos ("snowdrift") | 116 bpm, groove | A low call with a dead scratch in it, answered a little differently each time |
| Pyry ("snowstorm") | 156 bpm, tremolo | One cold melody with a raised seventh; the bass has a line of its own |
| Vino ("skew") | 148 bpm, 7/8 | Two steps and a stumble, with the tritone where the foot misses |
| Syvänne ("the deep") | 80 bpm, slow doom | The chord stays, two notes sink from it, and the major third sounds wrong |
| Naulain ("nail gun") | 132 bpm, chugs | Threes over a bar of four, until the bar runs out |
| Viima ("cold wind") | 200 bpm, straight | A melody over the open eighth string turns into wide chords. The only one at home on F# |

Solos: Kaiho ("longing"), slow, over Syvänne, and Viilto ("slash"), fast, over Laukka played twice.
Naulain was first at home on C#; since 2027-01-01 it is two semitones higher, on D# (the owner's wish).

## The second batch (2027-01-01)

Made the same way. Each fills a gap of the first: twelve eighths, five to the bar, a figure longer than half a bar, a melody, a clean guitar.

| Riff | Feel | Idea |
| --- | --- | --- |
| Railo ("crevasse") | 126 bpm, groove | A figure of seven sixteenths runs across the bars, until two chords stand still |
| Ahtojää ("pack ice") | 12/8, 100 dotted quarters a minute | Floes ride up on each other, each step higher, and all slide back |
| Tuisku ("drifting snow") | 176 bpm, hardcore beat | Chords push ahead of the beat; quick turns whirl up between chugs |
| Halla ("night frost") | 92 bpm, melody over chords | A sigh of three notes stays while the chord under it changes |
| Lohkare ("boulder") | 66 bpm, sludge | The lowest string is pushed out of tune by its own weight; the stops weigh as much |
| Hyrsky ("surge") | 5/4, 140 bpm | A wave climbs a step further in every bar before it breaks |
| Jännite ("voltage") | 118 bpm, machine | Only the jab on top moves, and the current cuts out |
| Tykky ("crown snow") | 76 bpm, broken chords | One more flake on the branch in each bar. The only clean one |

Solos: Kaarre ("curve"), slow, over Lohkare, and Kipinä ("spark"), fast, over Tuisku played twice. Kaarre was written again
on 2027-01-02: one arc over three octaves, because the owner wanted solos that reach further (D64).

## The third batch (2027-01-02)

| Riff | Feel | Idea |
| --- | --- | --- |
| Hanki ("snow crust") | 3/4, 126 bpm | The crust carries two steps and gives way under the third |
| Uhku ("water on the ice") | 98 bpm, strut | The third is major at the bottom, and everything around it denies that |
| Jyry ("rumble") | 168 bpm, thrash | Creeps up a half step at a time, and comes down in chords the same way |
| Kaiku ("echo") | 108 bpm, stabs | The hand plays its own echo, each time more muffled |
| Nuoska ("packing snow") | 9/8, 108 quarters a minute | Three even steps and a heavy one |
| Ukkonen ("thunder") | 120 bpm, proud | The melody climbs a step higher on every chord |
| Viiru ("streak") | 140 bpm, slurs | A turn of three notes moves about over a still low string |
| Pohja ("the bottom") | 56 bpm, the slowest | The chord lies there, and one note above it looks up and sinks back |

Solos: Liekki ("flame"), through the chords in wide steps, over Ukkonen played twice; and Hauras ("fragile"), few notes far apart, over Tykky.
Liekki was written again the same day: fewer leaps, phrases that breathe, still where the riff has its tune.

## The fourth batch (2027-01-02)

| Riff | Feel | Idea |
| --- | --- | --- |
| Puuska ("gust") | 200 bpm, blast beat, F# | Each chord is blown full for a bar; then the tune rises out of it |
| Kohva ("rotten ice") | 11/8, 138 bpm | Walking that looks safe, and a last step that is half a foot too long |
| Kide ("crystal") | 6/8, clean, F# | Open strings ring through every chord |
| Valkea ("white fire") | 132 bpm, old school, E | A pedal that never stops; the chord comes one stroke too early |
| Ruoska ("whip") | 152 bpm | The run is always the same, the crack never lands on the same chord |
| Sohjo ("slush") | 12/8, 96 quarters a minute, fuzz, F# | Every step sinks in; halfway the line climbs out and looks around |
| Kajo ("glimmer") | 104 bpm, wide chords, B | Two high notes shine through four chords, until the riff walks towards them |
| Kuilu ("chasm") | 88 bpm, breakdown | A blow, a long drop in silence, then octaves that fall |

Solos: Utu ("mist"), one rise from the middle of the neck to the top, over Kajo; and Kynsi ("claw"), in the holes of Ruoska, played twice.
A whole riff stays at fret 13 or below, or it has no room in the highest keys: Kuilu first had fret 15, and a test turned it down.

## The fifth batch (2027-01-02)

| Riff | Feel | Idea |
| --- | --- | --- |
| Virta ("current") | 112 bpm, kill switch | The hand only holds the chord, the thumb chops it up, and the bass goes on as if nothing had happened |
| Romu ("scrap") | 126 bpm, machine, F# | Short stabs with holes, and then a chord that is held at last. The switch went, at the owner's wish |
| Tahko ("grindstone") | 12/8, 174 quarters a minute, stomp | The stone turns evenly, the blade is pressed harder every time round |
| Häkä ("carbon monoxide") | 90 bpm, quiet, A | A half-muted line on tiptoe is easy to miss, until the same notes stand there as chords |
| Loimu ("blaze") | 194 bpm, a fast tune on the middle strings, G# | It keeps jumping back to the note it started from, and then only its chords are left |
| Louhi ("the mistress of the North") | 7/4, 120 bpm, slow steps | She comes a step closer in every bar, and never from where one looks |
| Uurre ("groove") | 104 bpm, strut, F# | The dead strokes are the riff, and the notes only say where they are |
| Hile ("hoarfrost") | 3/4, 96 bpm, clean, B | One string more opens in every bar, and the top one answers a step higher |

Solos: Utu and Kynsi again, Katko ("cut") over Virta, Särö ("crack") over Romu. All four used the kill switch at first. The owner wants it rare (D66): now it comes three times in Utu, and twice in Katko.
Under a burst of cuts the notes are long and few, and the preset is dry, because an echo fills the gaps.

## The sixth batch (2027-01-02)

| Riff | Feel | Idea |
| --- | --- | --- |
| Ahjo ("forge") | 116 bpm, threes over four | The blow never falls where the foot does, until the bar is nearly over |
| Hukka ("wolf") | 168 bpm, punk, F# | Two chords snap at each other, then the same pack in long strides |
| Riite ("the first thin ice") | 7/8, 126 bpm, clean, E | The last step of the bar is missing, and the top note floats over the gap |
| Tuoni ("the river of the dead") | 6/4, 76 bpm, doom | An oar goes in, the boat glides, the far bank comes a step nearer |
| Tiera ("snow under the boot") | 92 bpm, five, five and six | The walk gets used to the lump under one heel |
| Manala ("the world below") | 138 bpm, machine, squeals | Three knocks and a hole, and something screams behind the wall |
| Jotos ("a trek on skis") | 96 bpm, open chords, B | Two long strides and a look at the horizon, wider every time |
| Korpi ("the deep wood") | 3/4, 182 bpm, E, sixteen bars | A small tune runs between the trees, then the trees begin to move |

Solos: Säde ("ray"), bright and slow, over Jotos; and Hurme ("blood"), fast, over Hukka played twice.
The owner marked all of this batch good. On the switch: rarely, as a flourish that nobody expects.

## The seventh batch (2027-01-02), the last of the plan

| Riff | Feel | Idea |
| --- | --- | --- |
| Vyöry ("avalanche") | 142 bpm | The chord gets shorter in every bar and the chugs after it more, until nothing stands still |
| Kontio ("bear") | 84 bpm, swagger with slides, F# | It looks clumsy, and then it is standing right there. The light flickers once, in bar 4 |
| Naali ("arctic fox") | 5/4, 168 bpm, E | It jumps back to the same hole after every step, then runs with a pack of chords |
| Ruska ("autumn colors") | 6/8, 84 bpm, clean, A | A leaf falls: the top note comes down a step in every bar, and the last step is half a one |
| Kaira ("ice drill") | 9/8, 145 bpm | The same turn again and again, biting at another depth each time |
| Salama ("lightning") | 184 bpm, thrash, E | Four fast strokes and a crack, then the line runs zigzag from string to string |
| Usva ("haze") | 72 bpm, wide chords, B | Three quiet notes after each chord, which turn out to be a chord too |
| Halko ("split log") | 118 bpm, F# | The axe falls, nothing happens, then two halves drop, one high and one low |
| Airut ("herald") | 136 bpm, gallop, A | The news is the same every time, the herald only stands a little taller |

Solos: Tuike ("twinkle"), slow, over Usva; Isku ("strike"), a tune on the half step above its root that answers itself in thirds, over Salama played twice; Havu ("evergreen"), half blues and half jazz, over Kontio; Taival ("the long way"), a march, over Airut played twice.
Isku and Taival go past the end of the six-string's neck, so they are heard on the nine-string; Havu and Tuike fit.
The owner marked all but Isku and Havu good; both were written again, Isku twice: calmer first, then with a melody of another kind, because it was too much like the other solos. Nuoska is good too. A busy riff wants a calm solo, and a solo may use notes outside the scale: half steps on the way, the sixth, the ninth, a minor third bent towards major.

## Drum files

`content/drums/NAME.drums` follows the renderer's pattern format (`bar.beat.tick drum velocity`) with `kick`, `snare`,
`hat` and `crash`. Drums are for judging riffs only and never ship.

## Likeness to known music

No tab, MIDI or recording was looked up, and no phrase was recognised as a particular song. The building blocks are
common property: the figure in Murtuma (strokes on sixteenths 1, 4, 5 and 7) and its chromatic fall from the tritone are
stock metal vocabulary, and so are five-eighth groups over 4/4 in Kiskot. The owner's ear decides.
Two phrases were changed while writing, because riffs came out too much alike, not because they resembled something else:
Routanousu first had Murtuma's falling answer, and Kiskot bar 7 first had Routanousu's climb.

## Checking

    python3 tools/riffs/check_riffs.py --render build/tools/takatalvi-render
    python3 tools/riffs/check_riffs.py --self-test
    python3 tools/riffs/check_riffs.py tools/riffs/testdata/unplayable.riff     # must fail

The limits for hands are judgements, written at the top of the script. The renderer accepts riffs that are too fast or
jump too far, so the script is the only guard against those.
