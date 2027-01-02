"""The strings: gauge, tension and inharmonicity for the nine-string guitar, the six-string and the bass. python3 -I tools/bench/physics.py

Tension     T = UW (2 L f)^2 / 386.4   (pounds; UW in pounds an inch, L in inches), the string makers' formula.
UW          from a maker's published chart for plain and nickel-wound guitar strings up to .080 (link in docs/TAPPARSAW-STUDY.md);
            above it UW = 0.1797 gauge^2, which is that chart's own .080 and within 0.5 % its .074: an extrapolation.
Stiffness   B = pi^3 E d^4 / (64 T L^2), E = 200 GPa, d the core that bends (a plain string: all of it). Makers don't publish cores. d comes from B measured
            on recordings, turned round through the same formula, and drawn straight between them:
            .026 -> .0140, .036 -> .0160, .046 -> .0169 (TapparSAW's 7 to 10e-5 on a 25.5 inch electric, usual gauges assumed) and
            .130 -> .0258 (our 15.6e-5 on a recorded 34 inch bass's B0, gauge assumed). Take B as right within about a factor of 1.5.
A fret      multiplies B by 2^(fret/6), since L shrinks and T stays."""
import math
IN, LB = .0254, 4.448
PLAIN = {.009: 1.794e-5, .012: 3.19e-5, .016: 5.671e-5, .020: 8.861e-5}
WOUND = {.022: 9.184e-5, .032: 1.9347e-4, .042: 3.2279e-4, .056: 5.7598e-4, .074: 9.8869e-4}
CORE = [(.026, .0140), (.036, .0160), (.046, .0169), (.130, .0258)]
def core(g):
    k = max(i for i in range(len(CORE) - 1) if i == 0 or CORE[i][0] <= g); (a, u), (b, v) = CORE[k], CORE[k + 1]; return u + (v - u) * (g - a) / (b - a)
def partials(f, B, top): 
    n = 1
    while (n + 1) * f * math.sqrt((1 + B * (n + 1) ** 2) / (1 + B)) < top: n += 1
    return n
def string(name, g, L, midi):
    f = 440 * 2 ** ((midi - 69) / 12); uw = PLAIN.get(g) or WOUND.get(g) or .1797 * g * g; d = g if g in PLAIN else core(g); T = uw * (2 * L * f) ** 2 / 386.4
    B = math.pi ** 3 * 2e11 * (d * IN) ** 4 / (64 * T * LB * (L * IN) ** 2); up = lambda k: f * k * math.sqrt((1 + B * k * k) / (1 + B))
    print(f'{name:5s}{f:8.2f} Hz  .{round(g * 1000):03d}{"p" if g in PLAIN else "w"}{"" if g in PLAIN or g in WOUND else "*"}  core .{round(d * 1e4):04d}  {T:5.1f} lb {T * LB:5.0f} N  B {B * 1e5:5.1f}e-5  partial 10 {1200 * math.log2(up(10) / f / 10):+5.0f} c, 40 {1200 * math.log2(up(40) / f / 40):+5.0f} c  to 5 kHz: {partials(f, B, 5000):3d} (harmonic {int(5000 / f)})')
print('Guitar, 28 inch scale (* gauge beyond the chart)')
for a in [('C#1', .100, 28, 25), ('F#1', .074, 28, 30), ('B1', .056, 28, 35), ('E2', .042, 28, 40), ('A2', .032, 28, 45), ('D3', .022, 28, 50), ('G3', .016, 28, 55), ('B3', .012, 28, 59), ('E4', .009, 28, 64)]: string(*a)
print('Drop tuning: the same .100 down to B0'); string('B0', .100, 28, 23)
print('Six-string, 24.75 inch scale, tuned down to C#')
for a in [('C#2', .056, 24.75, 37), ('F#2', .042, 24.75, 42), ('B2', .032, 24.75, 47), ('E3', .020, 24.75, 52), ('G#3', .016, 24.75, 56), ('C#4', .012, 24.75, 61)]: string(*a)
print('Bass, 35 inch scale')
for a in [('F#0', .145, 35, 18), ('B0', .130, 35, 23), ('E1', .105, 35, 28), ('A1', .080, 35, 33), ('D2', .065, 35, 38), ('G2', .045, 35, 43)]: string(*a)
