#!/usr/bin/env python3
"""How far do the solos reach, and how much do they differ? Prints a line for each solo in content/solos, or for the files named.

reach    semitones from the lowest to the highest note, bends included
80%      the same without the lowest and the highest tenth of the strokes: where the solo mostly lives
leaps    share of steps between strokes that are a fifth or more, how many a second, and the widest one
scale    pitches used out of twelve; the ones outside natural minor with a flat second, counted from the root
lengths  how many different lengths a stroke has, to a quarter of a beat's quarter
slurs    share of strokes that are hammered, pulled or slid
clash    share of the solo's time spent a semitone, a major seventh or a tritone from a note that the riff under it plays just then
         (only for the solos of make_library.py, which says what lies under them)
"""
import sys
from pathlib import Path
import check_riffs as C
import make_library as M

USUAL = {0, 1, 3, 5, 7, 8, 10}
NAMES = ['1', 'b2', '2', 'b3', '3', '4', 'b5', '5', 'b6', '6', 'b7', '7']


def clash(p, bends):
    """Both in steps of a sixteenth of a quarter note. A bend is heard where it arrives."""
    if p.path.stem not in M.OVER: return None
    r = C.load(C.ROOT / 'content/riffs' / f'{M.OVER[p.path.stem]}.riff')
    bad = all_ = 0
    for k in range(p.bars * p.beats * 16):
        t = (k + .5) / 16
        solo = [n for n in p.notes if n.start <= t < n.start + n.length]
        if not solo: continue
        n, at = solo[-1], t % (r.bars * r.beats)
        high = p.pitch(n) + (bends[n.line] if t - n.start > .5 else 0)
        under = [r.pitch(x) for x in r.notes if x.start <= at < x.start + x.length]
        all_ += 1
        bad += any(round(high - u) % 12 in (1, 6, 11) for u in under)
    return bad / all_


def line(path):
    p = C.load(path)
    root = {'C': 0, 'C#': 1, 'D': 2, 'D#': 3, 'E': 4, 'F': 5, 'F#': 6, 'G': 7, 'G#': 8, 'A': 9, 'A#': 10, 'B': 11}[p.head.get('root', 'C#1')[:-1]]
    bends = {no: next((float(w.split('=')[1]) / 100 for w in words if w.startswith('bend=')), 0) for no, words in C.read_lines(path)[1]}
    strokes = [max(ns, key=p.pitch) for _, ns in C.strokes(p)]
    low = [p.pitch(n) for n in strokes]
    high = [p.pitch(n) + bends[n.line] for n in strokes]
    both, n = sorted(low + high), len(strokes)
    steps = [abs(b - a) for a, b in zip(low, low[1:])]
    used = {round(x - root) % 12 for x in low + high}
    lengths = {round(n.length * 4 / p.unit * 4) for n in strokes}
    slurs = sum(n.art in ('hammer', 'pull', 'slide') for n in strokes) / n
    grates = clash(p, bends)
    return (f'{p.path.stem:<10} {n:>3} strokes  reach {both[-1] - both[0]:>4.0f}  80% {both[round(.9 * (len(both) - 1))] - both[round(.1 * (len(both) - 1))]:>4.0f}  '
            f'leaps {sum(s >= 7 for s in steps) / len(steps):>4.0%} {sum(s >= 7 for s in steps) / (p.bars * p.beats * p.spb):.2f}/s widest {max(steps):>2}  scale {len(used):>2} +{" ".join(NAMES[x] for x in sorted(used - USUAL)) or "-":<8} '
            f'lengths {len(lengths):>2}  slurs {slurs:>4.0%}' + ('' if grates is None else f'  clash {grates:>4.0%}'))


if __name__ == '__main__':
    for f in sys.argv[1:] or sorted((C.ROOT / 'content/solos').glob('*.riff')): print(line(Path(f)))
