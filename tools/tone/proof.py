"""The tone models in numbers. Run by tools/tone/run.sh proof [section ...]; sections: di attack bands even gap alias bass master rates blocks real"""
import subprocess, sys, os, glob
import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly, butter, sosfiltfilt

bench, out, *want = sys.argv[1:]
FS = 48000
db = lambda x: 20 * np.log10(np.maximum(np.abs(x), 1e-12))
rms = lambda x: float(db(np.sqrt(np.mean(np.square(x)) + 1e-30)))
def save(name, x, fs=FS):
    p = f'{out}/{name}.wav'; wavfile.write(p, fs, np.asarray(x, np.float32)); return p
def load(p): fs, x = wavfile.read(p); return (x if x.ndim == 1 else x[:, 0]).astype(float)
def run(chain, x, *sets, fs=FS, block=128, raw=False):
    """Through the models, with the latency taken off."""
    a = save('in', x, fs); b = f'{out}/out.wav'
    lat = int(subprocess.run([bench, 'run', chain, a, b, str(block), *sets], check=True, capture_output=True, text=True).stdout)
    y = load(b); return y if raw else np.concatenate([y[lat:], np.zeros(lat)])
def riff(kind, fs=FS):
    p = f'{out}/riff_{kind}_{fs}.wav'; subprocess.run([bench, 'riff', kind, p, str(fs)], check=True); return load(p)
def spectrum(x, fs=FS):
    n = 1 << 15; w = np.hanning(n); P = 0
    for a in range(0, len(x) - n + 1, n // 2): P = P + np.abs(np.fft.rfft(x[a:a + n] * w)) ** 2
    return np.fft.rfftfreq(n, 1 / fs), P
def band(x, lo, hi, fs=FS):
    f, P = spectrum(x, fs); k = (f >= lo) & (f < hi); return 10 * np.log10(P[k].sum() / P[f > 15].sum() + 1e-30)
def onset(x, at, fs=FS):
    """Crest over 100 ms, 10 to 90 % rise of the 2 ms level, level at 5, 100 and 200 ms (10, 30 and 30 ms long)."""
    w = x[at:at + int(.1 * fs)]; e = np.sqrt(np.convolve(w ** 2, np.ones(int(.002 * fs)) / int(.002 * fs), 'same')); top = e[:int(.05 * fs)].max(); i = lambda q: int(np.argmax(e > q * top))
    crest = db(np.abs(w).max()) - rms(w); L = lambda t, d: rms(x[at + int(t * fs):at + int((t + d) * fs)])
    return crest, (i(.9) - i(.1)) / fs * 1e3, L(0, .02) - L(.04, .06), L(.0, .05) - L(.085, .03), L(0, .05) - L(.2, .05)
GTR, BASS = 'gate,amp,cab', 'bass'
g, b = riff('guitar'), riff('bass')
STEP = int(.12 * FS); BAR = 'X-xxX-xxo---..X-xxx-X-..o-------....XxxxXxxxX-..'
stops = [i * STEP for i, c in enumerate(BAR) if c == '.' and BAR[i - 1] != '.']
def say(s, *v): print(f'{s:46s}', *[f'{x:8.2f}' if isinstance(x, (float, np.floating)) else f'{x:>8}' for x in v], flush=True)
def on(name): return not want or name in want

if on('di'):
    for n, x in (('guitar', g), ('bass', b)): say(f'{n} riff: peak, rms', db(np.abs(x).max()), rms(x))
if on('attack'):
    print('\nsingle mutes and riff strokes            crest dB  rise ms  first 20 ms over 40-100 | first 50 over 85-115 | over 200-250')
    for n, x, c in (('guitar', g, GTR), ('bass', b, BASS)):
        y = run(c, x); say(f'{n} levels out: peak, rms', db(np.abs(y).max()), rms(y)); at = [i * STEP for i, k in enumerate(BAR) if k == 'X' and BAR[i + 1] == '-']
        for m, z in (('in', x), ('out', y)): say(f'{n} {m}', *np.median([onset(z, a) for a in at], axis=0))
if on('bands'):
    print('\nshare of the power, dB:                     <60   60-100  100-200  200-300  300-600   600-1k    1k-2k    2k-4k    4k-6k    6k-10k   >10k | <100  300-600 %')
    E = [15, 60, 100, 200, 300, 600, 1000, 2000, 4000, 6000, 10000, 23000]
    for n, x, c in (('guitar', g, GTR), ('guitar, amp only', g, 'gate,amp'), ('bass', b, BASS)):
        for m, z in (('in', x), ('out', run(c, x))): say(f'{n} {m}', *[band(z, p, q) for p, q in zip(E, E[1:])], 100 * 10 ** (band(z, 15, 100) / 10), 100 * 10 ** (band(z, 300, 600) / 10))
if on('even'):
    print('\nneighbouring strokes: the same mute, every second one 5 dB quieter')
    for n, x, c in (('guitar', g, GTR), ('bass', b, BASS)):
        one = x[14 * STEP:14 * STEP + 2 * STEP].copy(); one[-240:] *= np.linspace(1, 0, 240); line = np.concatenate([one * (1 if i % 2 == 0 else 10 ** (-5 / 20)) for i in range(16)])
        for drive in (0, .6, 1):
            y = run(c, line, ('amp' if c == GTR else 'bass') + f'.0={drive}'); L = [rms(y[i * 2 * STEP:(i + 1) * 2 * STEP]) for i in range(16)]; say(f'{n}, drive {drive}: apart, dB; rms', float(np.mean(L[4:16:2]) - np.mean(L[5:16:2])), rms(y))
if on('gap'):
    print('\nafter a stop, with a noise floor of -70 dBFS, dB under the riff:          50-100 ms (worst, median) and 30-50 ms')
    noise = 10 ** (-70 / 20) * np.random.default_rng(1).standard_normal(len(g))
    for n, x, c in (('guitar', g, GTR), ('bass', b, BASS)):
        for m, z in (('hand stops the string', x + noise), ('signal cut dead', np.where(np.array([BAR[min(i // STEP, 95) % 48] == '.' for i in range(len(x))]), 0, x) + noise)):
            y = run(c, z); L = rms(y); late = [rms(y[s + int(.05 * FS):s + int(.1 * FS)]) - L for s in stops]; say(f'{n}, {m}', max(late), float(np.median(late)), max(rms(y[s + int(.03 * FS):s + int(.05 * FS)]) - L for s in stops))
        q = run(c, noise[:FS * 2]); say(f'{n}, noise alone: rms out', rms(q))
if on('alias'):
    print('\n5 kHz at -12 dBFS, everything at full drive:   worst false tone, all false tones, dB under the tone')
    N = 1 << 16
    for fs in (44100, 48000, 96000):
        k = int(5000 * N / fs) | 1; x = .25 * np.sin(2 * np.pi * k * np.arange(2 * N) / N)
        for c, s in (('amp', ['amp.0=1', 'amp.3=1']), ('amp,cab', ['amp.0=1', 'amp.3=1']), ('bass', ['bass.0=1', 'bass.3=1'])):
            Y = np.abs(np.fft.rfft(run(c, x, *s, fs=fs, raw=True)[N:] * np.blackman(N))) ** 2; f = np.arange(len(Y)); lim = int(20000 * N / fs); keep = np.ones(len(Y), bool); keep[:200] = False
            for h in range(1, 6): keep[max(0, h * k - 5):h * k + 6] = False
            keep[lim:] = False; tone = Y[k - 5:k + 6].sum(); say(f'{c} at {fs}', 10 * np.log10(3 * Y[keep].max() / tone + 1e-30), 10 * np.log10(Y[keep].sum() / tone + 1e-30))
if on('bass'):
    print('\nbass, clean bottom: a sine at 40 Hz, -12 dBFS; distortion under 130 Hz, dB and %')
    x = .25 * np.sin(2 * np.pi * 40 * np.arange(4 * FS) / FS)
    for d in (0, .6, 1):
        Y = np.abs(np.fft.rfft(run('bass', x, f'bass.0={d}')[2 * FS:3 * FS] * np.hanning(FS))) ** 2; r = 10 * np.log10((Y[70:130].sum() + Y[15:30].sum()) / Y[37:44].sum()); say(f'drive {d}', r, 100 * 10 ** (r / 20))
    f = np.array([31, 44, 62, 88, 105, 120, 130, 140, 155, 175, 200, 250, 350, 500]); t = np.arange(FS) / FS
    print('small-signal response, drive 0, dB (31 44 62 88 105 120 130 140 155 175 200 250 350 500 Hz)'); say('', *[rms(run('bass', .004 * np.sin(2 * np.pi * q * t), 'bass.0=0')[FS // 2:]) - rms(.004 * np.sin(2 * np.pi * q * t)) for q in f])
def truepeak(y, fs=FS): return max(db(np.abs(resample_poly(y, 16, 1)).max()), db(np.abs(y).max()))
if on('master'):
    print('\nmaster: true peak (16 times oversampled), rms in, rms out, crest in, crest out')
    mix = .55 * run(GTR, g) + .5 * np.roll(run(GTR, np.roll(g, 300)), 0) + .8 * run(BASS, b); n = np.random.default_rng(2).standard_normal(4 * FS)
    burst = np.sin(2 * np.pi * 11025.3 * np.arange(4 * FS) / FS + .7) * (np.arange(4 * FS) % 9000 < 3000) * 2
    for name, x in (('mix', mix), ('mix + 12 dB', 4 * mix), ('mix - 12 dB', mix / 4), ('white noise', .5 * n), ('11 kHz bursts at +6', burst), ('square 60 Hz +6', 2 * np.sign(np.sin(2 * np.pi * 60 * np.arange(4 * FS) / FS)))):
        for a in (0, .5, 1):
            y = run('master', x, f'master.0={a}'); say(f'{name}, amount {a}', truepeak(y), rms(x), rms(y), db(np.abs(x).max()) - rms(x), db(np.abs(y).max()) - rms(y))
if on('rates'):
    print('\nrates against 48 kHz: level; biggest difference in a third octave 40 Hz to 6.3 kHz, and to 10 kHz')
    C = [40 * 2 ** (i / 3) for i in range(25)]
    t3 = lambda y, fs: np.array([10 * np.log10(sum(P[(f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))]) / fs * 1) for f, P in [spec(y, fs)] for c in C])
    def spec(y, fs): P = np.abs(np.fft.rfft(y[:int(len(g) / FS * fs)])) ** 2 / fs; return np.fft.rfftfreq(int(len(g) / FS * fs), 1 / fs), P
    for n, x, c in (('guitar', g, GTR), ('bass', b, BASS), ('all through master', g, GTR + ',master')):
        ref = t3(run(c, x), FS); L = rms(run(c, x))
        for fs, up, dn in ((44100, 147, 160), (96000, 2, 1), (192000, 4, 1)):
            low = sosfiltfilt(butter(8, 18000, fs=FS, output='sos'), x); base = t3(run(c, low), FS); L = rms(run(c, low))
            y = run(c, resample_poly(low, up, dn), fs=fs); d = t3(y, fs) - base; say(f'{n} at {fs}', rms(y) - L, d[:23][np.argmax(np.abs(d[:23]))], d[np.argmax(np.abs(d))])
if on('blocks'):
    print('\nblocks of 1, 16, 128 and 2048: the same bytes?')
    for n, x, c in (('guitar and master', g, GTR + ',master'), ('bass and master', b, BASS + ',master')):
        ys = [run(c, x, block=k, raw=True) for k in (128, 1, 16, 2048)]; say(n, str(all(np.array_equal(ys[0], y) for y in ys)))
if on('real'):
    print('\nreal players: crest, rise, front, .1 s, .2 s in and out; shares <100 and 300-600 %; stroke spread in and out')
    for name, start in (('P1', None), ('P2', None)):
        fs, w = wavfile.read(f'/root/ref/recordings/guitar-techs/x/{name}_techniques/audio/directinput/directinput_PalmMute.wav', mmap=False)
        w = (w if w.ndim == 1 else w[:, 0])[:fs * 60].astype(float) / 2 ** 31; w *= .25 / np.abs(w).max()
        e = np.sqrt(np.convolve(w ** 2, np.ones(240) / 240, 'same'))[::48]; at = []; i = 50 # a stroke: 12 dB up within 10 ms
        while i < len(e) - 300:
            if e[i + 10] > 4 * e[i] and e[i + 10:i + 40].max() > .02: m = np.abs(w[i * 48:i * 48 + 2400]); at.append(i * 48 + int(np.argmax(m > .3 * m.max())) - 48); i += 200
            else: i += 1
        y = run(GTR, w)
        for m, z in (('in', w), ('out', y)): say(f'{name} {m} ({len(at)} strokes)', *np.median([onset(z, a) for a in at], axis=0), 100 * 10 ** (band(z, 15, 100) / 10), 100 * 10 ** (band(z, 300, 600) / 10), float(np.std([rms(z[a:a + 9600]) for a in at])))
    x = np.concatenate([load(p)[:int(.35 * 44100)] for p in sorted(glob.glob('/root/ref/recordings/black-and-blue-basses/x/Samples/darkblack/reg/darkblack_db2_*.wav'))]) / 2 ** 31
    x = resample_poly(x, 160, 147); x *= .25 / np.abs(x).max(); y = run('bass', x)
    for m, z in (('in', x), ('out', y)): say(f'picked C#1 bass {m}', rms(z), 100 * 10 ** (band(z, 15, 130) / 10), 100 * 10 ** (band(z, 300, 600) / 10))
