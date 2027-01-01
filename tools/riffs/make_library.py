#!/usr/bin/env python3
"""Writes the library's riffs that are kept in short form: content/riffs, bass, drums, solos and chords. Same letters as in make_patterns.py, and

    o7/2:1*8    the same stroke eight times

A riff counts in sixteenths, whatever its metre. The hand never strikes twice alike, so every accent is a little off, the same way each time
this runs. Files that were written by hand (Murtuma, Kiskot, Routanousu and the first solos) are not touched. All original.
"""
import random, re, sys
from pathlib import Path
import make_patterns as P

ROOT = Path(__file__).resolve().parents[2]
SAY = '# position string fret stroke palm length accent [articulation]'

# file: name, English, what it is and its idea, bpm, metre, root, bars, bass (None: under the guitar), drum bars, order of the drum bars
RIFFS = {
'laukka': ('Laukka', 'gallop', 'A gallop at full speed. The idea: the melody rides on the last two beats, and the ground under it climbs', 184, (4, 4), 'C#1',
  ['m0:2! m0:1 m0:1 m0:2 m0:1 m0:1 h7/2:2 m0:1 m0:1 h7/3:2 h7/2:2', 'm0:2! m0:1 m0:1 m0:2 m0:1 m0:1 h7/5:2 m0:1 m0:1 h7/3:2 h7/2:2',
   'm0:2! m0:1 m0:1 m0:2 m0:1 m0:1 h8/3:2 m0:1 m0:1 h8/2:2 h8/3:2', "Do8/5:4! Do8/3:4 m0:2 m0:1 m0:1 o8/2:4'",
   'm3:2! m3:1 m3:1 m3:2 m3:1 m3:1 h7/5:2 m3:1 m3:1 h7/3:2 h7/2:2', 'm5:2! m5:1 m5:1 m5:2 m5:1 m5:1 h7/7:2 m5:1 m5:1 h7/5:2 h7/7:2',
   'm8:2! m8:1 m8:1 h10:2 m8:1 m8:1 m7:2! m7:1 m7:1 h8:2 m7:1 m7:1', 'Po6:6! Po3:6 o3:2 o1:2'], None,
  {'a': 'K 0 2 3 4 6 7 8 10 11 | S 4 12 | H 0 4 8 12', 'b': 'K 0 4 6 7 | S 4 12 | H 0 4 8 12', 'z': 'K 0 6 | S 4 10 12 14 | C 0 6'}, 'aaabaaaz'),
'jaanmurtaja': ('Jäänmurtaja', 'icebreaker', 'A breakdown. The idea: the same blow over and over, and the silence after it is never as long as you expect', 84, (4, 4), 'C#1',
  ['m0:1! m0:1 r:1 m0:2 m0:1 r:2 Po0:3 r:1 m0:1 m0:1 o1:2', "m0:1! m0:1 r:1 m0:2 m0:1 r:2 Po0:3 r:3 o6:2'",
   'm0:1! m0:1 r:1 m0:2 m0:1 r:2 Po0:3 r:1 m0:1 m0:1 o3:2', 'Po1:4! r:2 m0:1 m0:1 Po0:6 r:2',
   'm0:3! m0:3 m0:3 m0:3 o1:2 o0:2', 'm0:3! m0:3 m0:3 m0:3 o6:2 o5:2',
   'm0:1! r:1 m0:1 m0:1 r:2 m0:1 m0:1 o10:2 r:2 o6:2 o3:2', 'Po0:10! r:2 o2:2 o1:2'], None,
  {'a': 'K 0 1 3 5 12 13 | S 8 | C 0 4 12', 'b': 'K 0 6 7 | S 8 | C 0 8', 'c': 'K 0 3 6 9 14 | S 8 | C 0 4 12', 'd': 'K 0 2 3 6 7 12 | S 8 | C 0 4 8 12', 'z': 'K 0 | S 12 13 14 15 | C 0'}, 'aaabccdz'),
'nietos': ('Nietos', 'snowdrift', 'A groove that leans back. The idea: a low call with a dead scratch in it, answered a little differently each time', 116, (4, 4), 'C#1',
  ['o0:3! m0:1 r:1 x0:1 o3:2 m0:2 o5:1 o6:1 o5:2 o3:2', 'o0:3! m0:1 r:1 x0:1 o10:2 m0:2 o8:2 o10:2 x0:1 x0:1',
   'o0:3! m0:1 r:1 x0:1 o3:2 m0:2 o6:1 o5:1 o3:2 o0:2', 'Do8/5:3! x0:1 Do8/3:3 x0:1 Do8/0:4 r:4',
   'o0:3! m0:1 r:1 x0:1 o8/3:2 m0:2 o8/5:1 o8/6:1 o8/5:2 o8/3:2', 'o0:3! m0:1 r:1 x0:1 o8/3:2 m0:2 o8/1:2 o8/0:2 o3:2',
   'o5:3! m5:1 r:1 x0:1 o8:2 m5:2 o10:1 o11:1 o10:2 o8:2', 'Po3:3! x0:1 Po5:3 x0:1 Po6:2 Po5:2 Po3:2 Po2:2'], None,
  {'a': 'K 0 6 8 11 | S 4 12 | H 0 2 4 6 8 10 12 14', 'b': 'K 0 4 8 | S 4 12 | H 0 4 8', 'z': 'K 0 4 8 | S 4 12 14 15 | H 0 2 4 6 8 10'}, 'aaabaaaz'),
'pyry': ('Pyry', 'snowstorm', 'A tremolo riff. The idea: one cold melody, every note a flurry, and the raised seventh pulls it round', 156, (4, 4), 'C#1',
  ['o7/2:1!*8 o7/5:1*8', 'o7/4:1!*8 o7/1:1*8', 'o7/2:1!*8 o6/4:1*8', 'o6/5:1!*8 o6/4:1*4 o6/2:1*4',
   'o7/5:1!*8 o6/4:1*8', 'o6/2:1!*8 o7/4:1*7 r:1', 'o6/5:1!*8 o6/8:1*6 r:2', 'o6/4:1!*7 r:1 o7/4:1*4 o7/1:1*4'],
  ['o5/2:2*8', 'o4/4:2*8', 'o5/2:2*8', 'o4/5:2*4 o4/4:2*2 o4/2:2*2', 'o5/5:2*4 o4/4:2*4', 'o4/2:2*7 o4/2:1 r:1', 'o4/5:2*7 r:2', 'o4/4:2*3 o4/4:1 r:1 o5/4:2*2 o5/1:2*2'],
  {'a': 'K 0 2 4 6 8 10 12 14 | S 2 6 10 14 | H 0 4 8 12', 'b': 'K 0 2 3 4 6 7 8 10 11 12 14 15 | S 4 12 | H 0 4 8 12', 'z': 'K 0 2 4 6 8 10 | S 4 8 10 12 14 | H 0 4'}, 'aaaabbbz'),
'vino': ('Vino', 'skew', 'Seven eighths. The idea: two steps and a stumble, with the tritone where the foot misses', 148, (7, 8), 'C#1',
  ['m0:2! m0:2 o6:4 m0:2 o5:2 o1:2', 'm0:2! m0:2 o7:4 m0:2 o6:2 o3:2', 'm0:2! m0:2 o6:4 m0:2 o5:2 o1:2', 'Do8/1:4! Do8/2:4 m0:1 m0:1 m0:2 r:2',
   'o8/8:2! m8/0:2 o8/7:4 m8/0:2 o8/5:2 o8/4:2', 'o8/8:2! m8/0:2 o8/10:4 m8/0:2 o8/7:2 o8/5:2', 'm0:2! m0:2 o6:2 m0:2 o9:2 m0:2 o11:2', 'Po6:6! Po5:4 Po1:4'], None,
  {'a': 'K 0 2 8 12 | S 4 10 | H 0 4 8 12', 'b': 'K 0 4 8 9 10 | S 4 | C 0 4', 'z': 'K 0 6 10 | S 4 10 12 | C 0 6 10'}, 'aaabaaaz'),
'syvanne': ('Syvänne', 'the deep', 'Slow doom. The idea: the chord stays and two notes sink from it, and it is the major third that sounds wrong', 80, (4, 4), 'C#1',
  ['Po0:12! o4:2 o1:2', 'Po0:8! Po1:8', 'Po0:12! o8/3:2 o8/2:2', 'Po6:8! o5:4~30 o4:4~30', 'Po0:12! o4:2 o1:2', 'Po8/3:8! Po8/2:8', 'o8/8:4!~35 o8/7:4 o8/3:4 o8/2:4', 'Po4:6! Po3:2 Po1:8'], None,
  {'a': 'K 0 10 | S 8 | H 0 4 8 12', 'b': 'K 0 6 10 | S 8 | C 0 | H 4 8 12', 'z': 'K 0 | S 8 12 14 | C 0'}, 'babababz'),
'naulain': ('Naulain', 'nail gun', 'Machine chugs in threes over a bar of four. The idea: the open note comes every third stroke, until the bar runs out', 132, (4, 4), 'C#1',
  ['m0:1! m0:1 o1:1 m0:1! m0:1 o1:1 m0:1! m0:1 o3:1 m0:1! m0:1 o1:1 m0:1! m0:1 m0:1 m0:1', 'm0:1! m0:1 o1:1 m0:1! m0:1 o1:1 m0:1! m0:1 o6:1 m0:1! m0:1 o5:1 r:4',
   'm0:1! m0:1 o1:1 m0:1! m0:1 o1:1 m0:1! m0:1 o3:1 m0:1! m0:1 o1:1 m0:1! m0:1 m0:1 m0:1', 'Do8/3:3! m0:1 m0:2 Do8/2:3 m0:1 m0:2 o1:2 r:2',
   'm0:1! m0:1 o8/2:1 m0:1! m0:1 o8/2:1 m0:1! m0:1 o8/3:1 m0:1! m0:1 o8/2:1 m0:1! m0:1 m0:1 m0:1', 'm0:1! m0:1 o8/2:1 m0:1! m0:1 o8/2:1 m0:1! m0:1 o8/8:1 m0:1! m0:1 o8/7:1 r:4',
   'm0:1! r:2 m0:1 r:2 m0:1 r:2 m0:1 r:2 o1:2 o3:2', 'Po0:3! m0:1 Po1:3 m0:1 Po3:4 r:2 o1:2'], None,
  {'a': 'K 0 1 3 4 6 7 9 10 12 13 14 15 | S 8 | H 0 4 8 12', 'b': 'K 0 1 3 4 6 7 9 10 | S 8 | H 0 4 8 12', 'c': 'K 0 4 6 10 | S 8 | C 0 6', 'd': 'K 0 3 6 9 12 14 | S 8 | H 0 4 8 12', 'z': 'K 0 4 8 | S 8 12 14 | C 0 4 8'}, 'abacabdz'),
'viima': ('Viima', 'cold wind', 'The fastest one, straight ahead. The idea: a melody blows over an open string and turns into wide chords. Its home is the eighth string', 200, (4, 4), 'F#1',
  ['m8/0:2! m8/0:2 o7/7:2 m8/0:2 m8/0:2 o7/5:2 m8/0:2 o7/3:2', 'm8/0:2! m8/0:2 o7/7:2 m8/0:2 m8/0:2 o7/10:2 m8/0:2 o7/9:2',
   'm8/0:2! m8/0:2 o7/7:2 m8/0:2 m8/0:2 o7/5:2 m8/0:2 o7/3:2', 'Do8/3:6! Do8/5:6 m8/0:2 m8/0:2', 'Do8/8:8! Do8/7:8', 'Do8/3:8! Do8/5:8',
   'o6/2:2! o6/2:2 o6/5:2 o6/2:2 o7/5:2 o6/2:2 o7/3:2 o7/5:2', 'o7/5:2! o7/3:2 o7/2:2 o7/3:2 Do8/3:4 Do8/1:4'], None,
  {'a': 'K 0 6 8 14 | S 4 12 | H 0 4 8 12', 'b': 'K 0 6 8 14 | S 4 12 | C 0 8', 'z': 'K 0 4 8 | S 4 6 12 14 | C 0 8'}, 'aaabbbaz'),
}

SOLOS = {
'kaiho': ('Kaiho', 'longing', 'A slow, singing solo over Syvänne. The idea: a line that climbs an octave and never gets to rest on the major third', 80,
  ['r:2 o4/11:2 o3/10:8!~45 o3/7:2_ o3/6:2', 'o3/11:6!+200~45 o3/10:2 o3/7:8~40', 'r:2 o3/10:2 o3/11:2^ o2/9:6!~45 o2/10:2^ o2/9:2_', 'o2/12:4!+100~40 o2/10:4 o2/9:4 o2/7:2_ o2/6:2_',
   'o1/9:10!~50 o1/10:2^ o1/9:2_ o2/10:2', 'o1/12:6!~50 o1/10:2_ o2/13:8~45', 'o1/10:4!~35 o1/13:4^~40 o1/17:4!~45 o1/16:4_~40', 'o1/16:12!+100~60% r:4']),
'viilto': ('Viilto', 'slash', 'A fast solo over Laukka, played twice through. The idea: a short cry, then runs that fall down three strings and climb back', 184,
  ['o1/9:6!~40 o1/11:2^ o1/12:4~35 o1/11:2_ o1/9:2_', 'o2/12:6!+200~45 o2/10:2 o2/9:4 o3/11:4', 'o3/9:1! o3/11:1^ o3/13:1^ o2/10:1 o2/12:1^ o1/9:2 o1/11:1^ o1/12:4!~40 o1/11:2_ o1/9:2_', 'o2/12:4! o2/10:4_ o2/9:6~40 r:2',
   'o1/12:2! o1/16:2^ o1/14:2_ o1/12:2_ o2/14:2 o1/12:2 o1/16:4~35', 'o1/14:2! o1/17:2^ o1/16:2_ o1/14:2_ o2/14:2 o1/14:2 o1/17:4~35', 'o1/17:4! o1/16:2_ o1/14:2_ o1/16:4! o1/14:2_ o1/12:2_', 'o1/14:12!+100~55% r:4',
   'o1/16:1! o1/14:1_ o1/12:1_ o2/14:1 o1/16:1! o1/14:1_ o1/12:1_ o2/14:1 o1/16:1! o1/14:1_ o1/12:1_ o2/14:1 o1/12:2 o1/14:2^', 'o1/16:1! o1/14:1_ o1/12:1_ o2/14:1 o2/16:1 o2/14:1_ o2/12:1_ o3/14:1 o3/16:1 o3/14:1_ o3/13:1_ o3/14:1^ o3/13:4_~40',
   'o3/13:1! o3/14:1^ o3/16:1^ o2/14:1 o2/16:1^ o2/17:1^ o1/14:1 o1/16:1^ o1/17:4!~40 o1/16:2_ o1/14:2_', 'o1/16:4! o1/14:4_ o1/12:6_~40 r:2',
   'o1/19:4!~40 o1/16:2_ o1/17:2^ o1/19:2^ o1/17:2_ o1/16:4_~35', 'o1/21:4!~40 o1/17:2_ o1/19:2^ o1/21:2^ o1/19:2_ o1/17:4_~35', 'o1/21:2! o1/19:2_ o1/17:2_ o1/19:2^ o1/21:4^~35 o1/19:2_ o1/21:2^', 'o1/19:12!+200~60% r:4']),
}

OVER = {'kaiho': 'syvanne', 'viilto': 'laukka'}  # the riff that is played under each solo


def bar_lines(no, text, bpm, metre, luck, louder=0.0):
    """As in make_patterns, but in any metre, with an accent that wavers and strokes that alternate where the hand has to."""
    beats, unit = metre
    grid, whole = 16 // unit, beats * 16 // unit  # sixteenths to a beat, to a bar
    out, at, ups = [], 0, 60 / bpm / 2 < 1 / 6.4   # eighths too fast for one direction
    for token in ' '.join(' '.join([t.split('*')[0]] + [t.split('*')[0].replace('!', '')] * (int(t.split('*')[1]) - 1)) if re.search(r'\*\d+$', t) else t for t in text.split()).split():
        if token.startswith('r:'):
            at += int(token[2:]); continue
        m = P.TOKEN.match(token)
        if not m: raise SystemExit(f'cannot read {token}')
        chord, touch, string, fret, size, marks, bend, shake, fall = m.groups()
        string, fret, size = int(string or 9), int(fret), int(size)
        accent = 0.53 + louder + 0.03 * (at % 4 == 0) + 0.11 * ('!' in marks) + luck.uniform(-0.03, 0.03)
        length = size / grid * (0.6 if "'" in marks else 1)
        words = [P.MARK[c] for c in marks if c in P.MARK] or (['dead'] if touch == 'x' else [])
        if bend:
            place_in = min(1, size / 4 * 60 / bpm / 0.55) * bpm / 60 * (4 / grid if unit == 8 else 1)
            words += [f'bend={bend}', f'wait={0.1 * place_in:.3f}', f'over={0.24 * place_in:.3f}']
        words += [f'vibrato={shake}'] * bool(shake) + ['fall=300'] * bool(fall)
        for up, more in [(0, 0), (-1, 2), (-2, 2)][:{'P': 3, 'D': 2}.get(chord, 1)]:
            place = f'{no}.{at // grid + 1}.{at % grid * 960 // grid}'
            out.append(f"{place:<10} {string + up} {fret + more:<2} {'u' if at % 2 or (ups and at % 4 == 2) else 'd'} {P.PALM[touch]:<4} {length:<5g} {accent + 0.02 * up:.2f} {' '.join(words)}".rstrip())
        at += size
    if at != whole: raise SystemExit(f'{at} sixteenths, not {whole}: {text}')
    return out


def lifted(bars, bpm, metre):
    """A finger that has to jump to another string, further than the hand reaches, lifts 50 ms before the next stroke."""
    lift = 0.05 * bpm / 60 * metre[1] / 4
    def at(w): bar, beat, tick = map(int, w[0].split('.')); return ((bar - 1) * metre[0] + beat - 1) * 960 + tick
    words = [[line.split() for line in bar] for bar in bars]
    notes = [w for bar in words for w in bar]
    for bar, lines in enumerate(words):
        for no, w in enumerate(lines):
            end = at(w) + round(float(w[5]) * 960)
            if int(w[2]) and any(at(n) == end and n[1] != w[1] and int(n[2]) and abs(int(n[2]) - int(w[2])) > 5 for n in notes):
                bars[bar][no] = bars[bar][no].replace(f' {w[4]:<4} {w[5]:<5} ', f' {w[4]:<4} {float(w[5]) - lift:<5.3g} ', 1)
    return bars


def under(lines):
    """The lowest note of every stroke, down where a bass lives."""
    lowest = {}
    for line in lines:
        w = line.split(); midi = P.GUITAR_OPEN[int(w[1])] + int(w[2])
        if w[0] not in lowest or midi < lowest[w[0]][0]: lowest[w[0]] = (midi, w)
    out = []
    for at, (midi, w) in lowest.items():
        while midi > 36: midi -= 12
        string = min((x for x in P.BASS_OPEN if P.BASS_OPEN[x] <= midi), key=lambda x: (midi - P.BASS_OPEN[x] > 5, midi - P.BASS_OPEN[x] if x < 5 else 0, x))
        out.append(f"{at:<10} {string} {midi - P.BASS_OPEN[string]:<2} {w[3]} {0.3 if float(w[4]) > 0.3 else 0.1:<4} {w[5]:<5} {w[6]} {'dead' if 'dead' in w else ''}".rstrip())
    return out


def write(folder, file, head, bars):
    text = head + [''] + [SAY if folder != 'drums' else '# position piece accent']
    for no, bar in enumerate(bars, 1): text += [f'# Bar {no}'] + bar
    (ROOT / 'content' / folder / f"{file}.{'drums' if folder == 'drums' else 'riff'}").write_text('\n'.join(text) + '\n')


def main():
    def head(about, name, kind, bpm, metre, bars, root):
        return [f'# {about} Written by tools/riffs/make_library.py', 'format: 1', f'name: {name}', f'type: {kind}'] + ([f'bpm: {bpm}'] if kind != 'drums' else []) + \
               [f'meter: {metre[0]}/{metre[1]}', f'bars: {bars}'] + (['tuning: standard', f'root: {root}'] if kind != 'drums' else [])
    for file, (name, english, about, bpm, metre, root, bars, bass, beat, order) in RIFFS.items():
        luck = random.Random(file)
        lines = lifted([bar_lines(no, bar, bpm, metre, luck) for no, bar in enumerate(bars, 1)], bpm, metre)
        write('riffs', file, head(f'{name}, "{english}". {about}. Original.', name, 'riff', bpm, metre, len(bars), root), lines)
        low = [bar_lines(no, bar, bpm, metre, luck) for no, bar in enumerate(bass, 1)] if bass else [under(x) for x in lines]
        write('bass', file, head(f'The bass under {name}{", a line of its own" if bass else ""}. Original.', f'{name} bass', 'bass', bpm, metre, len(bars), root), low)
        grid, drums = 16 // metre[1], []
        for no, which in enumerate(order, 1):
            hits = []
            for part in beat[which].split('|'):
                key, *at = part.split()
                piece, level = {'K': ('kick', 0.7), 'S': ('snare', 0.9), 'H': ('hat', 0.6), 'C': ('crash', 0.7)}[key]
                hits += [(int(a), piece, level) for a in at]
            drums.append([f'{no}.{a // grid + 1}.{a % grid * 960 // grid:<6} {piece:<5} {level}' for a, piece, level in sorted(hits)])
        write('drums', file, head(f'The beat for {name}.', f'{name} drums', 'drums', bpm, metre, len(bars), root), drums)
    for file, (name, english, about, bpm, bars) in SOLOS.items():
        luck = random.Random(file)
        # The solo's own bass line is the riff's, as often as the riff goes round under the solo.
        under_it = [x.split('\n') for x in re.split(r'# Bar \d+\n', (ROOT / 'content/bass' / f'{OVER[file]}.riff').read_text())[1:]]
        long = [[re.sub(r'^\d+', str(no), x) for x in under_it[(no - 1) % len(under_it)] if x] for no in range(1, len(bars) + 1)]
        write('chords', f'{file}-bass', head(f'The bass under {name}: the one of {RIFFS[OVER[file]][0]}. Original.', f'{name} bass', 'bass', bpm, (4, 4), len(bars), 'C#1'), long)
        write('solos', file, head(f'{name}, "{english}". {about}. Original.', name, 'solo', bpm, (4, 4), len(bars), 'C#1'), [bar_lines(no, bar, bpm, (4, 4), luck, 0.06) for no, bar in enumerate(bars, 1)])


if __name__ == '__main__': main()
