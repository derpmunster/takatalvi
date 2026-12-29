"""How the sound of a stroke is spread over the bands, at the start (0 to 60 ms) and at 0.15 to 0.21 s. Recordings beside our own notes.
    python3 -I tools/bench/onset_spectrum.py [our wav ...]
Half-octave bands in dB against the whole; `lvl` is the late window against the early one. Recordings: see measure_refs.py."""
import glob, re, sys
import numpy as np, soundfile as sf
R = '/root/ref/recordings/'; E = 62.5 * 2 ** (np.arange(-3, 14) / 2)   # 22 Hz to 5.7 kHz
def start(x, sr):
    k = int(.001 * sr); e = (x[:len(x) // k * k].reshape(-1, k) ** 2).mean(1); return max(0, int(np.argmax(e > e.max() * .02)) * k - int(.002 * sr))
def bands(x, sr, a, b):
    y = x[int(a * sr):int(b * sr)].copy(); n = len(y); r = int(.004 * sr); w = np.ones(n); w[-6 * r:] = np.linspace(1, 0, 6 * r); w[:r] = np.linspace(0, 1, r) if a > 0 else 1; S = abs(np.fft.rfft(y * w, 1 << 16)) ** 2; f = np.arange(len(S)) * sr / 65536
    t = S[(f > 20) & (f < 6000)].sum(); return np.array([10 * np.log10(S[(f >= u) & (f < v)].sum() / t + 1e-12) for u, v in zip(E[:-1], E[1:])]), 10 * np.log10(t + 1e-20)
def show(name, X):
    r = []
    for x, sr in X:
        x = x[start(x, sr):]; a, la = bands(x, sr, 0, .06); b, lb = bands(x, sr, .15, .21); r.append(np.concatenate([a, b, [lb - la]]))
    m = np.median(np.array(r), 0); k = len(E) - 1; one = lambda v: ''.join(f'{max(u, -99):5.0f}' for u in v); print(f'{name:22s} {one(m[:k])} |lvl{m[-1]:6.1f}\n{"   0.15 s":22s} {one(m[k:2 * k])}')
print(f'{"":22s} ' + ''.join(f'{v:5.0f}' for v in E[:-1]))
if len(sys.argv) > 1:
    for p in sys.argv[1:]: show(p.split('/')[-1][:-4], [sf.read(p)])
else:
    D = R + 'black-and-blue-basses/x/Samples/babyblue/'
    for n, p in (('bass E0 pick', 'fake_det/*_e1_ff_*'), ('bass F#0', 'fake_det/*_gb1_ff_*'), ('bass B0', 'reg/*_b1_ff_*'), ('bass B0 softer', 'reg/*_b1_f_*'), ('bass C#1', 'reg/*_db2_ff_*'), ('bass E1', 'reg/*_e2_ff_*'), ('bass F#1', 'reg/*_gb2_ff_*'), ('bass B1', 'reg/*_b2_ff_*'), ('bass E2', 'reg/*_e3_ff_*')): show(n, [sf.read(q) for q in sorted(glob.glob(D + p))])
    for pl, w, kind in (('P1', 'directinput_allsinglenotes', 'singlenotes'), ('P2', 'directinput_allsinglenotes', 'singlenotes'), ('P1', 'directinput_PalmMute', 'techniques'), ('P2', 'directinput_PalmMute', 'techniques')):
        x, sr = sf.read(f'{R}guitar-techs/x/{pl}_{kind}/audio/directinput/{w}.wav'); x = x if x.ndim == 1 else x[:, 0]; tag = f'{pl} {"palm" if "Palm" in w else "open"}'
        g = [i for i in range(int(len(x) / sr / 4) - 1)]; cut = lambda i: (x[max(0, int((4 * i - .1) * sr)):int((4 * i + 1.5) * sr)], sr)   # one note every 4 s, from low E up a semitone at a time
        show(tag + ' E2-F#2', [cut(i) for i in g[1 if pl == 'P1' and 'Palm' not in w else 0:3]]); show(tag + ' G2-A2', [cut(i) for i in g[3:6]]); show(tag + ' A2(5th)-B2', [cut(i) for i in g[23:26]])
