#include "AllocationCounter.h"
#include "Test.h"
#include "measure/Fft.h"
#include "measure/Measure.h"
#include "../core/src/strings/StringSpec.h"
#include <tkt/DenormalGuard.h>
#include <tkt/Models.h>
#include <tkt/Rng.h>
#include <algorithm>
#include <array>
#include <complex>
#include <cstring>
#include <numbers>
#include <tuple>
#include <utility>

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

//============================================================================== techniques, pickups and bass hands
namespace {
constexpr const char* kKindNames[2][3] = { { "tight", "thick", "clear" }, { "pick", "finger", "slap" } };

std::unique_ptr<StringInstrument> makeKind (bool bass, int kind, int rate = 48000, std::uint64_t seed = 1)
{
    auto i = bass ? makeBass (static_cast<BassHand> (kind)) : makeGuitar (static_cast<PickupKind> (kind));
    i->prepare (rate, 2048);
    i->setTuning (bass ? Tuning::bassStandard() : Tuning::guitarStandard());
    i->reset (seed);
    return i;
}

Samples noteOf (bool bass, int kind, const Stroke& s, double seconds, std::uint64_t seed = 1, int rate = 48000)
{
    const auto i = makeKind (bass, kind, rate, seed);
    Samples x;
    i->stroke (s);
    run (*i, x, seconds, rate);
    return x;
}

Stroke technique (Articulation art, int string, int fret, float velocity = 0.8f, float position = 0.2f)
{
    auto s = hit (string, fret, velocity, 0, art);
    s.position = position;
    return s;
}

/** Where partial k of a stiff string lies, worked out here and not by the model. */
double stiffHz (bool bass, int string, int fret, int k)
{
    const auto& spec = bass ? kPickBass : kTightHumbucker;
    const double B = spec.strings[string].stiffness * std::exp2 (fret / 6.0), t = spec.tunedOn;
    return spec.tuning.frequency (string, fret) * k * std::sqrt ((1 + B * k * k) / (1 + B * t * t));
}

/** Level of what lies at `hz`, dBFS. The window's own sides are 92 dB down. */
double levelAt (const Samples& x, double hz, double from, double seconds)
{
    std::complex<double> z = 0;
    const auto n = static_cast<std::size_t> (seconds * 48000), a = static_cast<std::size_t> (from * 48000);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double u = 2 * pi * static_cast<double> (i) / static_cast<double> (n);
        z += static_cast<double> (x[a + i]) * (0.35875 - 0.48829 * std::cos (u) + 0.14128 * std::cos (2 * u) - 0.01168 * std::cos (3 * u)) * std::polar (1.0, -2 * pi * hz * static_cast<double> (i) / 48000);
    }
    return measure::toDb (2 * std::abs (z) / (0.35875 * static_cast<double> (n)));
}

/** Power between two frequencies, dB, in a stretch of sound. */
double bandDb (const Samples& x, double low, double high, double from, double seconds, int rate = 48000)
{
    const auto n = static_cast<std::size_t> (seconds * rate), a = static_cast<std::size_t> (from * rate);
    std::vector<std::complex<double>> f (measure::nextPowerOfTwo (2 * n));
    for (std::size_t i = 0; i < n; ++i)
        f[i] = static_cast<double> (x[a + i]) * (0.5 - 0.5 * std::cos (2 * pi * static_cast<double> (i) / static_cast<double> (n)));
    measure::fft (f);
    double sum = 0;
    for (std::size_t k = 1; k < f.size() / 2; ++k)
        if (const double hz = static_cast<double> (k) * rate / static_cast<double> (f.size()); hz >= low && hz < high) sum += std::norm (f[k]);
    return measure::powerToDb (sum / static_cast<double> (n) / static_cast<double> (f.size()));
}

/** Pitch of the lowest partial every 10 ms, in cents from `hz`, over 3 or more of its periods. */
std::vector<double> pitchTrack (const Samples& x, double hz)
{
    std::vector<double> out;
    const double window = 4.5 / hz;
    for (double t = 0; t + window + 0.002 < static_cast<double> (x.size()) / 48000; t += 0.01)
        out.push_back (measure::cents (partialHz (x, hz, t, window, 0.002), hz));
    return out;
}
}

TEST ("strings", "a natural harmonic: only the partials with a node under the finger, at their own pitch, and long")
{
    struct Case { int fret, partial; };
    double worstCents = 0, worstOther = -200;
    for (const int string : { 0, 3, 5, 8 })
        for (const auto [fret, partial] : { Case { 0, 2 }, { 1, 8 }, { 3, 6 }, { 4, 5 }, { 5, 4 }, { 7, 3 }, { 9, 5 }, { 12, 2 }, { 13, 2 }, { 16, 5 }, { 19, 3 }, { 24, 4 } })
        {
            const double open = stiffHz (false, string, 0, 1), window = std::max (0.12, 8.5 / open), want = stiffHz (false, string, 0, partial);
            const auto x = noteOf (false, 0, technique (Articulation::NaturalHarmonic, string, fret), 1.6);
            const double cents = std::abs (measure::cents (partialHz (x, want, 0.1, 4.2 / open, 0.2 / open), want));
            double rings = -200, other = -200;
            for (int k = 1; stiffHz (false, string, 0, k) < 5000 && k < 40; ++k)
            {
                auto& most = k % partial == 0 ? rings : other;
                most = std::max (most, levelAt (x, stiffHz (false, string, 0, k), 0.1, window));
            }
            worstCents = std::max (worstCents, cents);
            worstOther = std::max (worstOther, other - rings);
            CHECK (cents < 1);
            CHECK (other - rings < -40);
            if (string == 0) CHECK (levelAt (x, want, 1.1, window) - levelAt (x, want, 0.1, window) > -20);
        }
    std::cout << "    worst of 48: " << worstCents << " cents off the stiff string's partial, others " << worstOther << " dB under it after 0.1 s\n";
    for (const bool bass : { false, true })
        for (int kind = 0; kind < 3; ++kind)
        {
            const auto x = noteOf (bass, kind, technique (Articulation::NaturalHarmonic, 0, 12), 1);
            const double one = levelAt (x, stiffHz (bass, 0, 0, 1), 0.1, 0.4), two = std::max (levelAt (x, stiffHz (bass, 0, 0, 2), 0.1, 0.4), levelAt (x, stiffHz (bass, 0, 0, 4), 0.1, 0.4));
            std::cout << "    " << kKindNames[bass][kind] << ", 12th fret: the open note lies " << one - two << " dB under the harmonic\n";
            CHECK (one - two < -40);
        }
}

TEST ("strings", "a pinch squeals over a weak fundamental, and the hand's place picks the partial")
{
    /** The partial heard once the thumb has passed. Its own multiples ring too, so the lowest within 10 dB of the loudest. */
    const auto squeal = [] (const Samples& x, int string, int fret)
    {
        std::vector<double> loud;
        for (int k = 1; stiffHz (false, string, fret, k) < 4000; ++k)
            loud.push_back (levelAt (x, stiffHz (false, string, fret, k), 0.1, std::max (0.12, 8.5 / stiffHz (false, string, fret, 1))));
        const double most = *std::max_element (loud.begin(), loud.end());
        const auto lowest = std::find_if (loud.begin(), loud.end(), [&] (double l) { return l > most - 10; });
        return std::pair { static_cast<int> (lowest - loud.begin()) + 1, *lowest };
    };
    struct Case { int string, fret; };
    for (const auto [string, fret] : { Case { 0, 0 }, { 0, 3 }, { 1, 2 }, { 3, 0 }, { 3, 5 }, { 4, 7 }, { 6, 7 }, { 8, 5 } })
    {
        const auto x = noteOf (false, 0, technique (Articulation::PinchHarmonic, string, fret, 1), 1);
        const auto [k, loud] = squeal (x, string, fret);
        const double one = stiffHz (false, string, fret, 1), at = stiffHz (false, string, fret, k), low = levelAt (x, one, 0.1, std::max (0.12, 8.5 / one)) - loud;
        const double cents = measure::cents (partialHz (x, at, 0.1, 4.2 / one, 0.2 / one), at);
        // The bite: under the squeal the whole string sounds for the first moment.
        const double bite = bandDb (x, 0.5 * one, 0.7 * at, 0.0, 0.03) - bandDb (x, 0.5 * one, 0.7 * at, 0.15, 0.03);
        std::cout << "    string " << 9 - string << " fret " << fret << ": partial " << k << ", " << at << " Hz, " << cents << " cents off, fundamental " << low << " dB, start " << bite << " dB over the rest\n";
        CHECK (k >= 3 && at > 300 && at < 1600);
        CHECK (low < -20);
        CHECK (std::abs (cents) < 3);
        CHECK (bite > 6);
    }
    const auto partialAt = [&] (float position) { return squeal (noteOf (false, 0, technique (Articulation::PinchHarmonic, 1, 2, 1, position), 1), 1, 2).first; };
    std::cout << "    F#1, fret 2, from the bridge to the neck: partial " << partialAt (0) << ", " << partialAt (0.1f) << ", " << partialAt (0.2f) << ", " << partialAt (0.4f) << "\n";
    CHECK (partialAt (0) > partialAt (0.1f) && partialAt (0.1f) > partialAt (0.2f) && partialAt (0.2f) > partialAt (0.4f));

    const auto i = makeKind (false, 0);
    Samples x;
    i->stroke (technique (Articulation::PinchHarmonic, 3, 5, 1));
    run (*i, x, 0.3);
    const double at = stiffHz (false, 3, 5, squeal (noteOf (false, 0, technique (Articulation::PinchHarmonic, 3, 5, 1), 1), 3, 5).first);
    i->bend (3, 40);
    run (*i, x, 0.7);
    CHECK_NEAR ("the squeal bent 40 cents up", measure::cents (partialHz (x, at * std::exp2 (40.0 / 1200), 0.5, 0.04, 0.002), at), 40, 3);
}

TEST ("strings", "vibrato: held first, then 5 to 6 Hz, 20 to 40 cents, only upwards, a little uneven")
{
    const auto shake = [] (float velocity, std::uint64_t seed, float bent = 0)
    {
        const auto i = makeKind (false, 0, 48000, seed);
        Samples x;
        i->stroke (technique (Articulation::Vibrato, 6, 7, velocity));
        if (bent != 0) i->bend (6, bent);
        run (*i, x, 2.6);
        const double hz = stiffHz (false, 6, 7, 1);
        auto c = pitchTrack (x, hz * std::exp2 (static_cast<double> (bent) / 1200));
        const double rest = median ({ c.begin() + 8, c.begin() + 18 });
        for (auto& v : c) v -= rest;
        struct { double start = 0, rate = 0, depth = 0, low = 0, uneven = 0, rest = 0; } r;
        r.rest = rest;
        while (c[static_cast<std::size_t> (r.start * 100)] < 5) r.start += 0.01;
        std::vector<double> tops, times;
        for (std::size_t k = 60; k + 4 < c.size(); ++k)
            if (c[k] >= *std::max_element (c.begin() + static_cast<long> (k) - 4, c.begin() + static_cast<long> (k) + 5) && c[k] > 5) { tops.push_back (c[k]); times.push_back (static_cast<double> (k)); }
        r.rate = 100 * static_cast<double> (tops.size() - 1) / (times.back() - times.front());
        r.depth = median (tops);
        r.low = *std::min_element (c.begin() + 10, c.end());
        r.uneven = *std::max_element (tops.begin(), tops.end()) - *std::min_element (tops.begin(), tops.end());
        return r;
    };
    double before = 0;
    for (const float velocity : { 0.1f, 0.5f, 1.0f })
    {
        std::vector<double> depths;
        for (std::uint64_t seed = 1; seed <= 6; ++seed)
        {
            const auto r = shake (velocity, seed);
            if (seed == 1) std::cout << "    velocity " << velocity << ": from " << r.start << " s, " << r.rate << " Hz, " << r.depth << " cents, lowest " << r.low << ", tops " << r.uneven << " cents apart\n";
            CHECK (r.start > 0.15 && r.start < 0.45);
            CHECK (r.rate > 5 && r.rate < 6);
            CHECK (r.depth > 18 && r.depth < 42);
            CHECK (r.low > -2);
            CHECK (r.uneven > 1 && r.uneven < 15);
            depths.push_back (r.depth);
        }
        CHECK (median (depths) > before + 4);
        before = median (depths);
    }
    const auto bent = shake (0.5f, 1, 200), straight = shake (0.5f, 1);
    CHECK_NEAR ("on a bend of 200: cents between the two depths", bent.depth - straight.depth, 0, 1.5);
    CHECK_NEAR ("on a bend of 200: where it rests", bent.rest - straight.rest, 0, 3);
}

TEST ("strings", "a bend takes its time, shakes once it has arrived, goes back, and a fall slides down as the note is let go")
{
    const auto play = [] (const Stroke& s, double ring, double after, float touch = 0)
    {
        const auto i = makeKind (false, 0, 48000, 3);
        i->setTouch (touch);
        Samples x;
        i->stroke (s);
        run (*i, x, ring);
        i->release ({ 0, s.string });
        run (*i, x, after);
        return pitchTrack (x, stiffHz (false, 6, 7, 1));
    };
    const auto at = [] (const std::vector<double>& c, double t) { return c[static_cast<std::size_t> (t * 100)]; };
    auto s = technique (Articulation::Open, 6, 7, 0.8f);
    s.bendCents = 200;
    s.finger = { 0.5f, 1.2f, 0, 0 };
    const auto back = play (s, 1.8, 0);
    std::cout << "    bent over 0.5 s, back at 1.2 s: " << at (back, 0.12) << ", " << at (back, 0.25) << ", " << at (back, 0.7) << ", " << at (back, 1.6) << " cents\n";
    CHECK (at (back, 0.12) > 5 && at (back, 0.12) < 60);
    CHECK_NEAR ("halfway, cents", at (back, 0.25), 143, 25); // a hand is fastest at a third of the way, and creeps up to the pitch (D49)
    CHECK_NEAR ("arrived, cents", at (back, 0.7), 200, 6);
    CHECK_NEAR ("gone back, cents", at (back, 1.6), 0, 6);

    s.finger = { 0.3f, 0, 60, 0 };
    const auto wide = play (s, 2.2, 0);
    double low = 1000, high = 0;
    for (double t = 1.2; t < 2.1; t += 0.01) { low = std::min (low, at (wide, t)); high = std::max (high, at (wide, t)); }
    CHECK_NEAR ("a shake on top of the bend, lowest, cents", low, 200, 12);
    CHECK_NEAR ("and how far it goes, cents", high - low, 60, 14);

    s.bendCents = 0;
    s.finger = { 0, 0, 0, 300 };
    const auto falls = play (s, 0.8, 0.12);
    CHECK_NEAR ("held, cents", at (falls, 0.7), 0, 6);
    CHECK (at (falls, 0.88) < -60);
}

TEST ("strings", "a bend waits at its fret, and a slide steps from fret to fret and loses its top")
{
    const auto play = [] (std::vector<Stroke> strokes, double first)
    {
        const auto i = makeKind (false, 0, 48000, 5);
        Samples x;
        i->stroke (strokes[0]);
        run (*i, x, first);
        for (std::size_t k = 1; k < strokes.size(); ++k) i->stroke (strokes[k]);
        run (*i, x, 1.4 - first);
        return x;
    };
    auto bent = technique (Articulation::Open, 6, 7, 0.7f);
    bent.bendCents = 200;
    bent.finger.bendSeconds = 0.25f;
    bent.finger.waitSeconds = 0.2f;
    const auto c = pitchTrack (play ({ bent }, 0.1), stiffHz (false, 6, 7, 1));
    CHECK_NEAR ("while it waits, cents", median ({ c.begin() + 10, c.begin() + 17 }), 0, 6);
    CHECK (c[32] > 40 && c[32] < 190);
    CHECK_NEAR ("arrived, cents", median ({ c.begin() + 60, c.begin() + 90 }), 200, 8);

    // Four frets take 0.12 s: the pitch stands on every fret in between.
    const auto from = technique (Articulation::Open, 6, 5, 0.7f), to = technique (Articulation::Slide, 6, 9, 0.7f);
    const auto slid = play ({ from, to }, 0.5), stays = play ({ from }, 0.5);
    const auto s = pitchTrack (slid, stiffHz (false, 6, 5, 1));
    CHECK_NEAR ("the slide arrives, cents", median ({ s.begin() + 80, s.begin() + 110 }), 400, 8);
    CHECK (s[50] < 60 && s[56] > 100 && s[56] < 330);
    const auto top = [] (const Samples& x) { return bandDb (x, 500, 2500, 0.7, 0.3); };
    std::cout << "    500 to 2500 Hz after the slide against no slide: " << top (slid) - top (stays) << " dB\n";
    CHECK (top (slid) - top (stays) < -3 && top (slid) - top (stays) > -14);
}

TEST ("strings", "a finger with touch shakes a long note that rings alone, and nothing else")
{
    const auto play = [] (std::vector<Stroke> strokes, float touch)
    {
        const auto i = makeKind (false, 0, 48000, 5);
        i->setTouch (touch);
        Samples x;
        for (const auto& s : strokes) i->stroke (s);
        run (*i, x, 2.2);
        return x;
    };
    const auto shape = [] (const Samples& x, int fret)
    {
        const auto c = pitchTrack (x, stiffHz (false, 6, fret, 1));
        const std::vector<double> early (c.begin() + 20, c.begin() + 32), late (c.begin() + 120, c.begin() + 210);
        return std::pair { *std::max_element (early.begin(), early.end()) - *std::min_element (early.begin(), early.end()),
                           *std::max_element (late.begin(), late.end()) - *std::min_element (late.begin(), late.end()) };
    };
    const auto fretted = technique (Articulation::Open, 6, 7, 0.7f), open = technique (Articulation::Open, 6, 0, 0.7f), beside = technique (Articulation::Open, 5, 7, 0.7f);
    const auto [early, late] = shape (play ({ fretted }, 1), 7);
    const auto [heldEarly, heldLate] = shape (play ({ fretted }, 0), 7);
    std::cout << "    touch 1: " << early << " cents at first, " << late << " later; touch 0: " << heldEarly << " and " << heldLate << "\n";
    CHECK (early < 6);
    CHECK (late > 25 && late < 60); // as wide as players do (D49)
    CHECK (heldLate < 5);
    CHECK (play ({ open }, 1) == play ({ open }, 0));
    auto muted = fretted;
    muted.palm = 0.9f;
    CHECK (play ({ muted }, 1) == play ({ muted }, 0));
    CHECK (play ({ fretted, beside }, 1) != play ({ fretted }, 1));
}

TEST ("strings", "a pick scrape falls, or rises with an up stroke, has no pitch and no note, and does not click")
{
    const auto centre = [] (const Samples& x, double from)
    {
        double sum = 0, all = 0;
        for (double hz = 300; hz < 9000; hz *= std::exp2 (1.0 / 6)) { const double p = std::pow (10, bandDb (x, hz, hz * std::exp2 (1.0 / 6), from, 0.08) / 10); sum += p * std::log2 (hz); all += p; }
        return std::exp2 (sum / all);
    };
    for (int kind = 0; kind < 3; ++kind)
        for (const bool up : { false, true })
            for (std::uint64_t seed = 1; seed <= 4; ++seed)
            {
                auto s = technique (Articulation::Scrape, static_cast<int> (seed) % 3, 0);
                s.up = up;
                const auto x = noteOf (false, kind, s, 1.2, seed);
                int pitched = 0;
                for (double t = 0.02; t < 0.4; t += 0.04) pitched += measure::pitch (Signal (x).subspan (static_cast<std::size_t> (t * 48000), 4800), 48000).has_value();
                double end = 0;
                while (measure::rmsDb (Signal (x).subspan (static_cast<std::size_t> (end * 48000), 960)) > -60 || end < 0.1) end += 0.02;
                const double first = centre (x, 0.03), last = centre (x, 0.36);
                const auto broken = measure::clicks (x, 48000).size();
                if (seed == 1) std::cout << "    " << kKindNames[0][kind] << (up ? ", up" : ", down") << ": centre " << first << " to " << last << " Hz, " << end << " s, " << pitched << " of 10 stretches with a pitch, " << broken << " clicks, over 9 kHz " << click (x, 0, 1) << " dBFS\n";
                CHECK (up ? last > 1.25 * first : first > 1.25 * last);
                CHECK (pitched == 0);
                CHECK (broken == 0);
                CHECK (end > 0.35 && end < 0.7);
                CHECK (measure::samplePeakDb (Signal (x).last (4800)) < -120);
            }

    // On a ringing string the note is gone, and a hand laid on it stops the scrape.
    const auto i = makeKind (false, 0);
    Samples x;
    i->stroke (hit (0));
    run (*i, x, 0.5);
    i->stroke (technique (Articulation::Scrape, 0, 0));
    run (*i, x, 0.25);
    const double note = levelAt (x, stiffHz (false, 0, 0, 2), 0.1, 0.12), left = levelAt (x, stiffHz (false, 0, 0, 2), 0.6, 0.12);
    i->release ({ 0, 0 });
    run (*i, x, 0.4);
    std::cout << "    the note it lands on: " << left - note << " dB; 30 ms after a stop " << measure::rmsDb (Signal (x).subspan (37440, 960)) << " dBFS\n";
    CHECK (left - note < -40);
    CHECK (measure::rmsDb (Signal (x).subspan (37440, 960)) < -90);
}

TEST ("strings", "bass fingers are rounder, slower and take turns; a slap hits the frets and leaves a full note; the palm works with all")
{
    const auto middleOf = [] (auto&& f) { std::vector<double> v; for (std::uint64_t seed = 1; seed <= 9; ++seed) v.push_back (f (seed)); return median (v); };
    double over[3], knock[3], low[3], start[3];
    for (int kind = 0; kind < 3; ++kind)
    {
        const auto k = static_cast<std::size_t> (kind);
        over[k] = middleOf ([&] (std::uint64_t seed) { return bright (noteOf (true, kind, hit (0), 0.7, seed)); });
        knock[k] = middleOf ([&] (std::uint64_t seed) { return bandDb (noteOf (true, kind, hit (0), 0.7, seed), 1200, 5000, 0, 0.02); });
        low[k] = middleOf ([&] (std::uint64_t seed) { return bandDb (noteOf (true, kind, hit (0), 0.7, seed), 20, 250, 0.15, 0.4); });
        // How long until the middle of the note is within 6 dB of its loudest: the lowest partials are slow with any hand.
        start[k] = middleOf ([&] (std::uint64_t seed)
        {
            const auto x = noteOf (true, kind, hit (1, 0, 0.6f), 0.2, seed);
            std::vector<double> e;
            for (int ms = 0; ms < 60; ++ms) e.push_back (bandDb (x, 250, 2000, 0.001 * ms, 0.004));
            const double most = *std::max_element (e.begin(), e.end());
            return static_cast<double> (std::find_if (e.begin(), e.end(), [&] (double v) { return v > most - 6; }) - e.begin()) + 2;
        });
        std::cout << "    " << kKindNames[1][k] << ": over 1 kHz " << over[k] << " dB, first 20 ms at 1.2 to 5 kHz " << knock[k] << " dB, under 250 Hz later " << low[k] << " dB, full after " << start[k] << " ms\n";
        const Stroke chug = hit (0, 0, 0.8f, kChug);
        const auto fall = [&] (const Stroke& s) { return middleOf ([&] (std::uint64_t seed) { return measure::decay (noteOf (true, kind, s, 0.6, seed), 48000, Tuning::bassStandard().frequency (0, 0)).at300ms.value_or (0); }); };
        const double muted = fall (chug), open = fall (hit (0, 0, 0.8f));
        std::cout << "    at 0.3 s: open " << open << " dB, under the palm " << muted << " dB\n";
        CHECK (muted < open - 6 && muted > -16);
    }
    CHECK (over[1] < over[0] - 3);
    CHECK (start[1] > start[0] + 3 && start[1] < start[0] + 12); // slower, but not late
    CHECK (knock[2] > knock[0] + 12);
    CHECK_NEAR ("slap against pick, low end of the held note, dB", low[2] - low[0], 0, 4);

    // Eight strokes: every second one is the weaker, rounder finger. After a rest the first finger begins again.
    std::vector<double> first, second;
    double again = 0, start1 = 0;
    for (std::uint64_t seed = 1; seed <= 80; ++seed)
    {
        const auto i = makeKind (true, 1, 48000, seed);
        for (int k = 0; k < 8; ++k)
        {
            Samples x;
            i->stroke (hit (2, 0, 0.8f));
            run (*i, x, 0.25);
            (k % 2 == 0 ? first : second).push_back (measure::rmsDb (x));
            if (k == 0) start1 += measure::rmsDb (x) / 80;
        }
        Samples rest, x;
        run (*i, rest, 1);
        i->stroke (hit (2, 0, 0.8f));
        run (*i, x, 0.25);
        again += measure::rmsDb (x) / 80;
    }
    CHECK_NEAR ("the second finger against the first, dB", median (second) - median (first), -0.8, 0.4);
    CHECK_NEAR ("after a rest against the very first stroke, dB", again - start1, 0, 0.5);
}

TEST ("strings", "pickups and hands differ in tone and not in loudness")
{
    // Same stroke, same loudness: within 1 dB over the first 0.45 s, whatever is played.
    struct Case { const char* name; Articulation art; int fret; float velocity, palm; };
    double worst = 0;
    for (const bool bass : { false, true })
        for (const auto& c : { Case { "open", Articulation::Open, 0, 1, 0 }, { "soft", Articulation::Open, 5, 0.4f, 0 }, { "fret 12", Articulation::Open, 12, 0.8f, 0 }, { "palm", Articulation::PalmMute, 0, 0.8f, kChug }, { "dead", Articulation::Dead, 0, 0.8f, 0 },
                               { "vibrato", Articulation::Vibrato, 7, 0.8f, 0 }, { "harmonic", Articulation::NaturalHarmonic, 7, 0.8f, 0 }, { "pinch", Articulation::PinchHarmonic, 3, 1, 0 }, { "scrape", Articulation::Scrape, 0, 0.8f, 0 } })
            for (int string = 0; string < (bass ? 5 : 9); string += 2)
            {
                double loud[3];
                for (int kind = 0; kind < 3; ++kind)
                {
                    std::vector<double> l;
                    for (std::uint64_t seed = 1; seed <= 9; ++seed)
                    {
                        auto s = hit (string, c.fret, c.velocity, 0, c.art);
                        s.palm = c.palm;
                        l.push_back (measure::rmsDb (noteOf (bass, kind, s, 0.45, seed)));
                    }
                    loud[kind] = median (l);
                }
                for (int kind = 1; kind < 3; ++kind)
                {
                    const double apart = loud[kind] - loud[0];
                    if (std::abs (apart) > std::abs (worst)) worst = apart;
                    if (std::abs (apart) > 1) std::cout << "    " << kKindNames[bass][kind] << ", string " << string << ", " << c.name << ": " << apart << " dB\n";
                    CHECK (std::abs (apart) <= 1);
                }
            }
    std::cout << "    the most that two kinds differ at the same stroke: " << worst << " dB\n";

    // What a band holds against the whole note, over all the strings: one alone shows where its nodes lie.
    double share[3][3] {};
    const double edges[] = { 500, 2000, 3000, 6500 };
    for (int kind = 0; kind < 3; ++kind)
        for (int string = 0; string < 9; ++string)
            for (std::uint64_t seed = 1; seed <= 5; ++seed)
            {
                const auto x = noteOf (false, kind, hit (string), 0.2, seed);
                for (int band = 0; band < 3; ++band) share[kind][band] += (bandDb (x, edges[band], edges[band + 1], 0, 0.08) - bandDb (x, 20, 9000, 0, 0.08)) / 45;
            }
    for (int kind = 1; kind < 3; ++kind)
        std::cout << "    " << kKindNames[0][kind] << " against tight: " << share[kind][0] - share[0][0] << " dB at 0.5 to 2 kHz, " << share[kind][1] - share[0][1] << " at 2 to 3, " << share[kind][2] - share[0][2] << " at 3 to 6.5\n";
    CHECK (std::abs (share[1][0] - share[0][0]) < 3 && std::abs (share[2][0] - share[0][0]) < 3);
    CHECK (share[1][1] < share[0][1] - 1.5 && share[1][2] < share[0][2] - 4);
    CHECK (share[2][1] > share[0][1] + 4 && share[2][2] > share[0][2] + 8);
}

TEST ("strings", "the six-string is as loud as the nine-string, in tune, and its three pickups differ")
{
    const auto make = [] (int kind, std::uint64_t seed)
    {
        auto i = makeGuitar (PickupKind::TightHumbucker);
        i->prepare (48000, 2048);
        i->setTuning (Tuning::guitarSix());
        i->setKind (kind);
        i->reset (seed);
        return i;
    };
    double share[3] {}, worst = 0;
    for (int pickup = 0; pickup < kPickups; ++pickup)
        for (int string = 0; string < 6; ++string)
        {
            std::vector<double> loud;
            for (std::uint64_t seed = 1; seed <= 5; ++seed)
            {
                Samples x;
                const auto i = make (guitarKind (GuitarModel::SixString, pickup), seed);
                i->stroke (hit (string));
                run (*i, x, 0.5);
                loud.push_back (measure::rmsDb (x));
                share[pickup] += (bandDb (x, 2000, 5000, 0, 0.08) - bandDb (x, 20, 9000, 0, 0.08)) / 30;
                const double hz = Tuning::guitarSix().frequency (string, 0), cents = measure::cents (partialHz (x, hz, 0.1, 0.1, 0.002), hz);
                if (std::abs (cents) > std::abs (worst)) worst = cents;
            }
            CHECK_NEAR ("loudness of a string, dB", median (loud), -25, 1.3);
        }
    std::cout << "    2 to 5 kHz against all: bridge " << share[0] << ", neck " << share[1] << ", one coil " << share[2] << " dB; furthest from its pitch " << worst << " cents\n";
    CHECK (share[1] < share[0] - 3 && share[2] > share[0] + 3);
    CHECK (std::abs (worst) < 8); // the first partial alone, which a stiff string has a little low
}

TEST ("strings", "every kind and technique is in tune after 0.1 s")
{
    double worst = 0;
    for (const bool bass : { false, true })
        for (int kind = 0; kind < 3; ++kind)
            for (const auto art : { Articulation::Open, Articulation::Vibrato, Articulation::PinchHarmonic })
                for (const auto& [string, fret] : { std::pair { 0, 0 }, { 0, 5 }, { 2, 3 }, { 4, 12 } })
                {
                    // Vibrato is judged while the finger still holds, a pinch by its squeal.
                    const auto x = noteOf (bass, kind, technique (art, string, fret, 1), 0.6);
                    const double one = stiffHz (bass, string, fret, 1);
                    int k = 1;
                    double most = -200;
                    for (int j = 1; j <= 24 && one * j < 2500; ++j)
                        if (const double l = levelAt (x, stiffHz (bass, string, fret, j), 0.1, std::max (0.1, 4.5 / one)); l > most) { most = l; k = j; }
                    const double hz = stiffHz (bass, string, fret, k), cents = measure::cents (partialHz (x, hz, 0.1, std::min (0.1, 4.2 / one), 0.002), hz);
                    if (std::abs (cents) > std::abs (worst)) worst = cents;
                    CHECK (std::abs (cents) < 3);
                }
    std::cout << "    worst of 72: " << worst << " cents\n";
}

TEST ("strings", "another pickup or hand comes with the next stroke of each string, and nothing that rings hears of it")
{
    for (const bool bass : { false, true })
        for (int from = 0; from < 3; ++from)
            for (int to = 0; to < 3; ++to)
            {
                if (from == to) continue;
                const auto changed = makeKind (bass, from), kept = makeKind (bass, from);
                Samples a, b;
                for (const auto& i : { changed.get(), kept.get() })
                {
                    auto& x = i == kept.get() ? b : a;
                    i->stroke (hit (0));
                    i->stroke (technique (Articulation::Vibrato, 2, 5));
                    run (*i, x, 0.3);
                    if (i == changed.get()) i->setKind (to);
                    run (*i, x, 0.4);
                }
                CHECK (a == b); // ringing strings: the same samples
                changed->setKind (-1);
                changed->setKind (3); // no such thing
                changed->stroke (hit (0));
                kept->stroke (hit (0));
                run (*changed, a, 0.4);
                run (*kept, b, 0.4);
                CHECK (a != b);
                const double c = click (a, 0.699, 0.75), first = click (noteOf (bass, to, hit (0), 0.4), 0, 0.03);
                if (from == 0 || to == 0) std::cout << "    " << kKindNames[bass][from] << " to " << kKindNames[bass][to] << ", picked on a ringing string: " << c << " dBFS over 9 kHz, out of silence " << first << "\n";
                CHECK (c < std::max (first, -69.0) + 6);
            }
    // Told before the first note, it is the instrument that was made as that kind.
    for (const bool bass : { false, true })
        for (int kind = 0; kind < 3; ++kind)
        {
            const auto i = makeKind (bass, 0);
            Samples x;
            i->setKind (kind);
            i->stroke (hit (1, 3));
            run (*i, x, 0.3);
            CHECK (x == noteOf (bass, kind, hit (1, 3), 0.3));
        }
}

namespace {
/** Random playing of everything there is, with the kind changed under it. */
Samples performAll (bool bass, int rate, int block, double seconds, std::uint64_t seed = 7)
{
    const auto i = makeKind (bass, 0, rate, seed);
    Rng rng (seed + 100);
    const int total = static_cast<int> (seconds * rate);
    Samples x (static_cast<std::size_t> (total));
    int next = 0;
    for (int at = 0; at < total;)
    {
        if (at == next)
        {
            const float what = rng.uniform();
            const int art = rng.uniform() < 0.6f ? 6 + static_cast<int> (rng.uniform() * 4) : static_cast<int> (rng.uniform() * 6);
            auto k = hit (static_cast<int> (rng.uniform() * 9), static_cast<int> (rng.uniform() * 25), rng.uniform(), 0, static_cast<Articulation> (art));
            k.palm = rng.uniform() < 0.7f ? 0.0f : rng.uniform();
            k.position = rng.uniform();
            k.up = rng.uniform() < 0.5f;
            if (what < 0.15f) i->setKind (static_cast<int> (rng.uniform() * 3));
            else if (what < 0.7f) i->stroke (k);
            else if (what < 0.8f) i->bend (k.string, 300 * rng.bipolar());
            else i->release ({ 0, k.string });
            next = at + 1 + static_cast<int> ((rng.uniform() < 0.25f ? 0.004f : 0.12f) * rng.uniform() * static_cast<float> (rate));
        }
        const int n = std::min ({ block - at % block, next - at, total - at });
        i->process (x.data() + at, n);
        at += n;
    }
    return x;
}
}

TEST ("strings", "every technique and every change of kind: the same bits at any block size, no NaN, no runaway, no allocation")
{
    const DenormalGuard guard;
    for (const bool bass : { false, true })
    {
        for (const int rate : { 44100, 48000, 96000, 192000 })
        {
            const auto want = performAll (bass, rate, 2048, 4);
            for (const int block : { 1, 37, 128 })
                CHECK (std::memcmp (performAll (bass, rate, block, 4).data(), want.data(), want.size() * sizeof (float)) == 0);
            CHECK (std::all_of (want.begin(), want.end(), [] (float v) { return std::isfinite (v); }));
            CHECK (measure::samplePeakDb (want) < 3);
        }
        double most = -200;
        for (std::uint64_t seed = 1; seed <= 6; ++seed) most = std::max (most, measure::samplePeakDb (performAll (bass, 48000, 512, 8, seed)));
        std::cout << "    " << (bass ? "bass" : "guitar") << ", loudest of six performances: " << most << " dBFS\n";
        CHECK (most < 3);
    }
    int count = 0;
    {
        const auto i = makeKind (true, 1);
        Rng rng (5);
        Samples x (2048);
        const AllocationCounter counter;
        for (int k = 0; k < 2000; ++k)
        {
            i->setKind (static_cast<int> (rng.uniform() * 3));
            i->stroke (hit (static_cast<int> (rng.uniform() * 5), static_cast<int> (rng.uniform() * 25), rng.uniform(), 0, static_cast<Articulation> (static_cast<int> (rng.uniform() * 10))));
            i->process (x.data(), 1 + static_cast<int> (rng.uniform() * 2047));
        }
        count = counter.count();
    }
    CHECK_NEAR ("allocations", count, 0, 0);
}

TEST ("strings", "techniques, pickups and hands sound the same at every rate")
{
    double worst = 0, worstNoise = 0;
    for (const bool bass : { false, true })
        for (int kind = 0; kind < 3; ++kind)
            for (const auto art : { Articulation::Open, Articulation::Dead, Articulation::Vibrato, Articulation::NaturalHarmonic, Articulation::PinchHarmonic, Articulation::Scrape })
            {
                const auto s = technique (art, 1, 5);
                const bool noise = art == Articulation::Scrape; // differs as noise does, most where there is little of it
                const auto octaves = [&] (int rate) // from 44 Hz: the partials of both strings lie well inside
                {
                    const auto x = noteOf (bass, kind, s, 0.42, 3, rate);
                    std::array<double, 7> db {};
                    std::vector<std::complex<double>> f (measure::nextPowerOfTwo (8 * x.size())); // fine, or an edge between two bins counts for a rate
                    for (std::size_t i = 0; i < x.size(); ++i) f[i] = static_cast<double> (x[i]) * (0.5 - 0.5 * std::cos (2 * pi * static_cast<double> (i) / static_cast<double> (x.size())));
                    measure::fft (f);
                    for (std::size_t k = 1; k < f.size() / 2; ++k)
                        if (const double o = std::log2 (static_cast<double> (k) * rate / static_cast<double> (f.size()) / 44); o >= 0 && o < 7) db[static_cast<std::size_t> (o)] += std::norm (f[k]);
                    for (auto& v : db) v = measure::powerToDb (v / static_cast<double> (x.size()) / static_cast<double> (f.size()));
                    return db;
                };
                const auto want = octaves (48000);
                const double loudest = *std::max_element (want.begin(), want.end());
                for (const int rate : { 44100, 88200, 96000, 192000 })
                {
                    const auto got = octaves (rate);
                    for (std::size_t o = 0; o < 7; ++o)
                    {
                        if (want[o] < loudest - (noise ? 20 : 40)) continue;
                        const double apart = got[o] - want[o];
                        auto& most = noise ? worstNoise : worst;
                        if (std::abs (apart) > std::abs (most)) most = apart;
                        if (std::abs (apart) > (noise ? 1.0 : 0.3)) std::cout << "    " << kKindNames[bass][kind] << ", technique " << static_cast<int> (art) << ", " << rate << " Hz, octave " << o << ": " << apart << " dB at " << want[o] - loudest << "\n";
                        CHECK (std::abs (apart) <= (noise ? 1.0 : 0.3));
                    }
                }
            }
    std::cout << "    worst octave against 48 kHz: " << worst << " dB, of a scrape " << worstNoise << " dB\n";
}

TEST ("strings", "no kind and no technique ticks over 9 kHz as it starts")
{
    for (const bool bass : { false, true })
        for (int kind = 0; kind < 3; ++kind)
            for (const auto art : { Articulation::Open, Articulation::PalmMute, Articulation::Dead, Articulation::Vibrato, Articulation::NaturalHarmonic, Articulation::PinchHarmonic })
            {
                if (kind == 0 && (art == Articulation::Open || art == Articulation::PalmMute || art == Articulation::Dead || art == Articulation::Vibrato)) continue; // the plain stroke, judged above
                double most = -200, under = -200;
                for (const int string : { 0, 2, 4 })
                    for (std::uint64_t seed = 1; seed <= 3; ++seed)
                    {
                        auto s = technique (art, string, art == Articulation::NaturalHarmonic ? 7 : 3, 1);
                        if (art == Articulation::PalmMute) s.palm = kChug;
                        const auto x = noteOf (bass, kind, s, 0.3, seed);
                        const double c = click (x, 0, 0.3);
                        most = std::max (most, c);
                        under = std::max (under, c - measure::samplePeakDb (x));
                    }
                if (art == Articulation::Open || art == Articulation::PinchHarmonic) std::cout << "    " << kKindNames[bass][kind] << (art == Articulation::Open ? ", open: " : ", pinch: ") << most << " dBFS, " << under << " dB against the peak\n";
                CHECK (most < -55 && under < -42);
            }
}
