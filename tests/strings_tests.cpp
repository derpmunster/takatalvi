#include "AllocationCounter.h"
#include "Test.h"
#include "measure/Fft.h"
#include "measure/Measure.h"
#include "../core/src/strings/StringSpec.h"
#include <tkt/DenormalGuard.h>
#include <tkt/Models.h>
#include <tkt/Rng.h>
#include <algorithm>
#include <cstring>
#include <numbers>

// What the string models must keep. The recordings behind the ranges: docs/TAPPARSAW-STUDY.md.

using namespace tkt;
using measure::Signal;
using std::numbers::pi;
using Samples = std::vector<float>;

namespace {
constexpr float kChug = 0.7f; // the palm of a normal chug

std::unique_ptr<StringInstrument> make (bool bass, int rate = 48000, std::uint64_t seed = 1)
{
    auto i = bass ? makeBass (BassHand::Pick) : makeGuitar (PickupKind::TightHumbucker);
    i->prepare (rate, 2048);
    i->setTuning (bass ? Tuning::bassStandard() : Tuning::guitarStandard());
    i->reset (seed);
    return i;
}

Stroke hit (int string, int fret = 0, float velocity = 1, float palm = 0, Articulation art = Articulation::Open)
{
    Stroke s;
    s.string = static_cast<std::uint8_t> (string);
    s.fret = static_cast<std::uint8_t> (fret);
    s.velocity = velocity;
    s.palm = palm;
    s.art = palm > 0 ? Articulation::PalmMute : art;
    return s;
}

void run (StringInstrument& i, Samples& out, double seconds, int rate = 48000)
{
    const auto from = out.size();
    out.resize (from + static_cast<std::size_t> (seconds * rate));
    for (auto at = from; at < out.size(); at += 512)
        i.process (out.data() + at, static_cast<int> (std::min<std::size_t> (512, out.size() - at)));
}

Samples note (bool bass, const Stroke& s, double seconds, std::uint64_t seed = 1, int rate = 48000)
{
    const auto i = make (bass, rate, seed);
    Samples x;
    i->stroke (s);
    run (*i, x, seconds, rate);
    return x;
}

double median (std::vector<double> v) { std::sort (v.begin(), v.end()); return v[v.size() / 2]; }

/** Share of the first 40 ms over 1 kHz, dB. Measured like tools/bench/measure_refs.py. */
double bright (const Samples& x)
{
    std::size_t start = 0;
    double most = 0;
    const auto power = [&] (std::size_t k) { double e = 0; for (std::size_t i = 0; i < 96; ++i) e += static_cast<double> (x[k * 96 + i] * x[k * 96 + i]); return e; };
    for (std::size_t k = 0; k < 250; ++k) most = std::max (most, power (k));
    while (power (start) <= 0.01 * most) ++start;
    std::vector<std::complex<double>> f (8192);
    for (std::size_t i = 0; i < 1920; ++i)
        f[i] = static_cast<double> (x[start * 96 + i]) * (0.5 - 0.5 * std::cos (2 * pi * static_cast<double> (i) / 1919));
    measure::fft (f);
    double high = 0, all = 0;
    for (std::size_t k = 4; k < 1024; ++k) { all += std::norm (f[k]); if (k > 170) high += std::norm (f[k]); }
    return measure::powerToDb (high / all);
}

/** Loudest sample over 9 kHz between two times, where a string has nothing: a click. */
double click (const Samples& x, double from, double to)
{
    double peak = 0;
    struct { double z1 = 0, z2 = 0; } state[4];
    const double qs[] = { 0.5098, 0.6013, 0.9, 2.5629 }, w = 2 * pi * 9000 / 48000, c = std::cos (w);
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        double v = static_cast<double> (x[i]);
        for (int k = 0; k < 4; ++k)
        {
            const double al = std::sin (w) / (2 * qs[k]), a0 = 1 + al, b0 = (1 + c) / 2 / a0;
            const double y = b0 * v + state[k].z1;
            state[k].z1 = -2 * b0 * v + 2 * c / a0 * y + state[k].z2;
            state[k].z2 = b0 * v - (1 - al) / a0 * y;
            v = y;
        }
        const double t = static_cast<double> (i) / 48000;
        if (t >= from && t < to) peak = std::max (peak, std::abs (v));
    }
    return measure::toDb (peak);
}

/** Frequency of what lies nearest `hz`, from the turn of its phase over `hop` seconds. */
double partialHz (const Samples& x, double hz, double at, double window, double hop)
{
    std::complex<double> z[2];
    const auto n = static_cast<std::size_t> (window * 48000), h = static_cast<std::size_t> (hop * 48000), a = static_cast<std::size_t> (at * 48000);
    for (std::size_t j = 0; j < 2; ++j)
        for (std::size_t i = 0; i < n; ++i)
        {
            const double u = 2 * pi * static_cast<double> (i) / static_cast<double> (n);
            const double w = 0.35875 - 0.48829 * std::cos (u) + 0.14128 * std::cos (2 * u) - 0.01168 * std::cos (3 * u);
            const auto k = a + j * h + i;
            z[j] += static_cast<double> (x[k]) * w * std::polar (1.0, -2 * pi * hz * static_cast<double> (k) / 48000);
        }
    return hz + std::arg (z[1] / z[0]) / (2 * pi * hop);
}
}

TEST ("strings", "a palm-muted chug falls like a drum: 7 dB at 0.1 s, 13 dB at 0.3 s")
{
    const auto fall = [] (int string, float palm, bool bass = false)
    {
        std::vector<double> a, b;
        for (std::uint64_t seed = 1; seed <= 9; ++seed)
        {
            const auto d = measure::decay (note (bass, hit (string, 0, 0.8f, palm), 0.6, seed), 48000, (bass ? Tuning::bassStandard() : Tuning::guitarStandard()).frequency (string, 0));
            a.push_back (d.at100ms.value_or (0));
            b.push_back (d.at300ms.value_or (0));
        }
        return std::pair { median (a), median (b) };
    };
    for (const int string : { 0, 1 })
    {
        const auto [a, b] = fall (string, kChug);
        CHECK_NEAR ("string " + std::to_string (9 - string) + ", dB at 0.1 s", a, -7, 1);
        CHECK_NEAR ("string " + std::to_string (9 - string) + ", dB at 0.3 s", b, -13, 1.5);
    }
    const auto [bassA, bassB] = fall (0, kChug, true);
    CHECK_NEAR ("bass B0, dB at 0.1 s", bassA, -7, 1);
    CHECK_NEAR ("bass B0, dB at 0.3 s", bassB, -13, 1.5);
    // The deeper the palm, the shorter the note.
    const double light = fall (0, 0.3f).second, tight = fall (0, 1.0f).second, open = fall (0, 0.0f).second;
    std::cout << "    at 0.3 s: open " << open << ", palm 0.3 " << light << ", palm 1 " << tight << "\n";
    CHECK (open > light + 2 && light > tight + 2);
}

TEST ("strings", "a stroke starts as dark as the recordings")
{
    // Over 1 kHz in the first 40 ms: palm-muted low strings -26 to -38 dB, picked basses -28 to -30.
    std::vector<double> chug, bass;
    for (std::uint64_t seed = 1; seed <= 9; ++seed)
    {
        chug.push_back (bright (note (false, hit (0, 0, 0.8f, kChug), 0.7, seed)));
        bass.push_back (bright (note (true, hit (0), 0.7, seed)));
    }
    CHECK_NEAR ("chug, dB", median (chug), -32, 6);
    CHECK_NEAR ("bass B0, dB", median (bass), -29, 3);
}

TEST ("strings", "full force peaks near -12 dBFS and the strings are even")
{
    for (const bool bass : { false, true })
    {
        std::vector<double> loud;
        for (int s = 0; s < (bass ? 5 : 9); ++s)
        {
            std::vector<double> l, p;
            for (std::uint64_t seed = 1; seed <= 9; ++seed)
            {
                const auto x = note (bass, hit (s), 0.45, seed);
                l.push_back (measure::rmsDb (x));
                p.push_back (measure::samplePeakDb (x));
            }
            loud.push_back (median (l));
            if (s == 0) CHECK_NEAR (bass ? "bass, peak dBFS" : "guitar, peak dBFS", median (p), -12, 1.5);
        }
        CHECK_NEAR (bass ? "bass, loudest to softest string, dB" : "guitar, loudest to softest string, dB",
                    *std::max_element (loud.begin(), loud.end()) - *std::min_element (loud.begin(), loud.end()), 0, 2);
    }
}

TEST ("strings", "partials lie within 1 cent of the stiff string's")
{
    for (const auto* spec : { &kTightHumbucker, &kPickBass })
    {
        const bool bass = spec == &kPickBass;
        const double hz = spec->tuning.frequency (0, 0), B = spec->strings[0].stiffness;
        const auto x = note (bass, hit (0, 0, 0.3f), 1.5);
        double worst = 0;
        for (int k = 1; k <= 24; ++k)
        {
            const double want = hz * k * std::sqrt ((1 + B * k * k) / (1 + B * spec->tunedOn * spec->tunedOn));
            worst = std::max (worst, std::abs (measure::cents (partialHz (x, want, 0.5, 4.2 / hz, 0.2 / hz), want)));
        }
        CHECK_NEAR (bass ? "bass, worst of 24, cents" : "guitar, worst of 24, cents", worst, 0, 1);
        const auto heard = measure::pitch (Signal (note (bass, hit (0), 1)).subspan (2400), 48000);
        CHECK_NEAR ("pitch as a tuner hears it, cents", measure::cents (heard.value_or (1), hz), 0, 2);
    }
}

TEST ("strings", "a hard stop is a stop: 60 dB down within 50 ms")
{
    for (const bool bass : { false, true })
        for (int s = 0; s < (bass ? 5 : 9); s += 2)
        {
            const auto i = make (bass);
            Samples x;
            i->stroke (hit (s));
            run (*i, x, 0.4);
            i->release ({ 0, static_cast<std::uint8_t> (s) });
            run (*i, x, 0.4);
            const Signal y (x);
            const double left = measure::rmsDb (y.subspan (21600, 2400)) - measure::rmsDb (y.first (19200)); // as the renderer measures gaps
            std::cout << "    string " << s << (bass ? " (bass): " : ": ") << left << " dB\n";
            CHECK (left < -60);
        }
    // Let go while the pick is still on the string: it must not ring on.
    const auto i = make (false);
    Samples x;
    i->stroke (hit (0));
    run (*i, x, 0.0005);
    i->release ({ 0, 0 });
    run (*i, x, 1);
    CHECK (measure::rmsDb (Signal (x).last (4800)) < -120);
}

TEST ("strings", "no two strokes are alike, and none stands out")
{
    const auto i = make (false);
    std::vector<Samples> strokes (24);
    for (auto& x : strokes) { i->stroke (hit (0, 0, 0.8f, kChug)); run (*i, x, 0.2); }
    std::vector<double> apart, steps;
    for (std::size_t k = 1; k < strokes.size(); ++k)
    {
        Samples d (strokes[k].size());
        for (std::size_t n = 0; n < d.size(); ++n) d[n] = strokes[k][n] - strokes[k - 1][n];
        apart.push_back (measure::rmsDb (d) - measure::rmsDb (strokes[k]));
        steps.push_back (std::abs (measure::rmsDb (strokes[k]) - measure::rmsDb (strokes[k - 1])));
    }
    std::cout << "    what differs from the stroke before: " << median (apart) << " dB, least " << *std::min_element (apart.begin(), apart.end())
              << "; level steps: " << median (steps) << " dB, most " << *std::max_element (steps.begin(), steps.end()) << "\n";
    CHECK (*std::min_element (apart.begin(), apart.end()) > -25);
    CHECK (median (steps) > 0.3 && median (steps) < 2.3);
    CHECK (*std::max_element (steps.begin(), steps.end()) < 5);
    // Two takes with the same strokes are two performances.
    CHECK (note (false, hit (0), 0.1, 1) != note (false, hit (0), 0.1, 2));
}

TEST ("strings", "nothing clicks beyond the pick itself")
{
    const double first = click (note (false, hit (0), 0.4), 0, 0.03);
    const auto then = [] (const char* what, const Stroke* s, bool pick, double limit, double tail = 0.05)
    {
        const auto i = make (false);
        Samples x;
        i->stroke (hit (0));
        run (*i, x, 0.4);
        if (s != nullptr) i->stroke (*s); else i->release ({ 0, 0 });
        run (*i, x, 0.4);
        const double c = click (x, 0.399, 0.4 + tail);
        std::cout << "    " << what << ": " << c << " dBFS" << (pick ? " (picked)\n" : "\n");
        CHECK (c < limit);
    };
    std::cout << "    first stroke: " << first << " dBFS over 9 kHz\n";
    CHECK (first < -55);
    const auto again = hit (0), palm = hit (0, 0, 1, 1), dead = hit (0, 0, 0.6f, 0, Articulation::Dead), far = hit (0, 12);
    then ("picked again", &again, true, first + 6);
    then ("palm lands on it", &palm, true, first + 6);
    then ("choked by a dead note", &dead, true, first + 6);
    then ("picked again an octave up", &far, true, first + 6);
    const auto hammer = hit (0, 3, 0.8f, 0, Articulation::HammerOn), slide = hit (0, 7, 0.8f, 0, Articulation::Slide);
    then ("hammer-on", &hammer, false, first);
    then ("slide", &slide, false, first, 0.3);
    then ("let go", nullptr, false, -90);
}

TEST ("strings", "hammer-on, pull-off and slide arrive at their fret")
{
    for (const auto art : { Articulation::HammerOn, Articulation::PullOff, Articulation::Slide })
    {
        const auto i = make (false);
        const int from = art == Articulation::PullOff ? 5 : 2, to = art == Articulation::PullOff ? 2 : 5;
        Samples x;
        i->stroke (hit (0, from));
        run (*i, x, 0.5);
        i->stroke (hit (0, to, 0.8f, 0, art));
        run (*i, x, 1);
        const auto heard = measure::pitch (Signal (x).subspan (33600), 48000);
        CHECK_NEAR ("cents", measure::cents (heard.value_or (1), Tuning::guitarStandard().frequency (0, to)), 0, 5);
    }
}

TEST ("strings", "a ringing string slides to any pitch without a click, and starts where it is told")
{
    const double open = Tuning::guitarStandard().frequency (0, 0);
    const auto heard = [&] (const Samples& x, double from, double hz) // the string's own pitch wanders by a cent or two as it settles
    {
        return measure::cents (measure::pitch (Signal (x).subspan (static_cast<std::size_t> (from * 48000)), 48000).value_or (1), hz);
    };
    // What a stiff string is heard at lies a little under its fret, so it is compared with itself, held still.
    const double still = heard (note (false, hit (0, 7), 1.55), 0.7, open);
    for (const double cents : { 100.0, 700.0, 1200.0, -500.0 })
    {
        // As a host does it: a small step every 5 ms for a quarter of a second.
        const auto i = make (false);
        Samples x;
        i->stroke (hit (0, 7));
        run (*i, x, 0.3);
        for (int k = 1; k <= 50; ++k)
        {
            i->bend (0, static_cast<float> (cents * k / 50));
            run (*i, x, 0.005);
        }
        run (*i, x, 1);
        CHECK_NEAR ("cents off after sliding " + std::to_string (static_cast<int> (cents)), heard (x, 0.7, open) - still - cents, 0, 3);
        const double c = click (x, 0.299, 0.9);
        std::cout << "    " << c << " dBFS over 9 kHz\n";
        CHECK (c < -90);
    }
    {
        // One jump, the worst a host can do.
        const auto i = make (false);
        Samples x;
        i->stroke (hit (0, 7));
        run (*i, x, 0.3);
        i->bend (0, 1200);
        run (*i, x, 0.7);
        const double c = click (x, 0.299, 0.6);
        std::cout << "    an octave in one step: " << c << " dBFS over 9 kHz\n";
        CHECK (c < -70);
    }
    {
        // Told before the pick lets go, the note never sounds at its fret's own pitch.
        const auto bent = make (false), plain = make (false);
        Samples a, b;
        bent->stroke (hit (0, 5));
        bent->bend (0, 200);
        run (*bent, a, 0.6);
        plain->stroke (hit (0, 7));
        run (*plain, b, 0.6);
        CHECK_NEAR ("cents between a note started 200 up and one two frets up", heard (a, 0.02, open) - heard (b, 0.02, open), 0, 6);
    }
    {
        const auto i = make (false);
        Samples silent, x;
        i->bend (3, 500); // nothing rings there
        run (*i, silent, 0.1);
        CHECK (std::all_of (silent.begin(), silent.end(), [] (float v) { return v == 0; }));
    }
}

namespace {
/** The same random playing, heard in blocks of the given size, cut at every event as the Engine does. */
Samples perform (bool bass, int rate, int block, double seconds)
{
    const auto i = make (bass, rate, 7);
    Rng rng (99);
    const int total = static_cast<int> (seconds * rate);
    Samples x (static_cast<std::size_t> (total));
    int next = 0;
    for (int at = 0; at < total;)
    {
        if (at == next)
        {
            const int s = static_cast<int> (rng.uniform() * 9);
            const float what = rng.uniform();
            auto k = hit (s, static_cast<int> (rng.uniform() * 25), rng.uniform(), 0, static_cast<Articulation> (static_cast<int> (rng.uniform() * 10)));
            k.palm = rng.uniform() < 0.5f ? 0.0f : rng.uniform();
            k.position = rng.uniform();
            k.up = rng.uniform() < 0.5f;
            k.bendCents = rng.uniform() < 0.2f ? 200 * rng.bipolar() : 0;
            if (what < 0.65f) i->stroke (k); else if (what < 0.85f) i->bend (k.string, 5000 * rng.bipolar()); else i->release ({ 0, k.string });
            // Often within the few samples in which the pick still lies on the string.
            next = at + 1 + static_cast<int> ((rng.uniform() < 0.2f ? 0.001f : 0.12f) * rng.uniform() * static_cast<float> (rate));
        }
        const int n = std::min ({ block - at % block, next - at, total - at });
        i->process (x.data() + at, n);
        at += n;
    }
    return x;
}
}

TEST ("strings", "the block size does not change one bit")
{
    const DenormalGuard guard;
    for (const bool bass : { false, true })
        for (const int rate : { 48000, 96000 })
        {
            const auto want = perform (bass, rate, 2048, 6);
            for (const int block : { 1, 16, 37, 128 })
            {
                const auto got = perform (bass, rate, block, 6);
                CHECK (std::memcmp (got.data(), want.data(), want.size() * sizeof (float)) == 0);
            }
        }
}

TEST ("strings", "random playing: no NaN, no runaway, no allocation, and the same loudness at every rate")
{
    const DenormalGuard guard;
    for (const bool bass : { false, true })
    {
        double reference = 0;
        for (const int rate : { 44100, 48000, 96000, 192000 })
        {
            const auto x = perform (bass, rate, 512, 10);
            CHECK (std::all_of (x.begin(), x.end(), [] (float v) { return std::isfinite (v); }));
            const double peak = measure::samplePeakDb (x), loud = measure::rmsDb (note (bass, hit (0, 0, 0.8f, kChug), 0.4, 3, rate));
            if (rate == 44100) reference = loud;
            std::cout << "    " << rate << " Hz: peak " << peak << " dBFS\n";
            CHECK (peak < 3); // nine strings may ring
            CHECK_NEAR ("a chug against 44.1 kHz, dB", loud - reference, 0, 0.2);
        }
    }

    const auto i = make (false);
    Rng rng (3);
    Samples x (2048);
    int count = 0;
    {
        const AllocationCounter counter;
        for (int k = 0; k < 2000; ++k)
        {
            i->stroke (hit (static_cast<int> (rng.uniform() * 9), static_cast<int> (rng.uniform() * 25), rng.uniform(), 0, static_cast<Articulation> (static_cast<int> (rng.uniform() * 10))));
            if (k % 3 == 0) i->release ({ 0, static_cast<std::uint8_t> (rng.uniform() * 9) });
            if (k % 500 == 0) { i->reset (static_cast<std::uint64_t> (k)); i->setTuning (Tuning::guitarDrop()); }
            i->process (x.data(), 1 + static_cast<int> (rng.uniform() * 2047));
        }
        count = counter.count();
    }
    CHECK_NEAR ("allocations", count, 0, 0);
}
