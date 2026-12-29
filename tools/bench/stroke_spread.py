"""How much strokes of one note differ: standard deviation over the takes, in dB, of the level and of each octave's share.
    python3 -I tools/bench/stroke_spread.py [folder that `notes.sh wav` filled]
First 0.15 s of each stroke. Recorded basses (eight strokes a note, one player) beside our own eight takes."""
import glob, sys
import numpy as np, soundfile as sf
E = [60, 125, 250, 500, 1000, 2000, 4000]; D = '/root/ref/recordings/black-and-blue-basses/x/Samples/babyblue/reg/'
db = lambda v: 10 * np.log10(v + 1e-30)
def row(name, files):
    R = []
    for p in files:
        x, sr = sf.read(p); x = x if x.ndim == 1 else x[:, 0]; k = int(.002 * sr); e = (x[:int(1.2 * sr) // k * k].reshape(-1, k) ** 2).mean(1)
        i = int(np.argmax(e > e.max() * .01)) * k; y = x[i:i + int(.15 * sr)]; S = abs(np.fft.rfft(y * np.hanning(len(y)), 1 << 15)) ** 2; f = np.arange(len(S)) * sr / 32768
        R.append([db((y ** 2).mean())] + [db(S[(f >= a) & (f < b)].sum() / S.sum()) for a, b in zip(E, E[1:])])
    if len(R) > 1: print(f'{name:18s}{len(R):3d}' + ''.join(f'{v:7.2f}' for v in np.array(R).std(0, ddof=1)))
print(f'{"":18s}  n  level' + ''.join(f'{a:7d}' for a in E[:-1]))
for n, p in (('bass B0', 'b1'), ('bass C#1', 'db2'), ('bass E1', 'e2'), ('bass F#1', 'gb2'), ('bass A1', 'a2')): row(n, sorted(glob.glob(f'{D}*_{p}_ff_*')))
if len(sys.argv) > 1:
    for n in ('bass_B0', 'bass_Cs1', 'bass_E1', 'bass_Cs1_palm_.7', 'Cs1_open', 'Cs1_palm_.7', 'Fs1_palm_.7'): row('ours ' + n, [q for q in glob.glob(f'{sys.argv[1]}/*{n}.wav') if q.endswith(('/' + n + '.wav', f'_{n}.wav')) and (n.startswith('bass') or 'bass' not in q)])
