// Three ways to make a stiff, damped string, for tools/bench/strings.cpp. A study, not the production string.
// No JUCE, no allocation after setup. V is a SIMD vector: 4 wide on plain x86-64 (and NEON), 8 wide with AVX2.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
#include <vector>

#ifdef __AVX2__
constexpr int W = 8;
#else
constexpr int W = 4;
#endif
typedef float V __attribute__((vector_size(W * 4), aligned(W * 4)));
typedef int VI __attribute__((vector_size(W * 4)));
inline V load(const float* p) { V v; std::memcpy(&v, p, sizeof v); return v; }
inline void store(float* p, V v) { std::memcpy(p, &v, sizeof v); }

// ---- the physical target ---------------------------------------------------------------------------------------------------------
struct Target {
    double hz, B; double palm = 0; // palm: 0 open to 1 firm
    double f(double n) const { return hz * n * std::sqrt((1 + B * n * n) / (1 + B)); }
    // dB a second. Open: set by eye through the recorded low basses (measure_refs.py: 3, 10, 25, 50, 200 at 60, 350, 700, 1,400, 3,000 Hz).
    // Palm: TapparSAW's law, fitted there to 400 muted notes; its pitch factor is an extrapolation under E2.
    double fade(double n) const { const double k = f(n) / 1000, x = 20 * std::pow(hz / 140, 1.7) * n * n; return 3 + 22 * k + 10 * k * k + palm * x / std::sqrt(1 + x * x * 1e-6); }
    int count(double top) const { int n = 1; while (f(n + 1) < top) ++n; return n; }
};

// ---- (a) the bank: one complex number per partial, turned and shrunk every sample --------------------------------------------------
struct Bank {
    static constexpr int kMax = 256, kBlock = 128;
    alignas(64) float re[kMax], im[kMax], c[kMax], s[kMax]; int n = 0, live = 0;
    void setup(int partials) { n = partials; live = (n + W - 1) / W * W; for (float* a : {re, im, c, s}) std::fill(a, a + kMax, 0.f); }
    void tune(const Target& t, double sr, double bend = 1) { // in double: at 192 kHz a float sine is too coarse for a 3 dB/s fade
        for (int i = 0; i < n; ++i) { const double w = 2 * M_PI * t.f(i + 1) * bend / sr, r = std::exp(-t.fade(i + 1) / 8.685889638 / sr); c[i] = float(r * std::cos(w)); s[i] = float(r * std::sin(w)); }
    }
    // The same for a string that moves (bend, vibrato, palm): sine and cosine as short series, good to 1e-7 while w stays under 1 (7.6 kHz at 48).
    alignas(64) float w0[kMax], r0[kMax], r1[kMax]; // radians a sample at rest, and what is left of a partial after a sample, open and under a firm palm
    void ready(Target t, double sr) { std::fill(w0, w0 + kMax, 0.f); std::fill(r0, r0 + kMax, 0.f); std::fill(r1, r1 + kMax, 0.f); for (int i = 0; i < n; ++i) { w0[i] = float(2 * M_PI * t.f(i + 1) / sr); t.palm = 0; r0[i] = float(-t.fade(i + 1) / 8.685889638 / sr); t.palm = 1; r1[i] = float(-t.fade(i + 1) / 8.685889638 / sr) - r0[i]; } }
    void move(float bend, float palm) {
        for (int k = 0; k < live; k += W) { const V w = load(w0 + k) * bend, q = w * w, e = load(r0 + k) + load(r1 + k) * palm, r = 1.f + e * (1.f + .5f * e);
            store(s + k, r * w * (1.f + q * (-1.f / 6 + q * (1.f / 120 + q * (-1.f / 5040 + q * (1.f / 362880)))))); store(c + k, r * (1.f + q * (-.5f + q * (1.f / 24 + q * (-1.f / 720 + q * (1.f / 40320 + q * (-1.f / 3628800))))))); }
    }
    void run(float* out, int len) { // up to kBlock samples, added to out
        V acc[kBlock]; std::memset(acc, 0, sizeof(V) * len);
        int k = 0;
        for (; k + 4 * W <= live; k += 4 * W) { // four vectors at a time keep the multipliers busy while each waits for its last sample
            V a[4], b[4], C[4], S[4]; for (int j = 0; j < 4; ++j) { a[j] = load(re + k + j * W); b[j] = load(im + k + j * W); C[j] = load(c + k + j * W); S[j] = load(s + k + j * W); }
            for (int i = 0; i < len; ++i) { for (int j = 0; j < 4; ++j) { const V t = a[j] * C[j] - b[j] * S[j]; b[j] = a[j] * S[j] + b[j] * C[j]; a[j] = t; } acc[i] += (b[0] + b[1]) + (b[2] + b[3]); }
            for (int j = 0; j < 4; ++j) { store(re + k + j * W, a[j]); store(im + k + j * W, b[j]); }
        }
        for (; k < live; k += W) { V a = load(re + k), b = load(im + k); const V C = load(c + k), S = load(s + k); for (int i = 0; i < len; ++i) { const V t = a * C - b * S; b = a * S + b * C; a = t; acc[i] += b; } store(re + k, a); store(im + k, b); }
        for (int i = 0; i < len; ++i) { float t = 0; for (int j = 0; j < W; ++j) t += acc[i][j]; out[i] += t; }
        while (live > 0) { float e = 0; for (int j = live - W; j < live; ++j) e = std::max(e, re[j] * re[j] + im[j] * im[j]); if (e > 1e-12f) break; live -= W; } // 120 dB down: gone
    }
    void wake() { live = (n + W - 1) / W * W; }
};

// ---- (b) the waveguide: a delay line, M equal first-order allpasses that make the highs run faster, a one-pole loss ---------------
struct Guide {
    std::vector<float> line; int mask = 0, pos = 0, M = 0, G = 0; float a = 0, g = 1, p = 0, lp = 0, last = 0; double N = 0;
    V x1[64], y1[64];
    // The allpasses run side by side, each a sample behind the one before it; the delay line is M samples shorter for it.
    double lag(double w) const { return M * (w - 2 * std::atan2(a * std::sin(w), 1 + a * std::cos(w))); }
    double lossLag(double w) const { return std::atan2(p * std::sin(w), 1 - p * std::cos(w)); }
    double lossDb(double w) const { return -20 * std::log10(g * (1 - p) / std::sqrt(1 - 2 * p * std::cos(w) + p * p)); }
    double solve(int k, double w) const { for (int i = 0; i < 60; ++i) { const double h = 1e-6, y = w * N + lag(w) + lossLag(w) - 2 * M_PI * k, d = N + (lag(w + h) - lag(w - h) + lossLag(w + h) - lossLag(w - h)) / (2 * h); w = std::clamp(w - y / d, 1e-5, 3.1); } return w; } // where partial k lands
    double loop(double w) const { const double h = 1e-5; return N + (lag(w + h) - lag(w - h) + lossLag(w + h) - lossLag(w - h)) / (2 * h); } // one trip at w, in samples
    void fitLoss(const Target& t, double sr, int parts) { // the one-pole whose fades lie nearest the target's, partial 1 exact
        double best = 1e30; float bg = 1, bp = 0;
        for (double q = 0; q < .98; q += .004) { p = (float)q; g = 1; double e = 0; const double w1 = 2 * M_PI * t.f(1) / sr; const double need = t.fade(1) * loop(w1) / sr; g = (float)std::pow(10., -(need - lossDb(w1)) / 20); if (g > 1) g = 1;
            for (int k = 1; k <= parts; ++k) { const double w = 2 * M_PI * t.f(k) / sr, d = lossDb(w) * sr / loop(w), u = std::log2(std::max(d, 1e-3) / t.fade(k)); e += u * u; }
            if (e < best) { best = e; bg = g; bp = p; } }
        g = bg; p = bp;
    }
    bool design(const Target& t, double sr, int stages, int parts) { // the coefficient that brings the partials nearest the target, partial 1 exact
        M = stages; G = M / W; double best = 1e30; float ba = 0; double bN = 0; g = .999f; p = .3f; const double w1 = 2 * M_PI * t.f(1) / sr;
        for (double q = -.995; q <= 0; q += .0025) { a = (float)q; N = 0; N = (2 * M_PI - lag(w1) - lossLag(w1)) / w1; if (N < M + 8) continue; double e = 0, w = w1; for (int k = 1; k <= parts; k += 1 + parts / 40) { w = solve(k, 2 * M_PI * t.f(k) / sr); const double c = 1200 * std::log2(w * sr / (2 * M_PI) / t.f(k)); e += c * c; } if (e < best) { best = e; ba = a; bN = N; } }
        if (best > 1e29) return false;
        a = ba; N = bN; fitLoss(t, sr, parts); length(t.f(1), sr);
        int size = 64; while (size < N + 64) size *= 2; line.assign(size, 0.f); mask = size - 1; pos = 0; lp = 0; std::memset(x1, 0, sizeof x1); std::memset(y1, 0, sizeof y1); return true;
    }
    void length(double hz, double sr) { const double w = 2 * M_PI * hz / sr; N = (2 * M_PI - lag(w) - lossLag(w)) / w; }
    // `in`: what goes into the string, or null. The read point moves in a straight line to `N` over the block.
    double Nnow = -1;
    void run(float* out, int len, const float* in) {
        if (Nnow < 0) Nnow = N;
        const double step = (N - Nnow) / len; const V A = V{} + a;
        VI sh; for (int j = 0; j < W; ++j) sh[j] = j ? j - 1 : W; // in = {the last lane of the vector before, this one's own lanes moved up by one}
        for (int i = 0; i < len; ++i) {
            Nnow += step; const double d = Nnow - M - 1; const int di = (int)d; const float u = float(d - di); // cubic (Lagrange) read; the newest sample in the line is already one old
            auto at = [&](int k) { return line[(pos - k) & mask]; }; const float c0 = at(di - 1), c1 = at(di), c2 = at(di + 1), c3 = at(di + 2);
            float x = c0 * (-u * (u - 1) * (u - 2) / 6) + c1 * ((u + 1) * (u - 1) * (u - 2) / 2) + c2 * (-(u + 1) * u * (u - 2) / 2) + c3 * ((u + 1) * u * (u - 1) / 6);
            lp += (x - lp) * (1 - p); x = g * lp;
            for (int v = 0; v < G; ++v) { V feed = V{} + x; const float carry = y1[v][W - 1]; const V z = __builtin_shuffle(y1[v], feed, sh); const V y = A * (z - y1[v]) + x1[v]; x1[v] = z; y1[v] = y; x = carry; }
            if (in) x += in[i];
            pos = (pos + 1) & mask; line[pos] = x; out[i] += x;
        }
        Nnow = N;
    }
};
