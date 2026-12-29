// Measures three string engines on the notes Takatalvi needs. Read with docs/TAPPARSAW-STUDY.md. Run it with tools/bench/run.sh.
//   strings accuracy | cpu | events | rates | render <dir>
#include <cstdio>
#include <ctime>
#include <memory>
#include <string>
#include "strings.h"
using std::vector;

// The nine strings and the bass as in the study: open pitch, inharmonicity B (physics.py).
struct Str { const char* name; double hz, B; };
static const Str kGuitar[9] = {{"C#1", 34.648, 27e-5}, {"F#1", 46.249, 16e-5}, {"B1", 61.735, 10.5e-5}, {"E2", 82.407, 7.5e-5}, {"A2", 110.0, 5e-5}, {"D3", 146.832, 3.4e-5}, {"G3", 195.998, 6.6e-5}, {"B3", 246.942, 2.4e-5}, {"E4", 329.628, .7e-5}};
static const Str kFs0 = {"F#0", 23.125, 25e-5};
static double now() { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec + 1e-9 * t.tv_nsec; }
static double median(vector<double> v) { std::sort(v.begin(), v.end()); return v[v.size() / 2]; }

// Hybrid: `low` exact partials, and a waveguide that is struck only above them.
struct Hybrid {
    Bank bank; Guide guide; int low = 32;
    bool design(const Target& t, double sr, int lowParts, int stages, int parts) { low = lowParts; bank.setup(low); bank.tune(t, sr); return guide.design(t, sr, stages, parts); }
};
static vector<float> above(double hz, double sr, int len) { // an impulse without what lies under hz: eighth-order Butterworth high-pass
    vector<float> x(len, 0.f); x[0] = 1; for (double q : {.5098, .6013, .9, 2.5629}) { const double w = 2 * M_PI * hz / sr, c = std::cos(w), al = std::sin(w) / (2 * q), a0 = 1 + al, b0 = (1 + c) / 2 / a0, b1 = -(1 + c) / a0, a1 = -2 * c / a0, a2 = (1 - al) / a0; double z1 = 0, z2 = 0; for (float& v : x) { const double y = b0 * v + z1; z1 = b1 * v - a1 * y + z2; z2 = b0 * v - a2 * y; v = (float)y; } } return x;
}
static void strike(Bank& b) { b.wake(); for (int i = 0; i < b.n; ++i) b.re[i] += 1; } // all partials alike, each from the zero of its swing

enum Kind { kBank, kGuide, kHybrid };
static vector<float> play(Kind kind, const Target& t, double sr, int parts, int stages, int low, double secs) {
    vector<float> x((size_t)(secs * sr) / 128 * 128, 0.f); auto b = std::make_unique<Bank>(); auto g = std::make_unique<Guide>(); vector<float> hit(x.size(), 0.f);
    if (kind != kGuide) { b->setup(kind == kBank ? parts : low); b->tune(t, sr); strike(*b); }
    if (kind != kBank) { if (!g->design(t, sr, stages, parts)) return {}; if (kind == kGuide) hit[0] = 1; else hit = above(t.f(low + .5), sr, (int)x.size()); }
    for (size_t i = 0; i < x.size(); i += 128) { if (kind != kGuide) b->run(&x[i], 128); if (kind != kBank) g->run(&x[i], 128, &hit[i]); }
    return x;
}
// A partial near `f`: its frequency and fade, from two looks `hop` seconds apart through a window that keeps the neighbours 90 dB down.
struct Look { double f, fade, level; };
static Look look(const vector<float>& x, double sr, double f, double at, double win, double hop) {
    const int n = (int)(win * sr), h = (int)(hop * sr), a = (int)(at * sr); std::complex<double> z[2];
    for (int pass = 0; pass < 3; ++pass) { for (int j = 0; j < 2; ++j) { z[j] = 0; for (int i = 0; i < n; ++i) { const double u = 2 * M_PI * i / n, w = .35875 - .48829 * std::cos(u) + .14128 * std::cos(2 * u) - .01168 * std::cos(3 * u); const int q = a + j * h + i; z[j] += (double)x[q] * w * std::polar(1., -2 * M_PI * f * q / sr); } } f += std::arg(z[1] / z[0]) / (2 * M_PI * hop); }
    return {f, -20 * std::log10(std::abs(z[1]) / std::abs(z[0])) / hop, 20 * std::log10(std::abs(z[0]) / n * 2)};
}
struct Fit { double c500, c2k, c5k, worst, d500, d2k, d5k; }; // rms cents under 500 Hz, 500 to 2k, 2k to 5k; the worst; median |fade error| in % the same way
static Fit judge(Kind kind, const Target& t, double sr, int parts, int stages, int low) {
    const double win = 4.2 / t.hz, hop = .2 / t.hz; const vector<float> x = play(kind, t, sr, parts, stages, low, win + hop + .2); if (x.empty()) return {NAN, NAN, NAN, NAN, NAN, NAN, NAN};
    Guide g; if (kind != kBank) g.design(t, sr, stages, parts); double c[3] = {}, worst = 0; int m[3] = {}; vector<double> d[3];
    for (int k = 1; k <= parts; ++k) { const double f = t.f(k); double start = f; if (kind == kGuide || (kind == kHybrid && k > low)) start = g.solve(k, 2 * M_PI * f / sr) * sr / (2 * M_PI); // where the loop puts it on paper; the render says where it is
        const Look l = look(x, sr, start, .03, win, hop); const int z = f < 500 ? 0 : f < 2000 ? 1 : 2; const double e = 1200 * std::log2(l.f / f); c[z] += e * e; ++m[z]; worst = std::max(worst, std::fabs(e)); d[z].push_back(std::fabs(l.fade / t.fade(k) - 1) * 100); }
    auto r = [&](int z) { return m[z] ? std::sqrt(c[z] / m[z]) : NAN; }; auto q = [&](int z) { return d[z].empty() ? NAN : median(d[z]); }; return {r(0), r(1), r(2), worst, q(0), q(1), q(2)};
}
static void row(const char* name, const Fit& f) { std::printf("%-34s %8.2f %8.2f %8.2f %8.1f | %6.1f %6.1f %6.1f\n", name, f.c500, f.c2k, f.c5k, f.worst, f.d500, f.d2k, f.d5k); }
static void accuracy() {
    std::printf("Partial by partial against the target, measured from the sound. cents rms: <500 Hz, 0.5-2k, 2-5k, worst | fade error %%, median: the same bands\n");
    for (double palm : {0., .6}) for (const Str& s : {kGuitar[0], kFs0}) {
        const Target t{s.hz, s.B, palm}; const int n = t.count(5000); std::printf("-- %s %.2f Hz, B %.1fe-5, %d partials to 5 kHz (%d without stiffness), %s, 48 kHz\n", s.name, s.hz, s.B * 1e5, n, (int)(5000 / s.hz), palm > 0 ? "palm .6" : "open");
        row("(a) bank", judge(kBank, t, 48000, n, 0, 0));
        for (int M : {0, 16, 32, 64, 96, 128, 192}) { Guide g; const bool ok = g.design(t, 48000, M, n); char b[80]; std::snprintf(b, 80, "(b) waveguide, %d allpasses", M); if (ok) row(b, judge(kGuide, t, 48000, n, M, 0)); else std::printf("%s: does not fit\n", b); }
        for (int low : {24, 40}) for (int M : {32, 64}) { char b[80]; std::snprintf(b, 80, "(c) %d partials + %d allpasses", low, M); row(b, judge(kHybrid, t, 48000, n, M, low)); }
    }
}

// ---- cost --------------------------------------------------------------------------------------------------------------------------
template <class F> static double percent(double sr, F block) { // of one core, blocks of 128, median of nine runs of 4 s of sound
    vector<double> r; for (int k = 0; k < 9; ++k) { const int n = (int)(4 * sr / 128); const double a = now(); for (int i = 0; i < n; ++i) block(i); r.push_back(100 * (now() - a) / (n * 128 / sr)); } return median(r);
}
static float gSink = 0;
static double cpuBank(const vector<Target>& t, int copies, double sr, double top, int force = 0, int move = 0) { // move: retune every so many samples
    vector<std::unique_ptr<Bank>> b; vector<Target> T; for (int c = 0; c < copies; ++c) for (auto& s : t) { b.push_back(std::make_unique<Bank>()); T.push_back(s); b.back()->setup(force ? force : s.count(std::min(top, .45 * sr))); b.back()->tune(s, sr); for (int i = 0; i < b.back()->n; ++i) { const float r = std::hypot(b.back()->c[i], b.back()->s[i]); b.back()->c[i] /= r; b.back()->s[i] /= r; } if (move) { b.back()->ready(s, sr); std::fill(b.back()->r0, b.back()->r0 + Bank::kMax, 0.f); } strike(*b.back()); } // no fading, so that nothing drops out while the clock runs
    float x[128]; return percent(sr, [&](int k) { std::fill(x, x + 128, 0.f); for (size_t j = 0; j < b.size(); ++j) { if (!move) b[j]->run(x, 128); else for (int i = 0; i < 128; i += move) { b[j]->move(1 + .0001f * ((k + i) & 7), 0); b[j]->run(x + i, move); } } gSink += x[5]; });
}
static double cpuGuide(const vector<Target>& t, int copies, double sr, int M, int low) {
    struct G { Guide g; Bank b; }; vector<std::unique_ptr<G>> v; float hit[128] = {1};
    for (int c = 0; c < copies; ++c) for (auto& s : t) { v.push_back(std::make_unique<G>()); auto& q = *v.back(); int m = M; while (m >= W && !q.g.design(s, sr, m, s.count(5000))) m -= W; q.g.g = 1; q.g.p = .05f; if (low) { q.b.setup(std::min(low, s.count(5000))); q.b.tune(s, sr); for (int i = 0; i < q.b.n; ++i) { const float r = std::hypot(q.b.c[i], q.b.s[i]); q.b.c[i] /= r; q.b.s[i] /= r; } strike(q.b); } float x[128] = {}; q.g.run(x, 128, hit); }
    float x[128]; return percent(sr, [&](int) { std::fill(x, x + 128, 0.f); for (auto& q : v) { q->g.run(x, 128, nullptr); if (low) q->b.run(x, 128); } gSink += x[5]; });
}
static void cpu() {
    vector<Target> one{{kGuitar[0].hz, kGuitar[0].B}}, nine; int parts = 0; for (auto& s : kGuitar) { nine.push_back({s.hz, s.B}); parts += nine.back().count(5000); }
    std::printf("%% of one core, 48 kHz, blocks of 128, vectors of %d; median of 9 runs. Nine strings hold %d partials to 5 kHz.\n%-34s %8s %12s\n", W, parts, "", "one C#1", "9 x 2 takes");
    auto r = [](const char* n, double a, double b) { std::printf("%-34s %8.3f %12.2f\n", n, a, b); };
    r("(a) bank to 5 kHz", cpuBank(one, 1, 48000, 5000), cpuBank(nine, 2, 48000, 5000)); r("(a) bank to 8 kHz", cpuBank(one, 1, 48000, 8000), cpuBank(nine, 2, 48000, 8000));
    r("(a) bank, 144 partials each", cpuBank(one, 1, 48000, 5000, 144), cpuBank(nine, 2, 48000, 5000, 144)); r("(a) bank to 5 kHz, retuned every 32", cpuBank(one, 1, 48000, 5000, 0, 32), cpuBank(nine, 2, 48000, 5000, 0, 32));
    for (int M : {32, 64, 128}) { char b[80]; std::snprintf(b, 80, "(b) waveguide, %d allpasses", M); r(b, cpuGuide(one, 1, 48000, M, 0), cpuGuide(nine, 2, 48000, M, 0)); }
    for (int low : {24, 40}) { char b[80]; std::snprintf(b, 80, "(c) %d partials + 32 allpasses", low); r(b, cpuGuide(one, 1, 48000, 32, low), cpuGuide(nine, 2, 48000, 32, low)); }
    { Bank b; b.setup(one[0].count(5000)); vector<double> v; for (int k = 0; k < 501; ++k) { const double a = now(); b.tune(one[0], 48000, 1 + k * 1e-6); strike(b); v.push_back(1e6 * (now() - a)); } std::printf("a stroke (coefficients and levels, plain libm, in double): %.1f us; a block of 128 lasts 2,667 us\n", median(v)); }
}
static void rates() {
    std::printf("Bank against target at each sample rate, and its cost (%% of a core, bank to 5 kHz at the full rate)\n%-10s %6s %10s %10s %10s %10s | %9s %12s\n", "", "rate", "rms cents", "worst", "fade err %", "worst %", "one", "9 x 2 takes");
    vector<Target> nine; for (auto& s : kGuitar) nine.push_back({s.hz, s.B});
    for (const Str& s : {kGuitar[0], kFs0}) for (double sr : {44100., 48000., 96000., 192000.}) {
        const Target t{s.hz, s.B}; const int n = t.count(5000); const double win = 4.2 / s.hz, hop = 1 / s.hz; const auto x = play(kBank, t, sr, n, 0, 0, win + hop + .2); double c = 0, w = 0, dw = 0; vector<double> d;
        for (int k = 1; k <= n; ++k) { const Look l = look(x, sr, t.f(k), .01, win, hop); const double e = 1200 * std::log2(l.f / t.f(k)), q = std::fabs(l.fade / t.fade(k) - 1) * 100; c += e * e; w = std::max(w, std::fabs(e)); d.push_back(q); dw = std::max(dw, q); }
        std::printf("%-10s %6.0f %10.4f %10.4f %10.3f %10.3f | %9.3f %12.2f\n", s.name, sr, std::sqrt(c / n), w, median(d), dw, cpuBank({t}, 1, sr, 5000), cpuBank(nine, 2, sr, 5000));
    }
}

// ---- what happens in the middle of a note --------------------------------------------------------------------------------------------
// A click is sound where the string has none: over 9 kHz (the string is written up to 5). Its loudest sample there, against the note's own peak, in the
// 30 ms around the event, and the same in the quiet stretch before it.
static vector<double> over(const vector<float>& x, double hz, double sr) { vector<double> y(x.begin(), x.end()); for (double q : {.5098, .6013, .9, 2.5629}) { const double w = 2 * M_PI * hz / sr, c = std::cos(w), al = std::sin(w) / (2 * q), a0 = 1 + al, b0 = (1 + c) / 2 / a0, b1 = -(1 + c) / a0, a1 = -2 * c / a0, a2 = (1 - al) / a0; double z1 = 0, z2 = 0; for (double& v : y) { const double o = b0 * v + z1; z1 = b1 * v - a1 * o + z2; z2 = b0 * v - a2 * o; v = o; } } return y; }
enum What { kMute, kPick, kBend, kFirst };
static void event(const char* name, Kind kind, What what, bool careful) {
    const double sr = 48000; Target t{kGuitar[0].hz, kGuitar[0].B}; const Target muted{t.hz, t.B, .8}; const int n = t.count(5000), at = 24064, len = 72064; vector<float> x(len, 0.f); auto b = std::make_unique<Bank>(); auto g = std::make_unique<Guide>(); vector<float> hit(len, 0.f);
    vector<double> amp(n); { double s = 0; for (int i = 0; i < n; ++i) { const double f = t.f(i + 1); amp[i] = std::sin((i + 1) * M_PI * .06) / (i + 1) * std::sin((i + 1) * M_PI * .07) * (i + 1) / std::pow(1 + f * f / 2.5e6, .8); s += std::fabs(amp[i]); } for (double& v : amp) v *= .5 / s * 4; }
    auto pick = [&](int from) { if (kind == kBank) { for (int i = 0; i < n; ++i) b->re[i] += (float)amp[i]; b->wake(); } else { for (int i = 0; i < 48; ++i) hit[from + i] += float(.25 * (1 - std::cos(2 * M_PI * (i + 1) / 49)) / 24); } }; // the waveguide gets a rounded push of 1 ms: a bare impulse would be all click
    if (kind == kBank) { b->setup(n); b->tune(t, sr); } else { g->design(t, sr, 32, n); }
    pick(0); Guide open; Guide firm; if (kind == kGuide) { open = *g; firm = *g; firm.fitLoss(muted, sr, n); }
    const int step = careful ? 32 : 128;
    for (int i = 0; i < len; i += step) {
        if (i >= at) { const double s = (i - at) / sr;
            if (what == kMute) { const double u = careful ? std::min(1., (s + step / sr) / .005) : 1; Target m{t.hz, t.B, .8 * u}; if (kind == kBank) b->tune(m, sr); else { g->g = float(open.g + (firm.g - open.g) * u); g->p = float(open.p + (firm.p - open.p) * u); } }
            if (what == kBend) { const double u = std::min(1., s / .15), up = std::exp2(2 * (careful ? u * u * (3 - 2 * u) : (i % 128 ? -1 : u)) / 12); if (kind == kBank) b->tune(t, sr, up); else g->length(t.f(1) * up, sr); }
            if (what == kPick && i == at) { if (careful && kind == kBank) { /* the pick rests on the string first: see below */ } else pick(at); }
        }
        if (what == kPick && careful && kind == kBank) { const int rest = at - 96; if (i >= rest && i < at) { Target m{t.hz, t.B}; b->tune(m, sr); const double r = std::exp(-(26 / 8.69) / 96.); for (int k = 0; k < n; ++k) { b->c[k] *= float(r); b->s[k] *= float(r); } } if (i == at) { b->tune(t, sr); pick(at); } } // 2 ms under the pick takes 26 dB off what rang, then the new stroke
        if (kind == kBank) b->run(&x[i], step); else g->run(&x[i], step, &hit[i]);
    }
    const auto y = over(x, 9000, sr); double top = 0, quiet = 0, loud = 0; for (int i = 0; i < len; ++i) top = std::max(top, (double)std::fabs(x[i])); for (int i = at - 4000; i < at - 200; ++i) quiet = std::max(quiet, std::fabs(y[i])); for (int i = what == kFirst ? 0 : at - 100; i < (what == kFirst ? 1440 : at + (what == kBend ? 9000 : 1440)); ++i) loud = std::max(loud, std::fabs(y[i]));
    std::printf("%-52s %8.1f %8.1f\n", name, 20 * std::log10(quiet / top + 1e-12), 20 * std::log10(loud / top + 1e-12));
}
static void events() {
    std::printf("Loudest sample over 9 kHz, dB under the note's peak:%16s %8s\n", "before", "event");
    event("(a) palm lands at once", kBank, kMute, false); event("(a) palm lands over 5 ms, steps of 32", kBank, kMute, true); event("(b) palm lands at once", kGuide, kMute, false); event("(b) palm lands over 5 ms", kGuide, kMute, true);
    event("(a) the first stroke, out of silence, to compare", kBank, kFirst, true); event("(b) the first stroke, to compare", kGuide, kFirst, true);
    event("(a) picked again, added to what rings", kBank, kPick, false); event("(a) picked again after 2 ms under the pick", kBank, kPick, true); event("(b) picked again, a 1 ms push", kGuide, kPick, true);
    event("(a) bend of 2 semitones, steps of 128", kBank, kBend, false); event("(a) bend, steps of 32", kBank, kBend, true); event("(b) bend, delay slides, steps of 32", kGuide, kBend, true);
}

// ---- notes to hold against the recordings -----------------------------------------------------------------------------------------
static void wav(const std::string& p, const vector<float>& x, int sr) { FILE* f = std::fopen(p.c_str(), "wb"); if (!f) return; const uint32_t n = (uint32_t)x.size() * 4; auto u4 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); }; auto u2 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); }; std::fwrite("RIFF", 1, 4, f); u4(36 + n); std::fwrite("WAVEfmt ", 1, 8, f); u4(16); u2(3); u2(1); u4(sr); u4(sr * 4); u2(4); u2(32); std::fwrite("data", 1, 4, f); u4(n); std::fwrite(x.data(), 4, x.size(), f); std::fclose(f); }
static void render(const std::string& dir) {
    for (const Str& s : {kGuitar[0], kGuitar[1], kGuitar[2], kGuitar[3], kFs0}) for (double palm : {0., .3, .6, 1.}) {
        const double sr = 48000; Target t{s.hz, s.B, palm}; Bank b; const int n = t.count(5000); b.setup(n); b.tune(t, sr); vector<float> x(48000 * 3 / 128 * 128, 0.f);
        for (int i = 1; i <= n; ++i) { const double f = t.f(i); b.re[i - 1] = float(.3 * std::sin(i * M_PI * .06) * std::sin(i * M_PI * .07) / std::sqrt(1 + f * f / 9e6)); } // a bridge pickup hears speed: the pluck's 1/n is gone again
        b.wake(); for (size_t i = 0; i < x.size(); i += 128) b.run(&x[i], 128); std::string nm = s.name; if (nm[1] == '#') nm[1] = 's'; char q[8]; std::snprintf(q, 8, "%.1f", palm); wav(dir + "/" + nm + "_palm" + q + ".wav", x, 48000);
    }
}
int main(int argc, char** argv) {
    const std::string w = argc > 1 ? argv[1] : ""; if (w == "accuracy") accuracy(); else if (w == "cpu") cpu(); else if (w == "rates") rates(); else if (w == "events") events(); else if (w == "render" && argc > 2) render(argv[2]); else { std::puts("strings accuracy | cpu | events | rates | render <dir>"); return 1; }
    return gSink == 12345.f;
}
