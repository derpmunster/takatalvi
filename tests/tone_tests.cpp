#include "../core/src/tone/Filters.h"
#include "AllocationCounter.h"
#include "Test.h"
#include "measure/Measure.h"
#include <tkt/DenormalGuard.h>
#include <tkt/Models.h>
#include <tkt/Rng.h>
#include <algorithm>
#include <cmath>
#include <limits>

using namespace tkt;

namespace {

using Buffer = std::vector<float>;
using Chain = std::vector<std::unique_ptr<Processor>>;

template <typename... P>
Chain chainOf (P... p) { Chain c; (c.push_back (std::move (p)), ...); return c; }
Chain guitarChain() { return chainOf (makeGate(), makeIndustrialAmp(), makeGuitarCabinet()); }
Chain bassChain() { return chainOf (makeDrivenBassRig()); }
Chain everything() { return chainOf (makeGate(), makeIndustrialAmp(), makeGuitarCabinet(), makeDrivenBassRig(), makeMaster()); }

std::size_t at (double seconds, double rate) { return static_cast<std::size_t> (std::lround (seconds * rate)); }

/** Left channel of what comes out, with the latency taken off. `cut` gives the length of each block. */
template <typename Cut>
Buffer play (Chain& chain, const Buffer& in, double rate, Cut&& cut, std::size_t turnKnobsAt = 0)
{
    const DenormalGuard guard;
    int latency = 0;
    for (auto& p : chain) { p->prepare (rate, 2048); p->reset(); latency += p->latencySamples(); }
    Buffer l = in;
    l.resize (in.size() + static_cast<std::size_t> (latency), 0.0f);
    Buffer r = l;
    const Buffer clean = l;
    for (std::size_t a = 0; a < l.size();)
    {
        const int n = static_cast<int> (std::min (l.size() - a, static_cast<std::size_t> (cut())));
        Context c;
        c.sampleRate = rate;
        c.clean = clean.data() + a;
        if (turnKnobsAt > 0 && a == turnKnobsAt)
            for (auto& p : chain) for (int k = 0; k < 6; ++k) p->setParam (k, 0.15f + 0.1f * static_cast<float> (k));
        for (auto& p : chain) p->process (l.data() + a, r.data() + a, n, c);
        a += static_cast<std::size_t> (n);
    }
    l.erase (l.begin(), l.begin() + latency);
    return l;
}
Buffer play (Chain& chain, const Buffer& in, double rate = 48000) { return play (chain, in, rate, [] { return 128; }); }

/** A palm-muted C#1 made of sines, -12 dBFS: 7 dB down after 0.1 s, the highs gone sooner. Not a model of a
    string, but the same at every rate. */
void strike (Buffer& x, double start, double level, double rate, double length = 0.24)
{
    const auto from = at (start, rate), n = std::min (at (length, rate), x.size() - from);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = static_cast<double> (i) / rate, end = std::min (1.0, (length - t) / 0.004);
        double y = 0;
        for (int k = 1; k <= 90; ++k)
        {
            const double hz = 34.65 * k * std::sqrt (1 + 2.7e-4 * k * k);
            if (hz > 6000) break;
            y += std::sin (2 * std::numbers::pi * hz * t) / (1 + 0.02 * k * k) * std::exp (-t * (6 + 0.35 * k * k));
        }
        x[from + i] += static_cast<float> (0.12 * level * end * y);
    }
}
/** Eight strokes a quarter of a second apart, every second one `apart` dB quieter. */
Buffer riff (double rate, double apart = 0)
{
    Buffer x (at (2.0, rate), 0.0f);
    for (int k = 0; k < 8; ++k) strike (x, 0.25 * k, k % 2 ? tone::fromDb (-apart) : 1.0, rate);
    return x;
}
double rms (const Buffer& x, double from, double to, double rate = 48000)
{
    return measure::rmsDb (measure::Signal (x).subspan (at (from, rate), at (to - from, rate)));
}
void addNoise (Buffer& x, double db)
{
    Rng rng (3);
    for (auto& v : x) // twelve evens make a bell curve
    {
        double sum = -6;
        for (int k = 0; k < 12; ++k) sum += rng.uniform();
        v += static_cast<float> (tone::fromDb (db) * sum);
    }
}
double loudestStep (const Buffer& x, double from, double to)
{
    double most = 0;
    for (auto i = at (from, 48000); i < at (to, 48000); ++i) most = std::max (most, std::abs (static_cast<double> (x[i]) - 2.0 * x[i - 1] + x[i - 2]));
    return most;
}

} // namespace

TEST ("tone", "a 5 kHz tone at full drive has its false tones 60 dB down")
{
    for (const int rate : { 44100, 48000, 96000 })
        for (const bool bass : { false, true })
        {
            auto chain = bass ? bassChain() : guitarChain();
            chain[bass ? 0 : 1]->setParam (0, 1.0f);
            const double hz = measure::aliasTestFrequency (5000, rate);
            Buffer x (static_cast<std::size_t> (rate) / 2 + measure::kAliasLength);
            for (std::size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float> (0.25 * std::sin (2 * std::numbers::pi * hz * static_cast<double> (i) / rate));
            const auto y = play (chain, x, rate);
            const auto a = measure::aliasing (measure::Signal (y).subspan (static_cast<std::size_t> (rate) / 2), rate, hz);
            std::cout << "    " << (bass ? "bass" : "guitar") << " at " << rate << ": worst " << a.worstDb << ", together " << a.totalDb << " dB\n";
            CHECK (a.toneDb > -40);
            CHECK (a.worstDb < -60);
        }
}

TEST ("tone", "a gap is silent within 50 ms, over a noise floor of -70 dBFS")
{
    for (const bool bass : { false, true })
    {
        auto chain = bass ? bassChain() : guitarChain();
        auto x = riff (48000);
        x.resize (at (2.5, 48000), 0.0f);
        addNoise (x, -70);
        const auto y = play (chain, x);
        const double loud = rms (y, 0, 1.99), gap = rms (y, 2.04, 2.09); // the last stroke ends at 1.99
        std::cout << "    " << (bass ? "bass" : "guitar") << ": riff " << loud << " dBFS, gap " << gap - loud << " dB under it\n";
        CHECK (loud > -30);
        CHECK (gap - loud < -60);
    }
}

TEST ("tone", "the gate leaves a dying note alone and opens for the next stroke at once")
{
    Buffer x (at (2.0, 48000), 0.0f);
    strike (x, 0.0, 1.0, 48000, 0.7);
    strike (x, 1.0, 0.5, 48000, 0.7);
    auto chain = chainOf (makeGate());
    const auto y = play (chain, x);
    CHECK_NEAR ("change of a note's tail, dB", rms (y, 0.3, 0.6) - rms (x, 0.3, 0.6), 0, 0.01);
    CHECK_NEAR ("change of the first 5 ms, dB", rms (y, 1.0, 1.005) - rms (x, 1.0, 1.005), 0, 0.5);
}

TEST ("tone", "strokes 5 dB apart come out about 2 dB apart")
{
    for (const bool bass : { false, true })
    {
        auto chain = bass ? bassChain() : guitarChain();
        const auto y = play (chain, riff (48000, 5));
        double apart = 0;
        for (int k = 2; k < 8; k += 2) apart += (rms (y, 0.25 * k, 0.25 * k + 0.25) - rms (y, 0.25 * k + 0.25, 0.25 * k + 0.5)) / 3;
        CHECK_NEAR (bass ? "bass" : "guitar", apart, 2, 0.9);
    }
}

TEST ("tone", "the front of a stroke survives the drive")
{
    auto chain = guitarChain();
    const auto x = riff (48000), y = play (chain, x);
    const auto front = [] (const Buffer& b) { return rms (b, 1.0, 1.02) - rms (b, 1.04, 1.1); };
    const auto crest = [] (const Buffer& b) { return measure::samplePeakDb (measure::Signal (b).subspan (at (1.0, 48000), 4800)) - rms (b, 1.0, 1.1); };
    std::cout << "    first 20 ms over what follows: in " << front (x) << ", out " << front (y) << " dB; crest in " << crest (x) << ", out " << crest (y) << " dB\n";
    CHECK (front (y) > 3);
    CHECK (crest (y) > 9);
}

TEST ("tone", "the pitch of a muted C#1 can be read after the amp")
{
    auto chain = guitarChain();
    Buffer x (at (1.0, 48000), 0.0f);
    strike (x, 0, 1, 48000, 1);
    const auto y = play (chain, x);
    const auto before = measure::pitch (measure::Signal (x).subspan (4800, 28800), 48000), after = measure::pitch (measure::Signal (y).subspan (4800, 28800), 48000);
    CHECK (before.has_value());
    CHECK (after.has_value());
    if (before && after) CHECK_NEAR ("cents from the string's own", measure::cents (*after, *before), 0, 10);
}

TEST ("tone", "the bass is split flat and its bottom stays clean")
{
    double worst = 0;
    for (double hz = 25; hz < 2000; hz *= 1.1)
    {
        tone::Crossing low, high;
        low.low (130, 48000);
        high.high (130, 48000);
        double in = 0, out = 0;
        for (int i = 0; i < 48000; ++i)
        {
            const double s = std::sin (2 * std::numbers::pi * hz * i / 48000);
            const double y = (low (tone::D2 (s)) + high (tone::D2 (s))).left();
            const double w = i < 8000 ? 0 : 1 - std::cos (2 * std::numbers::pi * (i - 8000) / 40000); // no matter where the wave is cut
            in += w * s * s;
            out += w * y * y;
        }
        worst = std::max (worst, std::abs (10 * std::log10 (out / in)));
    }
    CHECK_NEAR ("worst error of the sum, dB", worst, 0, 0.05);

    auto chain = bassChain();
    Buffer x (at (3.0, 48000));
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float> (0.25 * std::sin (2 * std::numbers::pi * 40 * static_cast<double> (i) / 48000));
    const auto y = play (chain, x);
    const auto part = [&] (double hz)
    {
        double re = 0, im = 0;
        for (std::size_t i = 48000; i < 144000; ++i) { const double w = 2 * std::numbers::pi * hz * static_cast<double> (i) / 48000; re += y[i] * std::cos (w); im += y[i] * std::sin (w); }
        return std::hypot (re, im);
    };
    CHECK_NEAR ("distortion under 130 Hz, %", 100 * std::hypot (part (80), part (120)) / part (40), 0, 2);
}

TEST ("tone", "the master never goes over -1 dBTP")
{
    double highest[] { -100, -100, -100 };
    for (const int rate : { 44100, 48000, 96000, 192000 })
        for (const float amount : { 0.0f, 0.5f, 1.0f })
            for (int kind = 0; kind < 3; ++kind)
            {
                Rng rng (9);
                Buffer x (static_cast<std::size_t> (rate), 0.0f);
                for (std::size_t i = 0; i < x.size(); ++i)
                {
                    const double t = static_cast<double> (i) / rate;
                    x[i] = static_cast<float> (kind == 0 ? 4 * rng.uniform() - 2 : kind == 1 ? (std::fmod (t, 0.2) < 0.05 ? 3 * std::sin (2 * std::numbers::pi * 11025 * t + 0.8) : 0) : std::sin (2 * std::numbers::pi * 60 * t) > 0 ? 2 : -2);
                }
                x.resize (x.size() + 2000, 0.0f); // an end cut off sharply would ring in the measuring filter
                auto chain = chainOf (makeMaster());
                chain[0]->setParam (0, amount);
                const double peak = measure::truePeakDb (play (chain, x, rate));
                highest[kind] = std::max (highest[kind], peak);
                CHECK (peak <= -1.0);
                CHECK (peak > -4.0);
            }
    std::cout << "    highest true peak of noise " << highest[0] << ", bursts " << highest[1] << ", square " << highest[2] << " dBTP\n";
}

TEST ("tone", "the output does not depend on the blocks")
{
    const auto x = riff (48000, 3);
    for (const bool bass : { false, true })
    {
        const auto whole = [&] { auto c = bass ? bassChain() : guitarChain(); c.push_back (makeMaster()); return c; };
        auto a = whole();
        const auto reference = play (a, x);
        for (const int block : { 1, 16, 2048 }) { auto c = whole(); CHECK (play (c, x, 48000, [&] { return block; }) == reference); }
        Rng rng (4);
        auto c = whole();
        CHECK (play (c, x, 48000, [&] { return 1 + static_cast<int> (rng.uniform() * 700); }) == reference);

        // and with every knob turned in the middle, where all of these blocks meet
        const auto turned = [&] (int block) { auto t = whole(); return play (t, x, 48000, [&] { return block; }, 20 * 2048); };
        const auto one = turned (1);
        CHECK (one != reference);
        for (const int block : { 16, 128, 2048 }) CHECK (turned (block) == one);
    }
}

TEST ("tone", "level and tone are the same at every rate")
{
    for (const bool bass : { false, true })
    {
        std::vector<measure::Band> reference;
        for (const int rate : { 48000, 44100, 88200, 96000, 192000 })
        {
            auto chain = bass ? bassChain() : guitarChain();
            const auto y = play (chain, riff (rate), rate);
            const auto bands = measure::thirdOctaves (y, rate);
            if (reference.empty()) { reference = bands; continue; }
            double worst = 0;
            for (std::size_t i = 0; i < std::min (bands.size(), reference.size()); ++i)
                if (reference[i].hz > 35 && reference[i].hz < 9000) worst = std::max (worst, std::abs (bands[i].db - reference[i].db));
            CHECK_NEAR (std::string (bass ? "bass" : "guitar") + " at " + std::to_string (rate) + ", worst third octave, dB", worst, 0, 0.5);
        }
    }
}

TEST ("tone", "latency is what is reported, and under 5 ms")
{
    for (const int rate : { 44100, 48000, 88200, 96000, 192000 })
    {
        tone::Fine fine;
        fine.prepare (rate);
        double worst = 0;
        const auto wave = [&] (int i) { return i < 0 ? 0.0 : std::sin (2 * std::numbers::pi * 3000 * i / rate); };
        for (int i = 0; i < 4000; ++i)
        {
            const double y = fine (tone::D2 (wave (i)), [] (tone::D2 x) { return x; }).left();
            if (i > 1000) worst = std::max (worst, std::abs (y - wave (i - fine.latency())));
        }
        CHECK_NEAR ("up and down again, error", worst, 0, 0.001);

        auto chain = chainOf (makeMaster());
        chain[0]->setParam (0, 0.0f);
        Buffer x (4000);
        for (int i = 0; i < 4000; ++i) x[static_cast<std::size_t> (i)] = static_cast<float> (0.3 * wave (i));
        CHECK (play (chain, x, rate) == x);

        int samples = 0;
        for (auto& p : guitarChain()) { p->prepare (rate, 128); samples += p->latencySamples(); }
        chain[0]->prepare (rate, 128);
        samples += chain[0]->latencySamples();
        CHECK (1000.0 * samples / rate < 5.0);
    }
}

TEST ("tone", "a turned knob does not click")
{
    // A steady 100 Hz through the linear cabinet and the master: the roughest moment of the turn against the roughest before and after.
    for (const bool master : { false, true })
        for (int index = 0; index < (master ? 1 : 2); ++index)
        {
            const auto p = master ? makeMaster() : makeGuitarCabinet();
            p->prepare (48000, 64);
            p->setParam (index, 0.0f);
            p->reset();
            Buffer y;
            for (int b = 0; b < 1500; ++b)
            {
                if (b == 750) p->setParam (index, 1.0f);
                float l[64], r[64];
                for (int i = 0; i < 64; ++i) l[i] = r[i] = static_cast<float> (0.2 * std::sin (2 * std::numbers::pi * 100 * (b * 64 + i) / 48000));
                Context c;
                c.clean = l;
                p->process (l, r, 64, c);
                y.insert (y.end(), l, l + 64);
            }
            const double calm = std::max (loudestStep (y, 0.5, 0.99), loudestStep (y, 1.5, 1.99)), turn = loudestStep (y, 0.99, 1.2);
            CHECK_NEAR (std::string (master ? "master " : "cabinet ") + std::to_string (index) + ", roughness over calm, dB", std::max (0.0, 20 * std::log10 (turn / calm)), 0, 12);
        }
}

TEST ("tone", "random knobs and wild input: no NaN, no runaway, no allocation")
{
    const DenormalGuard guard;
    for (const int rate : { 44100, 96000, 192000 })
        for (auto& p : everything())
        {
            p->prepare (rate, 512);
            Rng rng (11);
            Buffer l (512), r (512), clean (512);
            float most = 0;
            bool finite = true;
            int allocations = 0;
            {
                const AllocationCounter counter;
                for (int b = 0; b < 1500; ++b)
                {
                    const int n = static_cast<int> (rng.uniform() * 513);
                    const double level = std::pow (10.0, 4 * rng.uniform() - 3); // up to +20 dBFS
                    for (std::size_t i = 0; i < static_cast<std::size_t> (n); ++i)
                    {
                        l[i] = static_cast<float> (level * (2 * rng.uniform() - 1));
                        r[i] = static_cast<float> (level * (2 * rng.uniform() - 1));
                        if (b % 100 == 50 && i == 7) l[i] = std::numeric_limits<float>::quiet_NaN();
                        if (b % 100 == 60 && i == 9) r[i] = std::numeric_limits<float>::infinity();
                        clean[i] = 0.5f * (l[i] + r[i]);
                    }
                    p->setParam (static_cast<int> (rng.uniform() * 8) - 1, b % 200 == 0 ? std::numeric_limits<float>::quiet_NaN() : static_cast<float> (rng.uniform() * 1.2 - 0.1));
                    if (b % 400 == 399) p->reset();
                    Context c;
                    c.sampleRate = rate;
                    c.clean = clean.data();
                    p->process (l.data(), r.data(), n, c);
                    for (std::size_t i = 0; i < static_cast<std::size_t> (n); ++i)
                    {
                        finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]);
                        most = std::max ({ most, std::abs (l[i]), std::abs (r[i]) });
                    }
                }
                allocations = counter.count();
            }
            CHECK (finite);
            CHECK (most < 100.0f);
            CHECK_NEAR ("allocations", allocations, 0, 0);
        }
}
