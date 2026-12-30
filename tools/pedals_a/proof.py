"""The seven pedals in numbers, on the modelled strings and with the modelled amp and cabinet.
Run by tools/pedals_a/run.sh proof [section ...]; sections: level bands routa paine isku pakkanen ahjo halla railo.
What must stay true at every rate and block, with moving knobs and with wild input, is in tests/pedals_a_tests.cpp."""
import subprocess, sys
import numpy as np
from scipy.io import wavfile
from scipy.signal import bilinear, butter, lfilter, sosfiltfilt

bench, content, out, *want = sys.argv[1:]
FS = 48000
BENDS = (('routa', 0), ('routa', 1), ('paine', 0), ('isku', 0), ('pakkanen', 0), ('pakkanen', 1), ('ahjo', 0), ('ahjo', 1), ('halla', 0), ('railo', 0))
db = lambda x: 20 * np.log10(np.maximum(np.abs(x), 1e-12))
rms = lambda x: float(db(np.sqrt(np.mean(np.square(x)) + 1e-30)))
peak = lambda x: float(db(np.abs(x).max()))
part = lambda x, a, b: rms(x[int(a * FS):int(b * FS)])
def on(name): return not want or name in want
def say(s, *v): print(f'{s:44s}', *[f'{x:8.2f}' if isinstance(x, (float, np.floating)) else f'{x:>8}' for x in v], flush=True)
def load(p): return wavfile.read(p)[1].astype(float)
def save(name, x): p = f'{out}/{name}.wav'; wavfile.write(p, FS, np.asarray(x, np.float32)); return p
def sh(*a): subprocess.run([bench, *map(str, a)], check=True, stdout=subprocess.DEVNULL)
def riff(name, *noise): p = f'{out}/{name}.wav'; sh('riff', f'{content}/riffs/{name}.riff', p, FS, *noise); return load(p)
def notes(seconds, *n): sh('notes', f'{out}/notes.wav', FS, seconds, *n); return load(f'{out}/notes.wav')
def run(chain, x, *knobs, clean=None):
    sh('run', chain, save('in', x), save('clean', x if clean is None else clean), f'{out}/out.wav', *knobs); return load(f'{out}/out.wav')[:, 0]
def spectrum(x, n=1 << 15):
    w = np.hanning(n); P = sum(np.abs(np.fft.rfft(x[a:a + n] * w)) ** 2 for a in range(0, len(x) - n + 1, n // 2)); return np.fft.rfftfreq(n, 1 / FS), P
EDGES = [30, 80, 160, 320, 640, 1250, 2500, 5000, 12000]
def bands(x): f, P = spectrum(x); return np.array([10 * np.log10(P[(f >= a) & (f < b)].sum() / P[f > 20].sum() + 1e-30) for a, b in zip(EDGES, EDGES[1:])])
def loudness(x):
    """K-weighted, without a gate."""
    f, g, q = 1681.97, 3.99984, .70717; k = np.tan(np.pi * f / FS); h = 10 ** (g / 20); m = h ** .4996667741545416; a = 1 + k / q + k * k
    y = lfilter([(h + m * k / q + k * k) / a, 2 * (k * k - h) / a, (h - m * k / q + k * k) / a], [1, 2 * (k * k - 1) / a, (1 - k / q + k * k) / a], x)
    f, q = 38.1355, .5003270373; k = np.tan(np.pi * f / FS); a = 1 + k / q + k * k
    return rms(lfilter([1, -2, 1], [1, 2 * (k * k - 1) / a, (1 - k / q + k * k) / a], y))
def strokes(x, a, b, first=2, last=12): return float(np.mean([part(x, .5 * i + a, .5 * i + b) for i in range(first, last)]))
def label(p, m): return f'{p} {m}' if p in ('routa', 'pakkanen', 'ahjo') else p

noisy = riff('murtuma', -70); x = riff('murtuma'); y = run('rig', x)
chug = notes(6.2, *[f'{.5 * i}:0:0:0.7:{.9 if i % 2 == 0 else .75}:0' for i in range(12)]) # palm-muted C#1

if on('level'):
    print('\ndefaults, on Murtuma               change of: rms (before the amp, after the cabinet) | loudness (same) | highest peak (same) | rms on Kiskot (same) | noise in a rest under the riff: in, out')
    z = riff('kiskot'); other = (z, run('rig', z)); rest = part(noisy, 18, 18.3) - rms(noisy)
    for p, m in BENDS:
        k = f'{p}.mode={m}'; o = [run(p, x, k), run(p, y, k, clean=x)]; n = run(p, noisy, k)
        say(label(p, m), *[f(a) - f(b) for f in (rms, loudness, peak) for a, b in zip(o, (x, y))], *[rms(run(p, q, k, clean=other[0])) - rms(q) for q in other], rest, max(-200., part(n, 18, 18.3) - rms(n)))
if on('bands'):
    print('\nshare of each octave, dB, against the riff without the pedal\n' + ' ' * 44, *[f'{e:>8}' for e in EDGES[:-1]], 'Hz up')
    say('the riff itself', *bands(x)); say('through amp and cabinet', *bands(y))
    for p, m in BENDS:
        k = f'{p}.mode={m}'; z = run(p, x, k)
        say(label(p, m) + ', on the strings', *(bands(z) - bands(x))); say('  then the amp', *(bands(run('rig', z, clean=x)) - bands(y))); say('  after the cabinet', *(bands(run(p, y, k, clean=x)) - bands(y)))
if on('routa'):
    print('\nRouta')
    k = notes(2, '0.5:0:0:0.7:0.9:1.0') + 10 ** (-70 / 20) * np.random.default_rng(2).standard_normal(2 * FS)
    moved = int(.49 * FS) + np.flatnonzero(np.abs(k[int(.49 * FS):]) > 2 * 10 ** (-55 / 20))[0]
    for hold in (0, .2, .5):
        g = 2 * run('routa', np.full(len(k), .5), f'routa.hold={hold}', clean=k); late = np.arange(len(g)) >= FS
        say(f'hold {hold}: ms to open, to start closing, shut', 1e3 * (np.flatnonzero(g > .9)[0] - moved) / FS, 1e3 * (np.flatnonzero(late & (g < .999))[0] / FS - 1), 1e3 * (np.flatnonzero(late & (g < .001))[0] / FS - 1))
if on('paine'):
    print('\nPaine: single strokes, every second one weaker')
    n = notes(6.2, *[f'{.5 * i}:0:0:0.7:{.9 if i % 2 == 0 else .55}:0' for i in range(12)]); z = run('paine', n)
    for w, s in (('in', n), ('out', z)): say(w + ': .3 s over .1 s; strong over weak', strokes(s, .285, .315) - strokes(s, .085, .115), float(np.mean([part(s, i, i + .45) - part(s, i + .5, i + .95) for i in (2, 3, 4, 5)])))
    say('first 10 ms, highest peak, change', strokes(z, 0, .01) - strokes(n, 0, .01), peak(z) - peak(n))
    t = np.arange(4 * FS) / FS; f, P = spectrum(run('paine', .1 * np.sin(2 * np.pi * 34.65 * t))[FS:], 1 << 17); h = [P[abs(f - 34.65 * k) < 3].sum() for k in range(1, 6)]
    say('distortion of a steady 34.65 Hz, %', 100 * float(np.sqrt(sum(h[1:]) / h[0])))
if on('isku'):
    print('\nIsku, change of:                             0-20 ms  above 700 Hz  .1-.4 s .3-.45 s  highest peak')
    high = lambda s: sosfiltfilt(butter(4, 700, 'high', fs=FS, output='sos'), s)
    amped = run('rig', chug)
    def row(name, a, b): say(name, strokes(b, 0, .02) - strokes(a, 0, .02), strokes(high(b), 0, .02) - strokes(high(a), 0, .02), strokes(b, .1, .4) - strokes(a, .1, .4), strokes(b, .3, .45) - strokes(a, .3, .45), peak(b) - peak(a))
    for name, k in (('default', []), ('Strike 0', ['isku.strike=0']), ('Strike 1', ['isku.strike=1']), ('Body 0', ['isku.strike=.5', 'isku.body=0']), ('Body 1', ['isku.strike=.5', 'isku.body=1'])):
        z = run('isku', chug, *k); row(name + ', on the strings', chug, z); row('  then the amp', amped, run('rig', z, clean=chug)); row('  after the cabinet', amped, run('isku', amped, *k, clean=chug))
if on('pakkanen'):
    print('\nPakkanen, a tone of 1 kHz at -26 dBFS: harmonics 2 to 5, dB under it')
    t = np.arange(2 * FS) / FS
    for m in (0, 1): f, P = spectrum(run('pakkanen', .05 * np.sin(2 * np.pi * 1000 * t), f'pakkanen.mode={m}')[FS:]); h = [P[abs(f - 1000 * k) < 20].sum() for k in range(1, 6)]; say('Bite' if m else 'Tight', *[10 * np.log10(v / h[0] + 1e-30) for v in h[1:]])
if on('ahjo'):
    print('\nAhjo without an amp, against amp and cabinet: share of each octave, dB; then .3 s after a stroke over its first 50 ms')
    fall = lambda s: strokes(s, .285, .315) - strokes(s, 0, .05)
    say('the strings', *[''] * 8, fall(chug)); say('amp and cabinet', *[''] * 8, fall(run('rig', chug)))
    for m, name in enumerate(('Forge', 'Saw')): say(name, *(bands(run('ahjo', x, f'ahjo.mode={m}')) - bands(y)), fall(run('ahjo', chug, f'ahjo.mode={m}')))
    f, a = spectrum(run('ahjo', x, 'ahjo.mode=1', 'ahjo.mid=0')); f, b = spectrum(run('ahjo', x, 'ahjo.mode=1', 'ahjo.mid=1')); k = (f > 900) & (f < 1400); say('Saw, 900 to 1400 Hz, Mid from end to end', 10 * np.log10(b[k].sum() / a[k].sum()))
if on('halla'):
    print('\nHalla: level after a stroke over the first .1 s')
    n = notes(9, '0.2:0:0:0.7:0.8:0', '2.5:0:0:0:0.8:0'); T = {.2: (.3, .8, 1.8), 2.5: (.8, 3, 6)}
    for k in ([], ['halla.tear=0'], ['halla.tear=1']):
        z = run('halla', n, *k)
        for s, name in ((.2, 'palm-muted C#1'), (2.5, 'open C#1')):
            for w, q in ((('in', n),) if not k else ()) + ((k[0] if k else 'default', z),): say(f'{name}, {w}, at {T[s]} s', *[max(-200., part(q, s + d, s + d + .1) - part(q, s, s + .1)) for d in T[s]])
if on('railo'):
    print("\nRailo, one octave alone: dB beside the octave's own lines; level against the string; ms to half of the peak (string itself 1.5)")
    def beside(s, tones):
        w = s[int(.35 * FS):int(1.35 * FS)]; P = np.abs(np.fft.rfft(w * np.hanning(len(w)), 1 << 18)) ** 2; f = np.fft.rfftfreq(1 << 18, 1 / FS); near = np.zeros(len(f), bool); r = (f > 15) & (f < 2400)
        for t in tones: near |= np.abs(f - t * np.round(f / t)) < 3
        return 10 * np.log10(P[r & ~near].sum() / P[r].sum())
    def rise(s): a = np.abs(s[int(.2 * FS):int(.6 * FS)]); return 1e3 * float(np.argmax(a > a.max() / 2)) / FS
    C, E = 34.65, 82.41
    for name, n, tones in (('C#1', ['0:0:0'], [C]), ('palm-muted C#1', ['0:0:.7'], [C]), ('E2', ['3:0:0'], [E]), ('E4', ['8:0:0'], [329.63]), ('C#1 and its fifth', ['0:0:0', '1:2:0'], [C, C * 1.4983]), ('E2 and its fifth', ['3:0:0', '4:2:0'], [E, E * 1.4983]),
                           ('E2, fifth and octave', ['3:0:0', '4:2:0', '5:2:0'], [E, E * 1.4983]), ('C#1 and D2', ['0:0:0', '2:3:0'], [C, 73.42]), ('E minor', ['3:0:0', '4:2:0', '5:2:0', '6:0:0'], [E, E * 1.4983, 196.0])):
        s = notes(1.8, *[f'0.2:{i}:0.8:0' for i in n]); r = [name, beside(s, tones)]
        for knobs, times in ((['railo.down=1', 'railo.up=0'], .5), (['railo.down=0', 'railo.up=1'], 2)): z = run('railo', s, 'railo.dry=0', 'railo.tone=1', *knobs); r += [beside(z, [times * t for t in tones]), part(z, .35, 1.35) - part(s, .35, 1.35), rise(z)]
        say(*r)
