#!/usr/bin/env python3
"""Writes content/patterns: three short riffs that suit each guitar preset, the two that go through all of them, and their beats.

    make_patterns.py            writes them all

A bar is a line of tokens on a grid of sixteenths. A token is [P|D]<touch>[string/]<fret>:<sixteenths><marks>:
P is a power chord of three notes, D its lower two; the touch is m muted, t tight, h half open, o open, x dead; string 9 if none is said.
Marks: ! louder, ' shorter than its place, > slide, ^ hammer, _ pull, * pinch, then +N a bend of N cents, ~N a vibrato of N cents and % a fall at the end.
r:N is a rest, and a | inside a bar starts a second voice from its beginning. A bend waits and arrives as a player's does. All original.

Every pattern gets a bass line, NAME-bass. A line of single notes gets NAME-back too: the chords that another guitar plays under it, and its bass follows those.
"""
import re
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / 'content/patterns'
PALM = {'m': 0.95, 't': 0.8, 'h': 0.4, 'o': 0, 'x': 0.9}
MARK = {'>': 'slide', '^': 'hammer', '_': 'pull', '*': 'pinch'}
TOKEN = re.compile(r"([PD]?)([mthox])(?:(\d)/)?(\d+):(\d+)([!'>^_*]*)(?:\+(\d+))?(?:~(\d+))?(%?)$")

# preset: (what it is, bpm, beat, four bars, and the chords under a line of single notes), three times
PATTERNS = {
'mursu': [
 ('Half time, big chords that answer the chugs', 96, 'half', ["Po0:4! m0:2 m0:2 Po3:3 m0:1 Po1:4", "Po0:4! m0:2 m0:2 o6:2 o5:2 o3:2 o1:2", "Po0:4! m0:2 m0:2 Po3:3 m0:1 Po5:4", "Po6:6! Po5:6 Po3:4"]),
 ('A rolling groove on the lowest string', 122, 'rock', ["m0:2! m0:1 m0:1 h3:2 m0:2 h1:2 m0:2 h6:2 h5:2", "m0:2! m0:1 m0:1 h3:2 m0:2 h1:4 r:4", "m0:2! m0:1 m0:1 h3:2 m0:2 h1:2 m0:2 h8:2 h6:2", "h5:2! h6:2 h5:2 h3:2 o1:8~45"]),
 ('Slow chords that hang', 82, 'slow', ["Po0:12! o8/2:2 o8/4:2", "Po8/3:16!", "Po8/1:12! o8/3:2 o8/1:2", "Po1:8! Po0:8"])],
'vaara': [
 ('Tight syncopation with hard stops', 130, 'half', ["m0:3! m0:3 m0:2 r:2 m0:2 m0:2 o1:2'", "m0:3! m0:3 m0:2 r:2 o6:2' m0:2 o5:2'", "m0:3! m0:3 m0:2 r:2 m0:2 m0:2 o1:2'", "o3:3! o1:3 m0:2 r:4 Po0:4"]),
 ('Fast: a stream with a melody on top', 176, 'rock', ["m0:2! m0:2 o7/2:2 m0:2 m0:2 o7/3:2 m0:2 m0:2", "m0:2! m0:2 o7/5:2 m0:2 m0:2 o7/3:2 m0:2 o7/2:2", "m0:2! m0:2 o7/2:2 m0:2 m0:2 o7/7:2 m0:2 m0:2", "o7/8:4! o7/7:4 o7/5:4 o7/3:4"]),
 ('Wide open chords higher up', 104, 'rock', ["Po7/2:8! Po7/5:8", "Po8/3:8! Po8/5:4 Po8/3:4", "Po7/2:8! Po7/7:8", "Po7/5:6! Po7/3:6 Po7/2:4"])],
'kelo': [
 ('Dry gallops', 168, 'gallop', ["m0:2! m0:1 m0:1 m0:2 m0:1 m0:1 h3:4 h1:4", "m0:2! m0:1 m0:1 m0:2 m0:1 m0:1 h5:4 h3:4", "m0:2! m0:1 m0:1 m0:2 m0:1 m0:1 h6:4 h5:4", "h3:4! h1:4 m0:2 m0:2 o0:4"]),
 ('A dry strut', 112, 'rock', ["h0:2! m0:1 m0:1 h8/2:2 m0:2 h0:2 h3:2 m0:2 h4:2", "h0:2! m0:1 m0:1 h8/2:2 m0:2 h7/2:2 h8/4:2 h8/2:4", "h0:2! m0:1 m0:1 h8/2:2 m0:2 h0:2 h3:2 m0:2 h4:2", "h7/2:2! h8/4:2 h8/2:2 h4:2 h3:2 h1:2 o0:4"]),
 ('Barking chords in the middle of the neck', 138, 'rock', ["Po7/2:2'! r:2 Po7/2:2' Po7/5:4 Po7/3:2' r:4", "Po7/2:2'! r:2 Po7/2:2' Po7/7:4 Po7/5:2' r:4", "Po7/2:2'! r:2 Po7/2:2' Po7/5:4 Po7/3:2' r:4", "Po8/5:4! Po8/3:4 Po7/2:8"])],
'rakka': [
 ('Open chords that stop before the next', 118, 'rock', ["Do6/9:4'! Do6/9:2' Do5/7:4' r:2 Do5/4:4'", "Do6/9:4'! Do6/9:2' Do5/9:4' r:2 Do5/7:4'", "Do6/12:4'! Do6/12:2' Do5/9:4' r:2 Do5/7:4'", "Do5/4:4'! Do5/7:4' Do6/9:6 r:2"]),
 ('A lead that bursts and bends', 152, 'dbeat', ["o4/11:1! o4/11:1 o4/11:1 o4/11:1 o4/12:1 o4/12:1 o4/12:1 o4/12:1 o4/12:8!+200~50", "o3/9:2 o3/7:2_ o3/6:4~40 o4/11:1! o4/11:1 o4/11:1 o4/11:1 o4/9:4~35", "o4/11:1! o4/11:1 o4/11:1 o4/11:1 o4/14:1 o4/14:1 o4/14:1 o4/14:1 o4/14:8!+200~55", "o3/11:2 o3/9:2_ o3/8:2_ o3/6:2_ o4/9:8!+200~60%"], ["Po0:16", "Po8/5:16", "Po0:16", "Po8/3:8 Po8/5:8"]),
 ('Tight low chugs with air between them', 134, 'half', ["m0:1! m0:1 r:2 m0:1 m0:1 r:2 m0:2 r:2 o8/3:2' o8/2:2'", "m0:1! m0:1 r:2 m0:1 m0:1 r:2 m0:2 r:2 o8/8:2' o8/7:2'", "m0:1! m0:1 r:2 m0:1 m0:1 r:2 m0:2 r:2 o8/3:2' o8/2:2'", "Do8/2:4'! Do8/3:4' Do8/2:6 r:2"])],
'jarkale': [
 ('One chord falls, and the room waits', 62, 'slow', ["Po0:12! o1:4", "Po3:8! Po1:8", "Po0:12! o6:4", "Po5:8! Po1:8"]),
 ('A slow stomp', 88, 'half', ["o0:4! m0:2 m0:2 o3:4 o1:4", "o0:4! m0:2 m0:2 o6:6 o5:2", "o0:4! m0:2 m0:2 o3:4 o1:4", "Po0:8! r:8"]),
 ('A low tune, every note a stone', 98, 'half', ["o8/2:6! o8/3:2 o8/2:4 o4:4", "o8/2:4! o7/2:4 o8/8:8~40", "o8/7:4! o8/5:4 o8/3:4 o8/2:4", "o4:3! o1:1 o0:8 r:4"])],
'suo': [
 ('A crawl: chords sink a half step', 60, 'slow', ["Po1:4! Po0:12", "Po4:4! Po3:12", "Po6:4! Po5:12", "Po1:8! Po0:8"]),
 ('A swinging fuzz riff', 84, 'half', ["o0:3! o3:1 o5:3 o6:1 o5:2 o3:2 o0:4", "o0:3! o3:1 o5:3 o6:1 o10:2 o8:2 o5:4", "o0:3! o3:1 o5:3 o6:1 o5:2 o3:2 o0:4", "o6:3! o5:1 o3:4 Po0:8"]),
 ('A single line over the bog', 72, 'slow', ["o3/4:1 o3/6:7!>~45 o3/7:6+200~40 o3/6:2", "o4/9:2 o4/7:2_ o4/9:12!+200~50%", "o3/4:1 o3/6:5!>~40 o3/8:2^ o3/9:8!+200~55", "o3/9:3 o3/8:1_ o3/6:4~38 o4/11:8~55%"], ["Po0:16", "Po8/3:16", "Po0:16", "Po8/5:8 Po8/3:8"])],
'hiisi': [
 ('The hammer: every beat, with holes', 100, 'march', ["o0:3! r:1 o0:3 r:1 o0:3 r:1 o1:2 o3:2", "o0:3! r:1 o0:3 r:1 o6:3 r:1 o5:2 o3:2", "o0:3! r:1 o0:3 r:1 o0:3 r:1 o1:2 o3:2", "o8:3! r:1 o6:3 r:1 o3:3 r:1 o1:4"]),
 ('A machine in sixteenths', 126, 'march', ["m0:1! m0:1 m0:1 m0:1 r:2 m0:1 m0:1 m0:1! m0:1 r:2 o3:2 o1:2", "m0:1! m0:1 m0:1 m0:1 r:2 m0:1 m0:1 m0:1! m0:1 r:2 o6:2 o5:2", "m0:1! m0:1 m0:1 m0:1 r:2 m0:1 m0:1 m0:1! m0:1 r:2 o3:2 o1:2", "o0:2! r:2 o0:2 r:2 o1:4 o0:4"]),
 ('Slow and warm: long notes that swell', 84, 'half', ["o0:8! o3:8", "o1:8! o8/3:4 o8/2:4", "o0:8! o6:8", "o5:4! o3:4 o0:8"])],
'palo': [
 ('Chords that sing', 92, 'rock', ["Po7/2:8! Po8/8:8", "Po8/3:8! Po8/5:8", "Po7/2:8! Po7/5:8", "Po7/3:6! Po7/2:2 Po8/7:8"]),
 ('A singing riff between chugs', 124, 'rock', ["m0:2! m0:2 o7/2:4~40 o7/5:2 o7/3:2_ o7/2:4~35", "m0:2! m0:2 o7/7:4~40 o7/5:2 o7/3:2_ o8/4:4~35", "m0:2! m0:2 o7/2:4~40 o7/5:2 o7/7:2^ o7/8:4~40", "o7/7:4!~40 o7/5:4 o7/2:8>~50%"]),
 ('A slow hook that leans into every note', 72, 'slow', ["o5/2:1 o5/4:6!>~40 o5/7:3 o5/6:2_ o5/4:4~38", "o6/7:2 o6/5:6+200~45 o6/7:2 o5/4:6~42%", "o5/5:7!+200~50 o5/9:3 o5/7:6_~42", "o5/4:4!~38 o6/7:2 o6/5:2_ o6/7:8+200~55%"], ["Po0:16", "Po8/3:16", "Po8/5:16", "Po0:16"])]}
ROW = {'low': ('Two bars on the lowest strings', 112, ["o0:4! m0:2 m0:2 o3:2 m0:2 o1:4", "Po0:6! m0:2 o6:4 o5:2 o3:2"]),
       'high': ('The same key, up on the thin strings', 112, ["o3/6:4! o2/5:2 o2/7:2 o2/5:2 o3/6:2 o3/9:4~24", "Do4/11:6! o3/9:2 o3/8:2 o3/6:2_ o4/9:4~26"])}
ROW_BASS = {'low': ["o5/2:4! t5/2:2 t5/2:2 o5/5:2 t5/2:2 o5/3:4", "o5/2:6! t5/2:2 o4/3:4 o4/2:2 o5/5:2"],
            'high': ["o3/4:4! o2/2:2 o2/4:2 o2/2:2 o3/4:2 o2/2:4", "o3/4:6! o2/2:2 o2/1:2 o3/4:2 o3/2:4"]}
BEATS = {'half': 'K 0 3 10 | S 8 | H 0 4 8 12', 'rock': 'K 0 6 8 10 | S 4 12 | H 0 2 4 6 8 10 12 14', 'slow': 'K 0 10 | S 8 | H 0 4 8 12',
         'gallop': 'K 0 2 3 8 10 11 | S 4 12 | H 0 4 8 12', 'dbeat': 'K 0 2 6 8 10 14 | S 4 12 | H 0 4 8 12', 'march': 'K 0 4 8 12 | S 4 12 | H 2 6 10 14'}


def place(bar, at): return f'{bar}.{at // 4 + 1}.{at % 4 * 240}'


def bar_lines(no, text, bpm):
    out = []
    for voice in text.split('|'):
        at = 0
        for token in voice.split():
            if token.startswith('r:'):
                at += int(token[2:]); continue
            m = TOKEN.match(token)
            if not m: raise SystemExit(f'cannot read {token}')
            chord, touch, string, fret, size, marks, bend, shake, fall = m.groups()
            string, fret, size = int(string or 9), int(fret), int(size)
            # Fourths between the lowest strings, but the third string and the second are a third apart.
            shape = [(0, 0), (-1, 2), (-2, 2)][:{'P': 3, 'D': 2}.get(chord, 1)]
            accent = 0.5 + 0.03 * (at % 4 == 0) + 0.17 * ('!' in marks)
            length = size / 4 * (0.6 if "'" in marks else 1)
            words = [MARK[c] for c in marks if c in MARK] or (['dead'] if touch == 'x' else [])
            if bend: # the note stands for a moment, and the string takes a quarter of a second
                place_in = min(1, size / 4 * 60 / bpm / 0.55) * bpm / 60
                words += [f'bend={bend}', f'wait={0.1 * place_in:.3f}', f'over={0.24 * place_in:.3f}']
            words += [f'vibrato={shake}'] * bool(shake) + ['fall=300'] * bool(fall)
            for up, more in shape:
                out.append((at, f"{place(no, at):<10} {string + up} {fret + more:<2} {'u' if at % 2 else 'd'} {PALM[touch]:<4} {length:<5g} {accent - 0.02 * -up:.2f} {' '.join(words)}".rstrip()))
            at += size
        if at != 16: raise SystemExit(f'{at} sixteenths, not 16: {voice}')
    return [line for _, line in sorted(out, key=lambda x: x[0])]


def write(name, title, about, bpm, bars, kind='riff'):
    text = [f'# {about}. Original. Written by tools/riffs/make_patterns.py', 'format: 1', f'name: {title}', f'type: {kind}', f'bpm: {bpm}', 'meter: 4/4', f'bars: {len(bars)}',
            'tuning: standard', 'root: C#1', '', '# position string fret stroke palm length accent [articulation]']
    for no, bar in enumerate(bars, 1): text += [f'# Bar {no}'] + (bar_lines(no, bar, bpm) if isinstance(bar, str) else bar)
    (OUT / f'{name}.riff').write_text('\n'.join(text) + '\n')


BASS_OPEN = {5: 23, 4: 28, 3: 33, 2: 38, 1: 43}
GUITAR_OPEN = {9: 25, 8: 30, 7: 35, 6: 40, 5: 45, 4: 50, 3: 55, 2: 59, 1: 64}


def bass_under(bars, bpm):
    """The lowest note of every stroke, down where a bass lives."""
    out = []
    for no, bar in enumerate(bars, 1):
        lowest = {}
        for line in bar_lines(no, bar, bpm):
            w = line.split()
            midi = GUITAR_OPEN[int(w[1])] + int(w[2])
            if w[0] not in lowest or midi < lowest[w[0]][0]: lowest[w[0]] = (midi, w)
        lines = []
        for at, (midi, w) in lowest.items():
            while midi > 36: midi -= 12
            string = min((x for x in BASS_OPEN if BASS_OPEN[x] <= midi), key=lambda x: (midi - BASS_OPEN[x] > 5, midi - BASS_OPEN[x] if x < 5 else 0, x))
            lines.append(f'{at:<10} {string} {midi - BASS_OPEN[string]:<2} {w[3]} {0.3 if float(w[4]) > 0.3 else 0:<4} {w[5]:<5} {w[6]}')
        out.append(lines)
    return out


def main():
    OUT.mkdir(exist_ok=True)
    names = {p: re.search(r'^name: (.+)$', (Path(__file__).resolve().parents[2] / f'content/presets/instrument/{p}.preset').read_text(), re.M).group(1) for p in PATTERNS}
    for preset, three in PATTERNS.items():
        for n, (about, bpm, _, bars, *back) in enumerate(three, 1):
            write(f'{preset}-{n}', f'{names[preset]} {n}', about, bpm, bars)
            if back: write(f'{preset}-{n}-back', f'{names[preset]} {n} chords', f'The chords under {names[preset]} {n}', bpm, back[0])
            write(f'{preset}-{n}-bass', f'{names[preset]} {n} bass', f'The bass under {names[preset]} {n}', bpm, bass_under(back[0] if back else bars, bpm), 'bass')
    for name, (about, bpm, bars) in ROW.items():
        write(f'row-{name}', f'Row {name}', about, bpm, bars)
    # The basses play the same, in the same key: the low one on their own lowest string, the high one two octaves down.
    for name, bars in ROW_BASS.items(): write(f'row-{name}-bass', f'Row {name} bass', ROW[name][0], 112, bars, 'bass')
    for name, beat in BEATS.items():
        rows = {p.split()[0]: list(map(int, p.split()[1:])) for p in beat.split('|')}
        lines = [f'# A plain beat for the patterns: {name}.', 'format: 1', f'name: {name.capitalize()} beat', 'type: drums', 'meter: 4/4', 'bars: 4', '', '# position piece accent']
        for bar in range(1, 5):
            for at in range(16):
                for key, piece, level in (('K', 'kick', 0.7), ('S', 'snare', 0.9), ('H', 'hat', 0.6)):
                    if at in rows[key]: lines.append(f"{place(bar, at):<10} {'crash' if piece == 'hat' and at == 0 and bar == 1 else piece} {level}")
        (OUT / f'{name}.drums').write_text('\n'.join(lines) + '\n')


main()
