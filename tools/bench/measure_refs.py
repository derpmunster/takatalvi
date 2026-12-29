"""Measures the reference recordings the string engine is judged against. Measuring only: none of them ship or are committed.

    python3 -I tools/bench/measure_refs.py [/root/ref/recordings]

Needs numpy and soundfile. Expects, each unpacked into its own directory (sources and licences: docs/TAPPARSAW-STUDY.md):
  black-and-blue-basses/x/Samples/...      picked and fingered five-string basses, down to E0 (CC0)
  guitar-techs/x/P?_techniques, P?_singlenotes    raw guitar, palm mutes and open notes, down to E2 (CC BY 4.0)

Prints, per note: the true pitch, the inharmonicity B in f_n = n f0 sqrt(1 + B n^2), how fast partials fade in bands (dB/s),
the level 0.1 s and 0.3 s after the stroke against its first 50 ms, and how much brighter the first 40 ms are than 0.15 s later."""
import glob, os, sys
import numpy as np, soundfile as sf
np.seterr(all='ignore'); __import__('warnings').simplefilter('ignore')
R = sys.argv[1] if len(sys.argv) > 1 else '/root/ref/recordings'
hz = lambda m: 440 * 2 ** ((m - 69) / 12)
db = lambda v: 10 * np.log10(v + 1e-14)

def onset(x, sr):
    """Sample where the note starts: first 2 ms frame within 20 dB of the loudest of the first second."""
    k = int(.002 * sr); y = x[:int(1.2 * sr)]; e = (y[:len(y) // k * k].reshape(-1, k) ** 2).mean(1); return int(np.argmax(e > e.max() * .01)) * k

def stretch(x, sr, f0, top=2500, know=None):
    """f0 and B (or f0 alone, with B known: a muted note is too short to show it): of all pairs within 4 % and 0 to 60e-5, the one whose partials lie on the most peaks. Also how many it found."""
    n = 1 << 19; y = x[int(.05 * sr):int(min(len(x) / sr, 2.5) * sr)]; S = 20 * np.log10(abs(np.fft.rfft(y * np.hanning(len(y)), n)) + 1e-9); df = sr / n; w = int(f0 / df); m = int(top * 1.6 / df); S = S[:m + 2 * w]
    from numpy.lib.stride_tricks import sliding_window_view as sw
    s = max(1, w // 50); floor = np.interp(np.arange(len(S)), np.arange(0, len(S) - w, s) + w // 2, np.median(sw(S, w)[:len(S) - w:s], 1)); P = np.clip(S - floor - 10, 0, 25)
    best = (-1, 0, 0, 0); k = np.arange(1, int(top / f0) + 1)
    def score(f, B): q = np.round(k * f * np.sqrt(1 + B * k * k) / df).astype(int); q = q[q < m]; return P[q].sum(), (P[q] > 3).sum()
    for f in f0 * np.linspace(.965, 1.035, 176):
        for B in (np.arange(0, 60e-5, 1e-5) if know is None else [know]):
            v, c = score(f, B)
            if v > best[0]: best = (v, f, B, c)
    for f in best[1] * np.linspace(.9995, 1.0005, 21):
        for B in (best[2] + np.arange(-1e-5, 1.01e-5, .2e-5) if know is None else [know]):
            v, c = score(f, max(B, 0))
            if v > best[0]: best = (v, f, max(B, 0), c)
    return best[1:]

def fades(x, sr, f0, B, t0, t1, ks):
    """dB a second of each partial between t0 and t1, from the partial brought down to 0 Hz and smoothed over about 3 periods."""
    y = x[:int((t1 + .3) * sr)]; t = np.arange(len(y)) / sr; w = np.hanning(int(3 * sr / f0) | 1); w /= w.sum(); out = []
    from numpy.fft import rfft, fft, ifft
    m = len(y) + len(w); H = fft(w, m)
    for k in ks:
        z = ifft(fft(y * np.exp(-2j * np.pi * k * f0 * np.sqrt(1 + B * k * k) * t), m) * H)[len(w) // 2:len(w) // 2 + len(y)]; L = 20 * np.log10(abs(z) + 1e-9)
        a, b = int(t0 * sr), int(t1 * sr); s = L[a:b:64]; tt = np.arange(len(s)) * 64 / sr; ok = s > max(L[a:b].max() - 40, -88)
        out.append((L[a:int(a + .02 * sr)].mean(), -np.polyfit(tt[ok], s[ok], 1)[0] if ok.sum() > 12 else np.nan))
    return np.array(out)

def after(x, sr):
    """Level at 0.1 and 0.3 s against the first 50 ms (as TapparSAW's chugs116.py measures it), and the loudest 30 ms."""
    P = lambda a, b: db((x[int(a * sr):int(b * sr)] ** 2).mean()); return P(.085, .115) - P(0, .05), P(.285, .315) - P(0, .05)

def bright(x, sr):
    """Share of the sound over 1 kHz against the whole, dB, in the first 40 ms and at 0.15 to 0.19 s."""
    o = []
    for a in (0, .15):
        y = x[int(a * sr):int((a + .04) * sr)]; S = abs(np.fft.rfft(y * np.hanning(len(y)), 8192)) ** 2; f = np.arange(len(S)) * sr / 8192; o.append(db(S[(f > 1000) & (f < 6000)].sum() / S[(f > 20) & (f < 6000)].sum()))
    return o

BANDS = [(0, 100), (100, 250), (250, 500), (500, 1000), (1000, 2000), (2000, 4000)]
def row(name, X, sr, note, t0=.1, t1=1.5, know=None):
    r = []
    for x in X:
        x = x[onset(x, sr):]; f0, B, n = stretch(x, sr, hz(note), know=know); ks = np.arange(1, int(4000 / f0)); q = fades(x, sr, f0, B, t0, t1, ks); f = ks * f0 * np.sqrt(1 + B * ks ** 2)
        r.append([f0, B * 1e5, n, *after(x, sr), *bright(x, sr), *[np.nanmedian(q[(f >= a) & (f < b), 1]) if ((f >= a) & (f < b)).any() else np.nan for a, b in BANDS]])
    m = np.nanmedian(np.array(r), 0); print(f'{name:26s}{len(X):3d}{m[0]:8.2f}{m[1]:7.1f}{m[2]:4.0f} |{m[3]:7.1f}{m[4]:7.1f} |{m[5]:7.1f}{m[6]:7.1f} |' + ''.join(f'{v:7.1f}' for v in m[7:])); return m

def midi(p):
    """(seconds, note) of a MIDI file's notes."""
    b = open(p, 'rb').read(); div = int.from_bytes(b[12:14], 'big'); i = 14; ev, tm = [], [(0, 500000)]
    while i < len(b):
        j = i + 8; e = i = j + int.from_bytes(b[i + 4:i + 8], 'big'); t = st = 0
        while j < e:
            v = 0
            while True:
                c = b[j]; j += 1; v = v << 7 | c & 127
                if c < 128: break
            t += v
            if b[j] >= 128: st = b[j]; j += 1
            if st == 255:
                if b[j] == 0x51: tm.append((t, int.from_bytes(b[j + 2:j + 5], 'big')))
                j += 2 + b[j + 1]
            elif st in (240, 247): j += 1 + b[j]
            elif st >> 4 in (12, 13): j += 1
            else:
                if st >> 4 == 9 and b[j + 1] > 20: ev.append((t, b[j]))
                j += 2
    tm.sort(); sec = lambda t: sum((min(t, tm[k + 1][0] if k + 1 < len(tm) else t) - a) * q for k, (a, q) in enumerate(tm) if a < t) / 1e6 / div
    return [(sec(t), n) for t, n in sorted(ev)]

print(f'{"":26s}  n      f0   B*e5  np | dB at .1     .3 | >1kHz:0    .15 | fades, dB/s, bands from ' + ' '.join(str(a) for a, _ in BANDS))
D = R + '/black-and-blue-basses/x/Samples/'
if os.path.isdir(D):
    for name, pat, note in [('bass E0 pick (B str down)', 'babyblue/fake_det/*_e1_ff_*', 16), ('bass F#0 pick (same)', 'babyblue/fake_det/*_gb1_ff_*', 18), ('bass B0 pick', 'babyblue/reg/*_b1_ff_*', 23), ('bass C#1 pick', 'babyblue/reg/*_db2_ff_*', 25), ('bass E1 pick', 'babyblue/reg/*_e2_ff_*', 28), ('bass F#1 pick', 'babyblue/reg/*_gb2_ff_*', 30), ('bass A1 pick', 'babyblue/reg/*_a2_ff_*', 33), ('bass D2 pick', 'babyblue/reg/*_d3_ff_*', 38), ('bass G2 pick', 'babyblue/reg/*_g3_ff_*', 43), ('bass B0 fingers', 'darkblack/reg/*_b1_*', 23), ('bass C#1 fingers', 'darkblack/reg/*_db2_*', 25)]:
        X = [sf.read(p) for p in sorted(glob.glob(D + pat))]
        if X: row(name, [x for x, _ in X], X[0][1], note)
G = R + '/guitar-techs/x/'
for what, tech in (('open', 'singlenotes'), ('palm', 'techniques')):
    for pl in ('P1', 'P2'):
        w, m = sorted(glob.glob(f'{G}{pl}_{tech}/**/directinput/*' + ('PalmMute' if what == 'palm' else 'singlenotes') + '*.wav', recursive=True)), sorted(glob.glob(f'{G}{pl}_{tech}/**/*' + ('PalmMute' if what == 'palm' else 'singlenotes') + '*.mid', recursive=True))
        if not w or not m: continue
        x, sr = sf.read(w[0]); x = x if x.ndim == 1 else x[:, 0]; N = midi(m[0]); seen, string, last = {}, -1, 999; starts = [40, 45, 50, 55, 59, 64]
        for i, (t, n) in enumerate(N):
            if i and t - N[i - 1][0] < .5: continue
            if n < last - 5: string += 1                       # the players go up one string after the other
            last = n; s = x[max(0, int((t - .08) * sr)):int((t + 2.6) * sr)]
            if len(s) > sr: seen.setdefault((string, n - starts[min(max(string, 0), 5)]), []).append(s)
        for s in range(6):
            X = [q[0] for (a, f), q in sorted(seen.items()) if a == s and 0 <= f <= (4 if what == 'palm' else 0)]
            if what == 'palm':
                rr = []
                for (a, f), q in sorted(seen.items()):
                    if a == s and 0 <= f <= 4: rr.append((starts[s] + f, q[0]))
                for note, q in rr[:5 if s == 0 else 1]: row(f'{pl} palm string {6 - s} note {note}', [q], sr, note, .02, .4, 8e-5)
            elif X: row(f'{pl} open string {6 - s}', X, sr, starts[s])
for p in sorted(glob.glob(sys.argv[2] + '/*.wav')) if len(sys.argv) > 2 else []: # our own notes from `strings render <dir>`, measured alike
    x, sr = sf.read(p); nm = os.path.basename(p)[:-4]; note = {'Cs1': 25, 'Fs1': 30, 'B1': 35, 'E2': 40, 'Fs0': 18}[nm.split('_')[0]]; know = {25: 27e-5, 30: 16e-5, 35: 10.5e-5, 40: 7.5e-5, 18: 25e-5}[note]; row('ours ' + nm, [np.concatenate([np.zeros(480), x])], sr, note, .02 if 'palm0.0' not in nm else .1, .4 if 'palm0.0' not in nm else 1.5, know)
