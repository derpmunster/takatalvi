#include "../core/src/tone/Filters.h"
#include "AllocationCounter.h"
#include "Test.h"
#include "measure/Fft.h"
#include "measure/Measure.h"
#include "pedals_a/Play.h"
#include <tkt/DenormalGuard.h>
#include <tkt/Models.h>
#include <tkt/Rng.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <limits>
#include <map>
#include <numbers>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace tkt;

namespace {

using Buffer = std::vector<float>;
using Chain = std::vector<std::unique_ptr<Processor>>;

template <typename... P>
Chain chainOf (P... p) { Chain c; (c.push_back (std::move (p)), ...); return c; }
/** Every way to be a guitar or a bass: the four amps with the gate and the closed cabinet, and the two bass rigs. */
struct Rig
{
    const char* name;
    bool bass;
    int kind;
    Chain chain() const { return bass ? chainOf (makeBassRig (static_cast<BassRigKind> (kind))) : chainOf (makeGate(), makeGuitarAmp (static_cast<AmpKind> (kind)), makeGuitarCabinet()); }
    /** Where the amp stands in the chain. */
    std::size_t amp() const { return bass ? 0 : 1; }
};
constexpr std::array kRigs { Rig { "industrial", false, 3 }, Rig { "clean", false, 0 }, Rig { "crunch", false, 1 }, Rig { "modern", false, 2 },
                             Rig { "driven bass", true, 1 }, Rig { "clean bass", true, 0 } };
constexpr std::array kAmps { kRigs[0], kRigs[1], kRigs[2], kRigs[3] };

Chain guitarChain() { return kRigs[0].chain(); }
Chain bassChain() { return kRigs[4].chain(); }

/** A made-up cabinet recording: a dull thump and a hiss that dies away, the same sound at every rate. */
Impulse drawnImpulse (double rate, double seconds, bool two = false)
{
    Impulse out;
    out.rate = rate;
    for (std::size_t i = 0; i < static_cast<std::size_t> (std::lround (seconds * rate)); ++i)
    {
        const double t = static_cast<double> (i) / rate;
        double y = 0;
        for (int k = 1; k < 60; ++k) y += std::sin (2 * std::numbers::pi * (97.3 * k + 1.7 * k * k) * t + 0.4 * k * k) * std::exp (-t * (20 + 3.0 * k)) / (1 + 0.02 * k);
        const double soft = std::min (1.0, t / 0.0004);
        out.l.push_back (static_cast<float> (0.1 * soft * y));
        if (two) out.r.push_back (static_cast<float> (0.1 * soft * (y * std::cos (900 * t) + std::sin (3000 * t) * std::exp (-60 * t))));
    }
    return out;
}
Chain everything()
{
    return chainOf (makeGate(), makeGuitarAmp (AmpKind::Industrial), makeGuitarAmp (AmpKind::Clean), makeGuitarAmp (AmpKind::Crunch), makeGuitarAmp (AmpKind::Modern),
                    makeGuitarCabinet(), makeImpulseCabinet (drawnImpulse (48000, 0.2, true)), makeBassRig (BassRigKind::Driven), makeBassRig (BassRigKind::Clean), makeMaster());
}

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
double loud (const Buffer& x)
{
    const measure::Signal one (x);
    return measure::loudness (std::span (&one, 1), 48000).value_or (-200.0);
}
/** The guitar's strings playing a riff of the library. */
const Buffer& written (const char* name)
{
    static std::map<std::string, Buffer> known;
    const auto found = known.find (name);
    if (found != known.end()) return found->second;
    return known[name] = bench::strings (bench::readRiff (std::string (TKT_TEST_DATA "/../../content/riffs/") + name + ".riff"), 48000);
}
/** The bass's strings playing a line of the library. */
Buffer bassLine (const std::string& name)
{
    const auto line = bench::readRiff (TKT_TEST_DATA "/../../content/bass/" + name + ".riff");
    const auto events = scheduleRiff (line, 48000, 0.2f);
    const DenormalGuard guard;
    const auto s = makeBass (BassHand::Pick);
    s->prepare (48000, 1);
    s->setTuning (line.tuning);
    s->reset (1);
    Buffer x (at (line.seconds() + 0.5, 48000));
    std::size_t next = 0;
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        for (; next < events.size() && events[next].time <= static_cast<std::int64_t> (i); ++next)
        {
            if (events[next].isRelease) s->release (events[next].release);
            else s->stroke (events[next].stroke);
        }
        s->process (&x[i], 1);
    }
    return x;
}
/** Distortion under the sound, dB: what is left of it when the sound of the same playing 60 dB quieter is taken away,
    with the gain that fits best in each 30 ms. */
double dirt (const Rig& rig, const Buffer& x, float drive)
{
    const auto through = [&] (float level)
    {
        auto chain = rig.chain();
        if (! rig.bass) chain.erase (chain.begin()); // the gate would shut
        chain[0]->setParam (0, drive);
        auto in = x;
        for (auto& v : in) v *= level;
        return play (chain, in);
    };
    const auto y = through (1), small = through (0.001f);
    double left = 0, all = 0;
    for (std::size_t a = 0; a + 1440 <= y.size(); a += 1440)
    {
        double both = 0, own = 1.0e-30;
        for (auto i = a; i < a + 1440; ++i) { both += static_cast<double> (y[i]) * small[i]; own += static_cast<double> (small[i]) * small[i]; }
        for (auto i = a; i < a + 1440; ++i) { const double d = y[i] - both / own * small[i]; left += d * d; all += static_cast<double> (y[i]) * y[i]; }
    }
    return 10 * std::log10 (left / all);
}
/** The highest sample of what lies over 12 kHz, under the peak of the whole, dB. */
double over12kHz (const Buffer& x)
{
    std::vector<std::complex<double>> f (measure::nextPowerOfTwo (2 * x.size()));
    std::copy (x.begin(), x.end(), f.begin());
    measure::fft (f);
    for (std::size_t k = 0; k < f.size(); ++k)
    {
        const double hz = 48000.0 * static_cast<double> (std::min (k, f.size() - k)) / static_cast<double> (f.size());
        f[k] = std::conj (f[k]) * std::clamp ((hz - 11000) / 1000, 0.0, 1.0);
    }
    measure::fft (f); // of the conjugate: the way back
    double most = 0;
    for (const auto& v : f) most = std::max (most, std::abs (v.real()) / static_cast<double> (f.size()));
    return 20 * std::log10 (most + 1.0e-12) - measure::samplePeakDb (x);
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
        for (const auto& rig : kRigs)
        {
            auto chain = rig.chain();
            chain[rig.amp()]->setParam (0, 1.0f);
            const double hz = measure::aliasTestFrequency (5000, rate);
            Buffer x (static_cast<std::size_t> (rate) / 2 + measure::kAliasLength);
            for (std::size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float> (0.25 * std::sin (2 * std::numbers::pi * hz * static_cast<double> (i) / rate));
            const auto y = play (chain, x, rate);
            const auto a = measure::aliasing (measure::Signal (y).subspan (static_cast<std::size_t> (rate) / 2), rate, hz);
            std::cout << "    " << rig.name << " at " << rate << ": worst " << a.worstDb << ", together " << a.totalDb << " dB\n";
            CHECK (a.toneDb > -40);
            CHECK (a.worstDb < -60);
        }
}

TEST ("tone", "a gap is silent within 50 ms, over a noise floor of -70 dBFS")
{
    for (const auto& rig : kRigs)
    {
        auto chain = rig.chain();
        auto x = riff (48000);
        x.resize (at (2.5, 48000), 0.0f);
        addNoise (x, -70);
        const auto y = play (chain, x);
        const double loud = rms (y, 0, 1.99), gap = rms (y, 2.04, 2.09); // the last stroke ends at 1.99
        std::cout << "    " << rig.name << ": riff " << loud << " dBFS, gap " << gap - loud << " dB under it\n";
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
    for (const auto& rig : kAmps)
    {
        auto chain = rig.chain();
        Buffer x (at (1.0, 48000), 0.0f);
        strike (x, 0, 1, 48000, 1);
        const auto y = play (chain, x);
        const auto before = measure::pitch (measure::Signal (x).subspan (4800, 28800), 48000), after = measure::pitch (measure::Signal (y).subspan (4800, 28800), 48000);
        CHECK (before.has_value());
        CHECK (after.has_value());
        if (before && after) CHECK_NEAR (std::string (rig.name) + ", cents from the string's own", measure::cents (*after, *before), 0, 10);
    }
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

    for (const auto& rig : { kRigs[4], kRigs[5] })
    {
        auto chain = rig.chain();
        Buffer x (at (3.0, 48000));
        for (std::size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float> (0.25 * std::sin (2 * std::numbers::pi * 40 * static_cast<double> (i) / 48000));
        const auto y = play (chain, x);
        const auto part = [&] (double hz)
        {
            double re = 0, im = 0;
            for (std::size_t i = 48000; i < 144000; ++i) { const double w = 2 * std::numbers::pi * hz * static_cast<double> (i) / 48000; re += y[i] * std::cos (w); im += y[i] * std::sin (w); }
            return std::hypot (re, im);
        };
        CHECK_NEAR (std::string (rig.name) + ", distortion under 130 Hz, %", 100 * std::hypot (part (80), part (120)) / part (40), 0, 2);
    }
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
    for (const auto& rig : kRigs)
    {
        const auto whole = [&] { auto c = rig.chain(); c.push_back (makeMaster()); return c; };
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

TEST ("rates", "level and tone are the same at every rate")
{
    std::vector<std::pair<Rig, bool>> cases;
    for (const auto& rig : kRigs)
    {
        // Strokes that start hard are not the same sound at every rate over 6 kHz. What is driven covers that up,
        // and the clean rigs show it, so they only get strokes that start softly.
        if (rig.kind != static_cast<int> (AmpKind::Clean)) cases.push_back ({ rig, false });
        cases.push_back ({ rig, true });
    }
    for (const auto& [rig, soft] : cases)
    {
        std::vector<measure::Band> reference;
        for (const int rate : { 48000, 44100, 88200, 96000, 192000 })
        {
            auto chain = rig.chain();
            const auto y = play (chain, soft ? bench::drawnRiff (rate) : riff (rate), rate);
            const auto bands = measure::thirdOctaves (y, rate);
            if (reference.empty()) { reference = bands; continue; }
            double worst = 0;
            for (std::size_t i = 0; i < std::min (bands.size(), reference.size()); ++i)
                if (reference[i].hz > 35 && reference[i].hz < 9000) worst = std::max (worst, std::abs (bands[i].db - reference[i].db));
            CHECK_NEAR (std::string (rig.name) + (soft ? ", soft starts" : "") + " at " + std::to_string (rate) + ", worst third octave, dB", worst, 0, 0.5);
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

        int first = -1;
        for (const auto& rig : kRigs)
        {
            int samples = 0;
            for (auto& p : rig.chain()) { p->prepare (rate, 128); samples += p->latencySamples(); }
            if (first < 0) first = samples;
            CHECK (samples == first);
        }
        const auto own = makeImpulseCabinet (drawnImpulse (44100, 0.05));
        own->prepare (rate, 128);
        CHECK (own->latencySamples() == 0);
        chain[0]->prepare (rate, 128);
        CHECK (1000.0 * (first + chain[0]->latencySamples()) / rate < 5.0);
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

TEST ("tone", "no knob of an amp, a bass rig or the cabinet clicks")
{
    // As above, but every knob goes both ways, and what is driven may be as rough as it is before or after.
    struct Case { std::string name; std::unique_ptr<Processor> (*make)(); int knobs; };
    const std::array cases { Case { "clean", [] { return makeGuitarAmp (AmpKind::Clean); }, 6 }, Case { "crunch", [] { return makeGuitarAmp (AmpKind::Crunch); }, 6 },
                             Case { "modern", [] { return makeGuitarAmp (AmpKind::Modern); }, 6 }, Case { "clean bass", [] { return makeBassRig (BassRigKind::Clean); }, 4 },
                             Case { "cabinet", [] { return makeGuitarCabinet(); }, 3 } };
    for (const auto& c : cases)
    {
        double worst = -200;
        int which = 0;
        for (int k = 0; k < c.knobs; ++k)
            for (const float to : { 0.0f, 0.5f, 1.0f })
            {
                Chain chain;
                chain.push_back (c.make());
                chain.push_back (makeGuitarCabinet()); // nothing is heard without one
                for (auto& p : chain) p->prepare (48000, 64);
                chain[0]->setParam (k, to == 0.0f ? 1.0f : 0.0f);
                for (auto& p : chain) p->reset();
                Buffer y;
                for (int b = 0; b < 1500; ++b)
                {
                    if (b == 750) chain[0]->setParam (k, to);
                    float l[64], r[64], clean[64];
                    for (int i = 0; i < 64; ++i) l[i] = r[i] = clean[i] = static_cast<float> (0.05 * std::sin (2 * std::numbers::pi * 110 * (b * 64 + i) / 48000));
                    Context context;
                    context.clean = clean;
                    for (auto& p : chain) p->process (l, r, 64, context);
                    y.insert (y.end(), l, l + 64);
                }
                const double calm = std::max (loudestStep (y, 0.5, 0.99), loudestStep (y, 1.5, 1.99)), turn = 20 * std::log10 (loudestStep (y, 0.99, 1.3) / calm);
                if (turn > worst) { worst = turn; which = k; }
            }
        CHECK_NEAR (c.name + ", worst turn (knob " + std::to_string (which) + "), roughness over calm, dB", std::max (0.0, worst), 0, 9);
    }
}

TEST ("tone", "another cabinet model while the riff plays does not click")
{
    const auto& x = written ("murtuma");
    auto amp = chainOf (makeGate(), makeGuitarAmp (AmpKind::Industrial));
    const auto in = play (amp, x);
    const auto change = [&] (bool moves)
    {
        auto cabinet = makeGuitarCabinet();
        cabinet->prepare (48000, 480);
        bench::Sound s { in, in };
        bench::through (*cabinet, s, in, 48000, [] { return 480; }, [&] (std::size_t i) { if (moves && i % 4320 == 0) cabinet->setParam (2, 0.25f * static_cast<float> (i / 4320 % 5)); });
        return s.l;
    };
    const auto still = change (false), moved = change (true);
    CHECK (still != moved);
    double after = 0, otherwise = 0;
    for (const auto& click : measure::clicks (moved, 48000)) (std::fmod (click.seconds, 0.09) < 0.03 ? after : otherwise) += 1;
    std::cout << "    " << after << " marks in the 30 ms after a change, " << otherwise / 2 << " in other 30 ms, " << measure::clicks (still, 48000).size() << " in all without one\n";
    CHECK (after <= 2 + 1.5 * otherwise / 2);
    std::cout << "    the highest over 12 kHz, under the peak: " << over12kHz (still) << " dB, with changes " << over12kHz (moved) << " dB\n";
    CHECK (over12kHz (moved) < -40);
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

//==============================================================================
// The kinds of amps, rigs and cabinets

TEST ("tone", "the four amps are as loud as each other")
{
    const auto compare = [] (const std::string& name, const Buffer& x)
    {
        double least = 100, most = -100;
        std::cout << "    " << name << ":";
        for (const auto& rig : kAmps)
        {
            auto chain = rig.chain();
            const double l = loud (play (chain, x));
            std::cout << "  " << rig.name << " " << l;
            least = std::min (least, l);
            most = std::max (most, l);
        }
        std::cout << " LUFS\n";
        CHECK_NEAR (name + ", loudest over quietest, dB", most - least, 0, 1.5);
    };
    for (const char* name : { "murtuma", "kiskot", "routanousu" }) compare (name, written (name));
}

TEST ("tone", "the clean amp is clean up to the middle and warms up above it")
{
    const auto x = bench::strings ({ { 0.0, 0, 0, 0.0f, 1.0f } }, 1.5, 48000); // the lowest string, open, full force
    const double middle = dirt (kRigs[1], x, 0.5f), full = dirt (kRigs[1], x, 1.0f);
    std::cout << "    string peak " << measure::samplePeakDb (x) << " dBFS; distortion at drive 0, 0.5, 0.6, 0.7, 1: " << dirt (kRigs[1], x, 0) << ", " << middle << ", "
              << dirt (kRigs[1], x, 0.6f) << ", " << dirt (kRigs[1], x, 0.7f) << ", " << full << " dB\n";
    CHECK (middle < -30);
    CHECK (full > -20);
}

TEST ("tone", "the crunch amp follows the hand")
{
    const auto playing = [] (float force)
    {
        std::vector<bench::Note> notes;
        for (int k = 0; k < 6; ++k)
            for (int s = 0; s < 3; ++s) notes.push_back ({ 0.25 * k + 0.0015 * s, 3 + s, k + (s > 0 ? 2 : 0), 0, force, 0.25 * k + 0.23 });
        return bench::strings (notes, 1.6, 48000);
    };
    const auto hard = playing (0.95f), soft = playing (0.1f);
    std::cout << "    strokes at " << rms (hard, 0, 1.5) << " and " << rms (soft, 0, 1.5) << " dBFS\n";
    for (const auto& rig : { kRigs[2], kRigs[3] })
        for (const float drive : { 0.3f, 0.6f, 0.7f }) std::cout << "    " << rig.name << " at " << drive << ": distortion of hard strokes " << dirt (rig, hard, drive) << ", soft ones " << dirt (rig, soft, drive) << " dB\n";
    CHECK (dirt (kRigs[2], hard, 0.7f) > -3);
    CHECK (dirt (kRigs[2], soft, 0.6f) < dirt (kRigs[2], hard, 0.6f) - 6);
    CHECK (dirt (kRigs[2], soft, 0.3f) < -20);
}

TEST ("tone", "a low power chord is clearer through the modern amp than through the industrial one")
{
    // C#1 and G#1 have a common grid of 17.3 Hz. Their own partials lie on every second and every third line of it, and
    // what the clipping makes of the two together lies on the rest.
    constexpr double grid = 17.316;
    Buffer x (at (3.0, 48000));
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const double t = static_cast<double> (i) / 48000;
        double y = 0;
        for (const int part : { 2, 3 })
            for (int k = 1; k * part * grid < 6000; ++k) y += std::sin (2 * std::numbers::pi * grid * part * k * t + 0.7 * k * k) / (1 + 0.02 * k * k) * std::exp (-t * (0.4 + 0.002 * k * k));
        x[i] = static_cast<float> (0.1 * std::min (1.0, t / 0.001) * y);
    }
    const auto clarity = [&] (const Rig& rig, double from, double to)
    {
        auto chain = rig.chain();
        const auto y = play (chain, x);
        std::vector<std::complex<double>> f (1u << 17);
        for (std::size_t i = 0; i < 96000; ++i) f[i] = y[14400 + i] * (0.5 - 0.5 * std::cos (2 * std::numbers::pi * static_cast<double> (i) / 96000));
        measure::fft (f);
        double own = 0, between = 0;
        for (int k = static_cast<int> (std::ceil (from / grid)); k * grid < to; ++k)
            for (auto i = static_cast<std::size_t> ((k * grid - 3) * 131072 / 48000); i < static_cast<std::size_t> ((k * grid + 3) * 131072 / 48000); ++i) (k % 2 == 0 || k % 3 == 0 ? own : between) += std::norm (f[i]);
        return 10 * std::log10 (own / between);
    };
    for (const auto& [from, to, more] : { std::tuple { 300.0, 600.0, 4.0 }, { 600.0, 1200.0, 3.0 }, { 1200.0, 2500.0, 0.0 } })
    {
        const double industrial = clarity (kRigs[0], from, to), modern = clarity (kRigs[3], from, to);
        std::cout << "    " << from << " to " << to << " Hz, the strings over what lies between them: industrial " << industrial << ", clean " << clarity (kRigs[1], from, to)
                  << ", crunch " << clarity (kRigs[2], from, to) << ", modern " << modern << " dB\n";
        CHECK (modern > industrial + more);
    }
}

TEST ("tone", "no amp ticks on hard strokes")
{
    for (const auto& rig : kRigs)
    {
        auto chain = rig.chain();
        const double ticks = over12kHz (play (chain, written ("murtuma")));
        std::cout << "    " << rig.name << ": the highest over 12 kHz " << ticks << " dB under the peak\n";
        CHECK (ticks < -40);
    }
}

TEST ("tone", "the clean bass rig is as loud as the driven one, and its upper part is clean")
{
    std::array<double, 2> level {}, distortion {};
    for (const char* name : { "murtuma", "kiskot", "routanousu" })
    {
        const auto x = bassLine (name);
        for (std::size_t k = 0; k < 2; ++k)
        {
            auto chain = kRigs[4 + k].chain();
            level[k] = loud (play (chain, x));
        }
        CHECK_NEAR (std::string (name) + ", clean over driven, dB", level[1] - level[0], 0, 1.5);
    }
    for (std::size_t k = 0; k < 2; ++k)
    {
        auto chain = kRigs[4 + k].chain();
        Buffer tone (at (1.0, 48000));
        for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = static_cast<float> (0.1 * std::sin (2 * std::numbers::pi * 400 * static_cast<double> (i) / 48000));
        const auto y = play (chain, tone);
        const auto part = [&] (double hz)
        {
            std::complex<double> sum;
            for (std::size_t i = 24000; i < 48000; ++i) sum += static_cast<double> (y[i]) * std::polar (1.0, -2 * std::numbers::pi * hz * static_cast<double> (i) / 48000);
            return std::abs (sum);
        };
        distortion[k] = 100 * std::hypot (part (800), part (1200), part (2000)) / part (400);
    }
    std::cout << "    harmonics of 400 Hz at -20 dBFS: driven " << distortion[0] << " %, clean " << distortion[1] << " %\n";
    CHECK (distortion[0] > 20);
    CHECK (distortion[1] < 5);
}

TEST ("tone", "the cabinets differ in sound and not in loudness, and the first is the one there always was")
{
    auto amp = chainOf (makeGate(), makeGuitarAmp (AmpKind::Industrial));
    const auto in = play (amp, written ("murtuma"));
    const auto through = [&] (float model)
    {
        auto c = chainOf (makeGuitarCabinet());
        if (model >= 0) c[0]->setParam (2, model);
        return play (c, in);
    };
    const auto closed = through (0), open = through (0.25f), small = through (0.5f), old = through (0.75f), fifteens = through (1);
    CHECK (through (-1) == closed);
    CHECK_NEAR ("open over closed, dB", loud (open) - loud (closed), 0, 2);
    CHECK_NEAR ("small over closed, dB", loud (small) - loud (closed), 0, 2);
    CHECK_NEAR ("old over closed, dB", loud (old) - loud (closed), 0, 2);
    CHECK_NEAR ("fifteens over closed, dB", loud (fifteens) - loud (closed), 0, 2);
    const auto under100 = [] (const Buffer& x) { return measure::levelBelow (x, 48000, 100) - measure::rmsDb (x); };
    std::cout << "    under 100 Hz: closed " << under100 (closed) << ", open " << under100 (open) << ", small " << under100 (small) << " dB\n";
    CHECK (under100 (open) < under100 (closed) - 2);
    CHECK (under100 (small) < under100 (open) - 6);
    // The two soft ones are rounder at the top, and the large one goes deeper.
    const auto over = [] (const Buffer& x, double hz) { return 10 * std::log10 (std::pow (10.0, measure::rmsDb (x) / 10) - std::pow (10.0, measure::levelBelow (x, 48000, hz) / 10)) - measure::rmsDb (x); };
    const auto top = [&] (const Buffer& x) { return over (x, 1500); };
    std::cout << "    over 1500 Hz: closed " << top (closed) << ", old " << top (old) << ", fifteens " << top (fifteens) << " dB; over 3000 Hz: " << over (closed, 3000) << ", " << over (old, 3000) << ", " << over (fifteens, 3000) << " dB; under 100 Hz: fifteens " << under100 (fifteens) << " dB\n";
    CHECK (top (old) < top (closed) - 1 && top (fifteens) < top (old));
}

TEST ("tone", "an impulse cabinet gives what a plain convolution gives, at every block size")
{
    const auto x = riff (48000, 3);
    for (const double seconds : { 0.001, 0.0027, 0.02, 0.085, 0.19 })
        for (const bool two : { false, true })
        {
            const auto impulse = drawnImpulse (48000, seconds, two);
            Buffer r = x;
            for (std::size_t i = 0; i < r.size(); ++i) r[i] = 0.6f * x[i] + 0.05f * static_cast<float> (i % 7 == 0);
            std::array<Buffer, 2> reference;
            double worst = -300, gain = 0;
            for (const int block : { 128, 1, 16, 333, 2048 })
            {
                auto p = makeImpulseCabinet (impulse);
                p->prepare (48000, 2048);
                p->reset();
                CHECK (p->latencySamples() == 0);
                bench::Sound s { x, r };
                bench::through (*p, s, x, 48000, block);
                if (! reference[0].empty()) { CHECK (s.l == reference[0] && s.r == reference[1]); continue; }
                reference = { s.l, s.r };
                // The plain one starts where the impulse does: at its first sample over -50 dB.
                double top = 0;
                for (const auto* side : { &impulse.l, &impulse.r }) for (const float v : *side) top = std::max (top, std::abs (static_cast<double> (v)));
                std::size_t first = 0;
                while (std::abs (impulse.l[first]) < 0.00316 * top && (! two || std::abs (impulse.r[first]) < 0.00316 * top)) ++first;
                for (std::size_t side = 0; side < 2; ++side)
                {
                    const auto& in = side == 0 ? x : r;
                    const auto& h = side == 1 && two ? impulse.r : impulse.l;
                    std::vector<std::complex<double>> a (measure::nextPowerOfTwo (in.size() + h.size())), b (a.size());
                    std::copy (in.begin(), in.end(), a.begin());
                    std::copy (h.begin() + static_cast<std::ptrdiff_t> (first), h.end(), b.begin());
                    measure::fft (a);
                    measure::fft (b);
                    for (std::size_t k = 0; k < a.size(); ++k) a[k] *= b[k] / static_cast<double> (a.size());
                    measure::fft (a, true);
                    const auto& y = side == 0 ? s.l : s.r;
                    double both = 0, own = 0, error = 0, all = 0;
                    for (std::size_t i = 0; i < y.size(); ++i) { both += y[i] * a[i].real(); own += a[i].real() * a[i].real(); }
                    if (side == 0) gain = both / own; // the loudness match, the same for both sides
                    for (std::size_t i = 0; i < y.size(); ++i) { const double d = y[i] - gain * a[i].real(); error += d * d; all += static_cast<double> (y[i]) * y[i]; }
                    worst = std::max (worst, 10 * std::log10 (error / all));
                }
            }
            std::cout << "    " << 1000 * seconds << " ms, " << (two ? "two channels" : "one channel") << ": error " << worst << " dB\n";
            CHECK (worst < -90);
        }
}

TEST ("rates", "an impulse cabinet sounds the same at every rate, from a recording at any rate")
{
    std::vector<measure::Band> reference;
    for (const double from : { 48000.0, 44100.0, 96000.0 })
        for (const int rate : { 48000, 44100, 88200, 96000, 192000 })
        {
            auto chain = chainOf (makeGate(), makeGuitarAmp (AmpKind::Industrial), makeImpulseCabinet (drawnImpulse (from, 0.15)));
            const auto bands = measure::thirdOctaves (play (chain, bench::drawnRiff (rate), rate), rate);
            if (reference.empty()) { reference = bands; continue; }
            double worst = 0;
            for (std::size_t i = 0; i < std::min (bands.size(), reference.size()); ++i)
                if (reference[i].hz > 35 && reference[i].hz < 9000) worst = std::max (worst, std::abs (bands[i].db - reference[i].db));
            CHECK_NEAR ("recorded at " + std::to_string (static_cast<int> (from)) + ", played at " + std::to_string (rate) + ", worst third octave, dB", worst, 0, 0.5);
        }
}

TEST ("tone", "an impulse cabinet is as loud as the modelled one")
{
    // The five modelled cabinets with the microphone here and there, recorded, and each at another level.
    auto amp = chainOf (makeGate(), makeGuitarAmp (AmpKind::Industrial));
    const auto in = play (amp, written ("murtuma"));
    auto closed = chainOf (makeGuitarCabinet());
    const double wanted = loud (play (closed, in));
    float level = 0.001f;
    for (const auto& [model, edge, far] : { std::tuple { 0.0f, 0.3f, 0.25f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, { 0.25f, 0.3f, 0.25f }, { 0.25f, 0.8f, 0.8f }, { 0.5f, 0.3f, 0.25f }, { 0.75f, 0.3f, 0.25f }, { 1.0f, 0.3f, 0.25f } })
    {
        auto recorded = chainOf (makeGuitarCabinet());
        recorded[0]->setParam (0, edge);
        recorded[0]->setParam (1, far);
        recorded[0]->setParam (2, model);
        Buffer tick (9000, 0.0f);
        tick[100] = level;
        auto own = chainOf (makeImpulseCabinet ({ 48000, play (recorded, tick), {} }));
        CHECK_NEAR ("model " + std::to_string (model) + ", place " + std::to_string (edge) + ", distance " + std::to_string (far) + ", dB", loud (play (own, in)) - wanted, 0, 1);
        level *= 7;
    }
}

TEST ("tone", "an impulse cabinet takes anything: nothing, silence, waiting, NaN, huge values and any rate")
{
    const auto x = riff (48000);
    const auto through = [&] (const Impulse& i) { auto c = chainOf (makeImpulseCabinet (i)); return play (c, x); };
    CHECK (through ({}) == x);
    CHECK (through ({ 48000, Buffer (500, 0.0f), Buffer (500, 0.0f) }) == x);
    constexpr float nan = std::numeric_limits<float>::quiet_NaN(), endless = std::numeric_limits<float>::infinity();
    CHECK (through ({ 48000, { nan, endless, 0.0f, 1.0e30f }, {} }) == x);

    // What waits in front is cut, and broken samples count as silence.
    const auto good = drawnImpulse (48000, 0.05);
    const auto reference = through (good);
    Impulse late = good, broken = good;
    late.l.insert (late.l.begin(), 3000, 0.0f);
    broken.l.insert (broken.l.begin(), { nan, 0.0f, -endless, 3.0e38f });
    CHECK (through (late) == reference);
    CHECK (through (broken) == reference);
    // One channel is one channel, wherever it stands.
    CHECK (through ({ 48000, {}, good.l }) == reference);

    // Longer than 200 ms is cut off softly, and an impossible rate is taken for 48 kHz.
    auto endlessOne = drawnImpulse (48000, 0.6);
    for (std::size_t i = 0; i < endlessOne.l.size(); ++i) endlessOne.l[i] += 0.02f * std::sin (0.05f * static_cast<float> (i));
    Buffer tick (48000, 0.0f);
    tick[0] = 1;
    auto c = chainOf (makeImpulseCabinet (endlessOne));
    const auto y = play (c, tick);
    CHECK (measure::samplePeakDb (measure::Signal (y).subspan (0, 8000)) > -40);
    CHECK (measure::samplePeakDb (measure::Signal (y).subspan (9700)) < -150);
    for (const double rate : { 0.0, -5.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity() }) CHECK (through ({ rate, good.l, {} }) == reference);
    for (const double rate : { 8000.0, 22050.0, 384000.0 }) CHECK (std::isfinite (loud (through ({ rate, good.l, {} }))));
}

TEST ("tone", "no block of an impulse cabinet is much dearer than another, and no amp dearer than the industrial one")
{
    using Clock = std::chrono::steady_clock;
    const DenormalGuard guard;
    // Every block is timed in several rounds and its quickest counts, so that other programs don't.
    const auto times = [] (Processor& p, int block, int blocks)
    {
        std::vector<double> best (static_cast<std::size_t> (blocks), 1.0);
        Buffer l (static_cast<std::size_t> (block)), r = l;
        for (int round = 0; round < 7; ++round)
        {
            Rng rng (2);
            p.reset();
            for (auto& b : best)
            {
                for (std::size_t i = 0; i < l.size(); ++i) l[i] = r[i] = 0.2f * (rng.uniform() - 0.5f);
                const auto clean = l;
                Context c;
                c.clean = clean.data();
                const auto start = Clock::now();
                p.process (l.data(), r.data(), block, c);
                b = std::min (b, std::chrono::duration<double> (Clock::now() - start).count());
            }
        }
        std::sort (best.begin(), best.end());
        return best;
    };
    for (const int block : { 16, 64, 512 })
    {
        const auto p = makeImpulseCabinet (drawnImpulse (48000, 0.2, true));
        p->prepare (48000, block);
        const auto t = times (*p, block, 24576 / block);
        const double real = 100.0 * 48000 / block, middle = t[t.size() / 2];
        std::cout << "    200 ms in blocks of " << block << ": " << real * middle << " % of real time, the dearest " << real * t.back() << " %\n";
        CHECK (t.back() < 3 * middle);
    }
    double industrial = 0;
    for (const auto& rig : kRigs)
    {
        const auto chain = rig.chain();
        auto& p = *chain[rig.amp()];
        p.prepare (48000, 128);
        const auto t = times (p, 128, 100);
        const double cost = 100.0 * 48000 / 128 * t[t.size() / 2];
        if (industrial <= 0) industrial = cost;
        std::cout << "    " << rig.name << ": " << cost << " % of real time\n";
        CHECK (cost < 1.2 * industrial);
    }
}
