#!/usr/bin/env python3
"""Can a person play these riffs, and are they worth playing?

    check_riffs.py                 every set in content/ (a set is NAME.riff in riffs/ and bass/, NAME.drums in drums/)
    check_riffs.py FILE.riff ...   only these files
    check_riffs.py --render BIN    also parse and render each guitar and bass file with takatalvi-render
    check_riffs.py --self-test     break a good riff in one way at a time and see that each break is caught

Exit code 0 if everything passes, 1 if anything fails. Limits are the constants below.
"""
import argparse, json, math, subprocess, sys, tempfile
from dataclasses import dataclass, replace
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# What hands can do. These are judgements about good players, not measurements.
MAX_FRET = 24
MAX_CHORD_STRETCH = 5      # frets held at once; the same limit as the parser
HAND_SPAN = 4              # frets covered without moving, one note after another (low frets are wide)
SHIFT_BASE_S = 0.05        # a position shift takes this long ...
SHIFT_PER_FRET_S = 0.012   # ... and this much more for every fret
NOTE_CUT = 0.4             # share of the note before that a shift may eat
BURST_RATE = 12.5          # alternate strokes a second, for at most BURST_STROKES in a row
BURST_STROKES = 8
LONG_RATE = 10.5           # alternate strokes a second, for longer
SAME_WAY_RATE = 6.5        # two downs or two ups in a row, a second
KICK_RATE = 13.0           # double kick
HAND_RATE = 8.0            # the same drum again; two hands
SEAM_BEATS = 1.0           # a pickup into bar 1 starts within this many quarter notes of the end
STANDARD = {'riff': [25, 30, 35, 40, 45, 50, 55, 59, 64], 'bass': [23, 28, 33, 38, 43]}
STANDARD['solo'] = STANDARD['riff']
EPS = 1e-6


@dataclass
class Note:
    line: int
    start: float   # beats of the metre
    string: int    # as players count
    fret: int
    up: bool
    palm: float
    length: float
    accent: float
    art: str


@dataclass
class Piece:
    path: Path
    head: dict
    beats: int
    unit: int
    bars: int
    spb: float     # seconds per beat of the metre
    notes: list

    def pitch(self, n):
        open_notes = STANDARD[self.head['type']]
        return open_notes[len(open_notes) - n.string] + n.fret


def read_lines(path):
    """Header as a dict, then (line number, words) for each event."""
    head, events, in_head = {}, [], True
    for no, raw in enumerate(Path(path).read_text().splitlines(), 1):
        if not raw.strip():
            in_head = in_head and not head
            continue
        s = raw if not raw.lstrip().startswith('#') else ''
        s = s.split(' #')[0].strip()
        if not s:
            continue
        if in_head:
            k, _, v = s.partition(':')
            head[k.strip()] = v.strip()
        else:
            events.append((no, s.split()))
    return head, events


def position(word, beats):
    bar, beat, tick = map(int, word.split('.'))
    assert 1 <= beat <= beats and 0 <= tick < 960, f'bad position {word}'
    return (bar - 1) * beats + beat - 1 + tick / 960


def load(path):
    head, events = read_lines(path)
    if head['tuning'] != 'standard':
        raise ValueError('only standard tuning is known here')
    beats, unit = map(int, head['meter'].split('/'))
    events = [(no, w) for no, w in events if w[1] != 'kill']  # the kill switch has no hand
    notes = [Note(no, position(w[0], beats), int(w[1]), int(w[2]), w[3] == 'u', float(w[4]), float(w[5]),
                  float(w[6]), next((a for a in w[7:] if a.split('=')[0] not in ('over', 'wait', 'back', 'vibrato', 'fall')), 'vibrato' if any(a.startswith('vibrato=') for a in w[7:]) else '')) for no, w in events]
    notes.sort(key=lambda n: n.start)
    return Piece(Path(path), head, beats, unit, int(head['bars']), 60 / float(head['bpm']) * 4 / unit, notes)


def strokes(p):
    """Notes struck at the same moment, as (start, [notes])."""
    out = []
    for n in p.notes:
        if out and abs(out[-1][0] - n.start) < EPS:
            out[-1][1].append(n)
        else:
            out.append((n.start, [n]))
    return out


def by_bar(p):
    bars = [[] for _ in range(p.bars)]
    for n in p.notes:
        b = int(n.start // p.beats + EPS)
        if b < p.bars:
            bars[b].append(n)
    return bars


def signature(p, bar):
    return tuple((round(n.start % p.beats, 3), p.pitch(n)) for n in bar)


# ---------------------------------------------------------------- playability: each returns a list of faults

def check_strings(p):
    out, count = [], len(STANDARD[p.head['type']])
    for start, ns in strokes(p):
        used = [n.string for n in ns]
        if len(set(used)) < len(used):
            out.append(f'line {ns[-1].line}: two notes on one string at once')
        if len({n.up for n in ns}) > 1:
            out.append(f'line {ns[-1].line}: one chord, two stroke directions')
        if max(used) - min(used) + 1 > len(ns):
            out.append(f'line {ns[-1].line}: the pick would cross a string that is not in the chord')
    return out + [f'line {n.line}: string {n.string} does not exist' for n in p.notes if not 1 <= n.string <= count]


def check_frets(p):
    return [f'line {n.line}: fret {n.fret}' for n in p.notes if not 0 <= n.fret <= MAX_FRET]


def check_stretch(p):
    out = []
    for start, ns in strokes(p):
        held = {}
        for n in p.notes:
            if n.start <= start + EPS and (n.start + n.length > start + EPS):
                held[n.string] = n
        frets = [n.fret for n in held.values() if n.fret]
        if frets and max(frets) - min(frets) > MAX_CHORD_STRETCH:
            out.append(f'line {ns[0].line}: {max(frets) - min(frets)} frets held at once')
    return out


def check_shifts(p):
    """Follow the hand. Positions are the index finger's fret; keep every one it could be in at each stroke.
    Open strings leave the hand free to travel. The loop back to bar 1 is followed too."""
    end = p.bars * p.beats
    seq = [(s, [n for n in ns if n.fret]) for s, ns in strokes(p)]
    seq = [(s, ns) for s, ns in seq if ns]
    if not seq:
        return []
    seq.append((seq[0][0] + end, seq[0][1]))
    out, can, before = [], None, None
    for start, ns in seq:
        lo, hi = min(n.fret for n in ns), max(n.fret for n in ns)
        here = [i for i in range(1, MAX_FRET + 1) if i <= lo and hi <= i + max(HAND_SPAN, hi - lo)]
        if can is not None:
            t0, prev = before
            length = min(max(n.length for n in prev), start - t0)
            free = (start - t0 - length * (1 - NOTE_CUT)) * p.spb
            reach = [i for i in here if any(i == j or free >= SHIFT_BASE_S + SHIFT_PER_FRET_S * abs(i - j) for j in can)]
            if not reach:
                out.append(f'line {ns[0].line}: from fret {prev[0].fret} to fret {ns[0].fret} in {free * 1000:.0f} ms')
            here = reach or here
        can, before = here, (start, ns)
    return out


def check_picking(p):
    out = []
    ends = {(n.string, round(n.start + n.length, 4)) for n in p.notes}
    # A slide from a note that still rings is the left hand's.
    picked = [(s, ns[0]) for s, ns in strokes(p) if ns[0].art not in ('hammer', 'pull') and not (ns[0].art == 'slide' and (ns[0].string, round(s, 4)) in ends)]
    end = p.bars * p.beats
    picked += [(s + end, n) for s, n in picked[:BURST_STROKES + 1]]
    run = 1
    for (a, x), (b, y) in zip(picked, picked[1:]):
        rate = 1 / ((b - a) * p.spb)
        if x.up == y.up and rate > SAME_WAY_RATE:
            out.append(f'line {y.line}: two {"up" if y.up else "down"}strokes in a row at {rate:.1f} a second')
        run = run + 1 if rate > LONG_RATE else 1
        if rate > BURST_RATE:
            out.append(f'line {y.line}: {rate:.1f} strokes a second')
        elif run == BURST_STROKES + 1:
            out.append(f'line {y.line}: more than {BURST_STROKES} strokes in a row at {rate:.1f} a second')
    return list(dict.fromkeys(out))  # the loop back to bar 1 finds the first faults twice


def under_a_solo(p):
    """What the others play under one solo: once, and it may wait a few bars."""
    return p.path.parent.name == 'chords'


def check_bars(p):
    out, end = [], p.bars * p.beats
    for i, bar in enumerate(by_bar(p), 1):
        if not bar and not under_a_solo(p):
            out.append(f'bar {i} is empty')
    for n in p.notes:
        if n.start >= end - EPS or n.start + n.length > end + EPS:
            out.append(f'line {n.line}: runs past bar {p.bars}')
    return out


def check_turn(p):
    """The last bar is its own bar, moves, and leads by a step, or by a quick pickup, into bar 1. A solo or a lead lick
    is not played round and round: it may end where it likes, and so may the chords under it. The patterns that show a
    preset, content/patterns, are played once too."""
    if p.head['type'] == 'solo' or under_a_solo(p) or p.path.parent.name == 'patterns':
        return []
    bars, out = by_bar(p), []
    if not bars[-1] or not p.notes:
        return ['the last bar is empty']
    if signature(p, bars[-1]) in [signature(p, b) for b in bars[:-1]]:
        out.append('the last bar only repeats an earlier one')
    line = [p.pitch(ns[0]) for s, ns in strokes(p) if s >= (p.bars - 1) * p.beats - EPS]
    if len(set(line)) < 3:
        out.append('the last bar hardly moves: fewer than three pitches')
    first = p.pitch(p.notes[0])
    step = [x for x in line if x != first]
    last = strokes(p)[-1][0]
    pickup = (p.bars * p.beats - last) * 4 / p.unit <= SEAM_BEATS + EPS
    leads = 1 <= abs(line[-1] - first) <= 2 or (line[-1] == first and pickup and step and abs(step[-1] - first) <= 2)
    if not leads:
        out.append(f'the last note, {line[-1] - first:+d} semitones from the first, does not lead back')
    return out


CHECKS = [('one note per string', check_strings), ('24 frets', check_frets), ('stretch', check_stretch),
          ('position shifts', check_shifts), ('picking rate', check_picking), ('bars full', check_bars),
          ('turns back', check_turn)]


# ---------------------------------------------------------------- numbers about the music

def rest_share(p):
    covered, at = 0.0, 0.0
    for n in p.notes:
        a, b = max(n.start, at), n.start + n.length
        # A new stroke on the same string ends the one before; overlaps count once.
        if b > a:
            covered += b - a
            at = b
    return 1 - covered / (p.bars * p.beats)


def numbers(p):
    st = strokes(p)
    accents = sorted(n.accent for n in p.notes)
    vel = lambda a: 0.5 + 0.5 * a
    pick = lambda q: accents[round(q * (len(accents) - 1))]
    fastest = max(1 / ((b[0] - a[0]) * p.spb) for a, b in zip(st, st[1:]))
    return {
        'strokes per bar': ' '.join(str(len({round(n.start, 4) for n in b})) for b in by_bar(p)),
        'rests': f'{rest_share(p):.0%}',
        'distinct bars': f'{len({signature(p, b) for b in by_bar(p)})} of {p.bars}',
        'accents': f'{accents[0]:.2f} to {accents[-1]:.2f}, middle 80% within '
                   f'{20 * math.log10(vel(pick(.9)) / vel(pick(.1))):.1f} dB of velocity',
        'palm': f'{sorted({n.palm for n in p.notes})}, open strokes '
                f'{sum(all(n.palm == 0 for n in ns) for _, ns in st)} of {len(st)}',
        'fastest': f'{fastest:.1f} strokes a second',
        'ninth string': f'{sum(any(n.string == 9 for n in ns) for _, ns in st) / len(st):.0%}' if p.head['type'] != 'bass' else '-',
    }


def features(p):
    """What makes a riff itself, whatever its key and tempo: where strokes fall, and how the line moves."""
    st = [(s, p.pitch(ns[0])) for s, ns in strokes(p)]
    slots = 48
    onset = {(int(s // p.beats), round((s % p.beats) / p.beats * slots) % slots) for s, _ in st}
    root = st[0][1]
    moves = [b - a for (_, a), (_, b) in zip(st, st[1:])]
    grams = {tuple(moves[i:i + 4]) for i in range(len(moves) - 3)}
    placed = {(b, s, q - root) for (b, s), (_, q) in zip([(int(x // p.beats), round((x % p.beats) / p.beats * slots) % slots) for x, _ in st], st)}
    return onset, grams, placed


def similarity(p, q):
    """0 nothing shared, 1 the same riff: the mean of the overlap in rhythm, in melodic moves, and in both at once."""
    share = lambda a, b: len(a & b) / len(a | b) if a | b else 1.0
    return [share(a, b) for a, b in zip(features(p), features(q))]


# ---------------------------------------------------------------- partners

def check_bass(riff, bass):
    out = []
    if (riff.head['bpm'], riff.head['meter'], riff.bars) != (bass.head['bpm'], bass.head['meter'], bass.bars):
        out.append('tempo, metre or bars differ from the riff')
    # The ninth string is in the bass's own octave; under a higher string the bass plays the same note octaves lower.
    # A bass with "a line of its own" (its first line says so) may choose another note of the chord.
    own_line = 'a line of its own' in bass.path.read_text(encoding='utf-8').split('\n', 1)[0]
    lowest = {}
    for n in riff.notes:
        at = round(n.start, 4)
        if at not in lowest or riff.pitch(n) < riff.pitch(lowest[at]):
            lowest[at] = n
    for n in bass.notes:
        g = lowest.get(round(n.start, 4))
        if g is None:
            out.append(f'line {n.line}: the guitar has no stroke here')
            continue
        apart = bass.pitch(n) - riff.pitch(g)
        if own_line:
            if apart > 0 or -apart % 12 in (1, 2, 6, 10, 11):
                out.append(f'line {n.line}: {apart:+d} semitones from the guitar grates')
        elif apart if g.string == 9 and riff.pitch(g) <= 36 else apart > 0 or apart % 12:
            out.append(f'line {n.line}: {apart:+d} semitones from the lowest note of the guitar')
    # Where the guitar stops, the bass must not fill the hole.
    # A finger that lifts a little early makes no hole: less than 30 ms is not a rest.
    ends = [(n.start, n.start + n.length + 0.03 / riff.spb) for n in riff.notes]
    for n in bass.notes:
        t = n.start
        while t < n.start + n.length - EPS:
            if not any(a <= t + EPS and t < b - EPS for a, b in ends):
                out.append(f'line {n.line}: rings on into a rest of the guitar')
                break
            t += 0.25 * bass.unit / 16
    return out, 1 - len(bass.notes) / len(lowest)


def check_drums(riff, path):
    head, events = read_lines(path)
    out, hits = [], {}
    if head.get('type') != 'drums' or head['meter'] != riff.head['meter'] or int(head['bars']) != riff.bars:
        out.append('type, metre or bars do not fit the riff')
    for no, w in events:
        t = position(w[0], riff.beats)
        if len(w) != 3 or w[1] not in ('kick', 'snare', 'hat', 'crash') or not 0 <= float(w[2]) <= 1:
            out.append(f'line {no}: {" ".join(w)}')
        elif not 0 <= t < riff.bars * riff.beats or t in hits.get(w[1], []):
            out.append(f'line {no}: outside the bars, or struck twice')
        else:
            hits.setdefault(w[1], []).append(t)
    hands = [t for k in ('snare', 'hat', 'crash') for t in hits.get(k, [])]
    if any(hands.count(t) > 2 for t in hands):
        out.append('three hands needed')
    for part, ts in hits.items():
        limit = KICK_RATE if part == 'kick' else HAND_RATE
        ts = sorted(ts)
        out += [f'{part} at {1 / ((b - a) * riff.spb):.1f} a second' for a, b in zip(ts, ts[1:]) if 1 / ((b - a) * riff.spb) > limit]
    on = {round(n.start, 4) for n in riff.notes}
    kicks = hits.get('kick', [])
    return out, sum(round(t, 4) in on for t in kicks) / len(kicks)


# ---------------------------------------------------------------- reports

def report(p):
    print(f'\n{p.path.name}  [{p.head["type"]}]  {p.head["name"]}, {p.head["bpm"]} bpm, {p.head["meter"]}, {p.bars} bars')
    good = True
    for name, check in CHECKS:
        faults = check(p)
        good &= not faults
        print(f'  {"ok  " if not faults else "FAIL"} {name}' + ''.join(f'\n         {f}' for f in faults))
    for k, v in numbers(p).items():
        print(f'       {k:<16} {v}')
    return good


def render(binary, p):
    with tempfile.TemporaryDirectory() as d:
        wav, js = Path(d) / 'x.wav', Path(d) / 'x.json'
        r = subprocess.run([binary, '--riff', p.path, '--out', wav, '--json', js], capture_output=True, text=True)
        good = r.returncode == 0 and wav.stat().st_size > 1000 and bool(json.loads(js.read_text()))
        print(f'  {"ok  " if good else "FAIL"} renders' + ('' if good else f': {(r.stderr or r.stdout).strip()}'))
        return good


def self_test():
    """Every check has to pass the good riff and catch its own kind of damage."""
    good = load(ROOT / 'content/riffs/murtuma.riff')
    e = good.bars * good.beats
    n0 = good.notes[0]
    def swap(i, **kw):
        ns = list(good.notes); ns[i] = replace(ns[i], **kw); return replace(good, notes=ns)
    def add(*new):
        return replace(good, notes=sorted(good.notes + list(new), key=lambda n: n.start))
    fast = [replace(n0, start=8 + i / 8, length=.125, up=i % 2 == 1) for i in range(8)]
    downs = [replace(n0, start=8 + i / 4, length=.25, up=False) for i in range(4)]
    rest = [n for n in good.notes if not 8 <= n.start < 12]
    cases = {
        'one note per string': add(replace(n0, fret=3)),
        '24 frets': swap(4, fret=25),
        'stretch': add(replace(n0, string=9, fret=1, start=9.0, length=.5), replace(n0, string=8, fret=9, start=9.0, length=.5)),
        'position shifts': swap(5, fret=22),
        'picking rate': replace(good, notes=sorted(rest + fast, key=lambda n: n.start)),
        'picking rate, all down': replace(good, notes=sorted(rest + downs, key=lambda n: n.start), spb=60 / 140),
        'picking rate, tempo doubled': replace(good, spb=good.spb / 2),
        'bars full': replace(good, notes=rest),
        'bars full, too long': swap(-1, length=3.0),
        'turns back': replace(good, notes=[n for n in good.notes if n.start < e - 4]
                              + [replace(n, start=n.start + e - 4) for n in good.notes if n.start < 4]),
    }
    ok = not any(c(good) for _, c in CHECKS)
    print(f'{"ok  " if ok else "FAIL"} the good riff passes')
    for name, broken in cases.items():
        faults = dict(CHECKS)[name.split(',')[0]](broken)
        print(f'{"ok  " if faults else "FAIL"} caught: {name}: {faults[0] if faults else "nothing found"}')
        ok &= bool(faults)
    moved = replace(good, notes=[replace(n, fret=n.fret + 2) for n in good.notes])
    s = sum(similarity(good, moved)) / 3
    print(f'{"ok  " if s > .95 else "FAIL"} the same riff two frets up counts as the same: {s:.2f}')
    return ok and s > .95


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('files', nargs='*')
    ap.add_argument('--render', metavar='BIN')
    ap.add_argument('--self-test', action='store_true')
    a = ap.parse_args()
    if a.self_test:
        return 0 if self_test() else 1
    ok = True
    print(f'Limits: {BURST_RATE} alternate strokes a second for up to {BURST_STROKES}, {LONG_RATE} for longer, '
          f'{SAME_WAY_RATE} in one direction; shift {SHIFT_BASE_S * 1000:.0f} ms + {SHIFT_PER_FRET_S * 1000:.0f} ms a fret; '
          f'{HAND_SPAN} frets without a shift; stretch {MAX_CHORD_STRETCH}')
    paths = [Path(f) for f in a.files] or sorted((ROOT / 'content/riffs').glob('*.riff'))
    riffs = []
    for path in paths:
        riff = load(path)
        riffs.append(riff)
        ok &= report(riff)
        if a.render:
            ok &= render(a.render, riff)
        if a.files:
            continue
        bass = load(ROOT / 'content/bass' / path.name)
        ok &= report(bass)
        faults, fewer = check_bass(riff, bass)
        ok &= not faults
        print(f'  {"ok  " if not faults else "FAIL"} in step with the lowest note of the guitar, {fewer:.0%} fewer notes' + ''.join(f'\n         {f}' for f in faults))
        if a.render:
            ok &= render(a.render, bass)
        faults, together = check_drums(riff, ROOT / 'content/drums' / f'{path.stem}.drums')
        ok &= not faults
        print(f'\n{path.stem}.drums\n  {"ok  " if not faults else "FAIL"} drums, {together:.0%} of kicks on a guitar stroke' + ''.join(f'\n         {f}' for f in faults))
    if len(riffs) > 1:
        print('\nSimilarity (0 to 1): rhythm, melodic moves, both at once, mean')
        for i, p in enumerate(riffs):
            for q in riffs[i + 1:]:
                s = similarity(p, q)
                print(f'  {p.path.stem:<11} {q.path.stem:<11} ' + ' '.join(f'{x:.2f}' for x in s + [sum(s) / 3]))
    print('\n' + ('ALL PASS' if ok else 'FAILED'))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
