#!/usr/bin/env python3
"""Are the instrument's presets equally loud, unlike each other, and are their macros worth a hand?

    check_presets.py                    all in content/presets/instrument
    check_presets.py NAME ...           only these, against all others of their group
    check_presets.py --quick            without the macros
    check_presets.py --wav DIR          also leaves what was played there, as it sounds in the plugin

Plays each preset with takatalvi-render, on the riff of its group in tools/presets/riffs. Exit code 0 if all is well.
It hears nothing: it says whether two presets differ, not whether they are good.
"""
import argparse, itertools, os, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np
from scipy.io import wavfile

ROOT = Path(__file__).resolve().parents[2]
RENDER = ROOT / 'build/tools/takatalvi-render'
RIFFS = ROOT / 'tools/presets/riffs'
LOUDNESS = -12.7         # LUFS; every group's first aim is what a new plugin has, on the rhythm riff
TOLERANCE = 0.5          # LU, so that two of a group are never more than 1 apart
PEAK = -1.0              # dBTP
APART = 3.0              # two presets of a group: how unlike they have to be, see unlike()
MOVES = 1.0              # a macro from end to end, the same measure
JUMP = 8.0               # LU: no macro makes it louder or quieter than this
LEAD = {'lead': 'lead', 'clean': 'clean'}
EDGES = [30, 60, 100, 160, 250, 400, 630, 1000, 1600, 2500, 4000, 6300, 10000]


def play(preset, sets=(), out=None):
    """The preset's file, some parameters turned from the start, and what comes out."""
    group = re.search(r'^group:\s*(\S+)', preset.read_text(), re.M).group(1)
    with tempfile.TemporaryDirectory() as d:
        wav = Path(d) / 'x.wav'
        command = [RENDER, '--preset', preset, '--riff', RIFFS / f'{LEAD.get(group, "rhythm")}.riff', '--out', wav, '--json', Path(d) / 'x.json', '--tail', '1.5']
        if group == 'bass': command += ['--bass', RIFFS / 'bass.riff', '--solo', 'bass']
        for name, value in sets: command += ['--set', '0', name, str(value)]
        run = subprocess.run([str(c) for c in command], capture_output=True, text=True)
        if run.returncode: sys.exit(f'{preset.name}: {run.stderr or run.stdout}')
        import json
        report = json.loads((Path(d) / 'x.json').read_text())
        rate, x = wavfile.read(wav)
        if out: (out / f'{preset.stem}.wav').write_bytes(wav.read_bytes())
    x = x.astype(np.float64) / (np.iinfo(x.dtype).max if np.issubdtype(x.dtype, np.integer) else 1)
    return describe(rate, x) | {'lufs': report['integrated_lufs'], 'peak': report['true_peak_dbtp'], 'clicks': len(report['clicks']['output'])}


def db(v): return 10 * np.log10(np.maximum(v, 1e-12))


def describe(rate, x):
    mid, side = x.mean(axis=1), (x[:, 0] - x[:, 1]) / 2
    f, power = np.fft.rfftfreq(len(mid), 1 / rate), np.abs(np.fft.rfft(mid)) ** 2 + np.abs(np.fft.rfft(side)) ** 2
    bands = db(np.array([power[(f >= a) & (f < b)].sum() for a, b in zip(EDGES, EDGES[1:])]))
    n = rate // 100
    frames = db((mid[:len(mid) // n * n].reshape(-1, n) ** 2).mean(axis=1))
    loud = np.percentile(frames, 95)
    return {'bands': bands - db((10 ** (bands / 10)).sum()),
            'fall': float(loud - np.percentile(frames, 25)),                      # how deep the holes are
            'punch': float(db(np.max(mid ** 2)) - db(np.mean(mid ** 2))),
            'width': float(db(np.mean(side ** 2)) - db(np.mean(mid ** 2)))}


def unlike(a, b):
    """In dB: how far the spectra lie apart, and a little of what the holes, the punch and the width say."""
    bands = np.maximum(a['bands'], -45) - np.maximum(b['bands'], -45)
    others = np.array([min(20, max(-20, a[k] - b[k])) / 2 for k in ('fall', 'punch', 'width')])
    return float(np.sqrt(np.mean(np.concatenate([bands, others]) ** 2)))


def main():
    ask = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ask.add_argument('names', nargs='*'); ask.add_argument('--quick', action='store_true'); ask.add_argument('--wav', type=Path); ask.add_argument('--bands', action='store_true')
    o = ask.parse_args()
    if o.wav: o.wav.mkdir(parents=True, exist_ok=True)
    files = sorted((ROOT / 'content/presets/instrument').glob('*.preset'))
    group = {p: re.search(r'^group:\s*(\S+)', p.read_text(), re.M).group(1) for p in files}
    chosen = [p for p in files if not o.names or p.stem in o.names]
    faults = []
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        near = [p for p in files if any(group[p] == group[q] for q in chosen)]
        sound = dict(zip(near, pool.map(lambda p: play(p, out=o.wav), near)))
        turned = {}
        if not o.quick:
            jobs = [(p, m, v) for p in chosen for m in range(1, 9) for v in (0, 1)]
            turned = dict(zip(jobs, pool.map(lambda j: play(j[0], [(f'macro_{j[1]}', j[2])]), jobs)))

    for p in chosen:
        s = sound[p]
        print(f"{p.stem:14} {group[p]:10} {s['lufs']:6.1f} LUFS  {s['peak']:5.1f} dBTP  holes {s['fall']:4.1f}  punch {s['punch']:4.1f}  width {s['width']:5.1f}")
        if o.bands: print('    ' + ' '.join(f'{b:5.0f}' for b in EDGES[:-1]) + '\n    ' + ' '.join(f'{b:5.1f}' for b in s['bands']))
        if abs(s['lufs'] - LOUDNESS) > TOLERANCE: faults.append(f"{p.stem} is {s['lufs'] - LOUDNESS:+.1f} LU off")
        if s['peak'] > PEAK: faults.append(f"{p.stem} peaks at {s['peak']:.1f} dBTP")
        if o.quick: continue
        names = dict(re.findall(r'^macro (\d):\s*(.+?)\s+[\d.]+\s*\|', p.read_text(), re.M))
        line = []
        for m in range(1, 9):
            low, high = turned[p, m, 0], turned[p, m, 1]
            way = unlike(low, high) + abs(high['lufs'] - low['lufs']) / 2
            line.append(f"{names.get(str(m), '?')} {way:.1f}")
            if way < MOVES: faults.append(f"{p.stem}: {names.get(str(m))} does next to nothing ({way:.1f})")
            for end, x in (('down', low), ('up', high)):
                if abs(x['lufs'] - s['lufs']) > JUMP: faults.append(f"{p.stem}: {names.get(str(m))} all the way {end} is {x['lufs'] - s['lufs']:+.1f} LU")
                if x['peak'] > PEAK: faults.append(f"{p.stem}: {names.get(str(m))} all the way {end} peaks at {x['peak']:.1f} dBTP")
        print('    ' + ', '.join(line))
    for a, b in itertools.combinations(near, 2):
        if group[a] == group[b] and (a in chosen or b in chosen):
            d = unlike(sound[a], sound[b])
            print(f'    {a.stem} and {b.stem}: {d:.1f} apart')
            if d < APART: faults.append(f'{a.stem} and {b.stem} are too much alike ({d:.1f})')
    print('\n'.join(['', *faults]) if faults else f'\n{len(chosen)} presets, nothing wrong')
    return bool(faults)


if __name__ == '__main__': sys.exit(main())
