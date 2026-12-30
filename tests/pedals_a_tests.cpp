// Routa, Paine, Isku, Pakkanen, Ahjo, Halla and Railo, on the real strings and with the real amp.
// How they sound in numbers is in tools/pedals_a/proof.py; what has to stay true is here.
#include "AllocationCounter.h"
#include "Test.h"
#include "measure/Fft.h"
#include "measure/Measure.h"
#include "pedals_a/Play.h"
#include <array>
#include <complex>
#include <ctime>
#include <limits>
#include <numbers>
#include <tuple>

using namespace tkt;
using namespace tkt::bench;

namespace {

constexpr std::array kMine { PedalType::Routa, PedalType::Paine, PedalType::Isku, PedalType::Pakkanen, PedalType::Ahjo, PedalType::Halla, PedalType::Railo };

struct Case { PedalType type; int mode; };
std::vector<Case> cases()
{
    std::vector<Case> all;
    for (const auto t : kMine) for (int m = 0; m < std::max (1, pedalInfo (t).numModes); ++m) all.push_back ({ t, m });
    return all;
}
std::string nameOf (const Case& c)
{
    const auto& info = pedalInfo (c.type);
    return std::string (info.name) + (info.numModes > 0 ? " (" + std::string (info.modes[static_cast<std::size_t> (c.mode)]) + ")" : "");
}
Knobs with (const Case& c, Knobs more = {})
{
    const auto& info = pedalInfo (c.type);
    if (info.numModes > 0) more.push_back ({ info.numKnobs, static_cast<float> (c.mode) / static_cast<float> (info.numModes - 1) });
    return more;
}
int knobOf (PedalType t, std::string_view id)
{
    const auto& info = pedalInfo (t);
    for (int k = 0; k < info.numKnobs; ++k) if (info.knobs[static_cast<std::size_t> (k)].id == id) return k;
    throw std::runtime_error ("no knob " + std::string (id));
}

const Riff& murtuma() { static const Riff r = readRiff (TKT_TEST_DATA "/../../content/riffs/murtuma.riff"); return r; }
const Buffer& guitar() { static const Buffer x = strings (murtuma(), 48000); return x; }
const Sound& behindTheAmp() { static const Sound s = rig ({ guitar(), guitar() }, guitar(), 48000); return s; }

measure::Signal part (const Buffer& x, double from, double to, double rate = 48000) { return measure::Signal (x).subspan (at (from, rate), at (to - from, rate)); }
double rms (const Buffer& x) { return measure::rmsDb (x); }
double rms (const Buffer& x, double from, double to) { return measure::rmsDb (part (x, from, to)); }

Buffer sine (double hz, double level, double seconds, double rate = 48000)
{
    Buffer x (at (seconds, rate));
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float> (level * std::sin (2 * std::numbers::pi * hz * static_cast<double> (i) / rate));
    return x;
}
/** Level in third octaves from 31.5 Hz up to 9 kHz, of the whole sound as one piece and between the same edges at every rate. */
std::vector<double> thirds (const Buffer& x, double rate)
{
    std::vector<std::complex<double>> f (measure::nextPowerOfTwo (2 * x.size()));
    std::copy (x.begin(), x.end(), f.begin());
    measure::fft (f);
    std::vector<double> sum (f.size() / 2 + 1, 0.0), out;
    for (std::size_t k = 1; k < sum.size(); ++k) sum[k] = sum[k - 1] + std::norm (f[k - 1]);
    const auto upTo = [&] (double hz)
    {
        const double k = hz * static_cast<double> (f.size()) / rate, whole = std::floor (k);
        const auto i = static_cast<std::size_t> (whole);
        return sum[i] + (k - whole) * (sum[i + 1] - sum[i]);
    };
    for (double hz = 31.5; hz < 9000; hz *= std::cbrt (2.0))
        out.push_back (10 * std::log10 ((upTo (hz * std::pow (2.0, 1.0 / 6)) - upTo (hz * std::pow (2.0, -1.0 / 6))) / (rate * static_cast<double> (f.size())) + 1.0e-30));
    return out;
}
/** The largest second difference: how rough the wave is. */
double roughness (const Buffer& x, double from, double to)
{
    double most = 0;
    for (auto i = at (from, 48000); i < at (to, 48000); ++i) most = std::max (most, std::abs (static_cast<double> (x[i]) - 2.0 * x[i - 1] + x[i - 2]));
    return most;
}

} // namespace

//==============================================================================
// What every pedal has to do

TEST ("pedals_a", "at its default a pedal is as loud as what goes in, before and after the amp")
{
    for (const auto& c : cases())
        for (const bool after : { false, true })
        {
            const auto in = after ? behindTheAmp() : Sound { guitar(), guitar() };
            CHECK_NEAR (nameOf (c) + (after ? ", after the cabinet" : ", before the amp"), rms (pedal (c.type, with (c), in, guitar(), 48000).l) - rms (in.l), 0, 1);
        }
}

TEST ("pedals_a", "no latency, and the output does not depend on the blocks")
{
    const auto x = strings (murtuma(), 48000);
    const Buffer clean (x.begin() + 48000, x.begin() + 48000 + 20 * 2048);
    Buffer right = clean;
    for (std::size_t i = 0; i < right.size(); ++i) right[i] = 0.7f * clean[i] + 0.01f * static_cast<float> (i % 5);
    for (const auto& c : cases())
    {
        const auto play = [&] (int block, bool turn)
        {
            auto p = ready (c.type, with (c), 48000);
            CHECK (p->latencySamples() == 0);
            Sound s { clean, right };
            Rng rng (4);
            through (*p, s, clean, 48000, [&] { return block > 0 ? block : 1 + static_cast<int> (rng.uniform() * 700); }, [&] (std::size_t i)
            {
                if (turn && i % 4096 == 0) // where all of these blocks meet
                    for (int k = 0; k <= pedalInfo (c.type).numKnobs; ++k) p->setParam (k, static_cast<float> ((i / 4096 + 3 * static_cast<std::size_t> (k)) % 7) / 6.0f);
            });
            return s;
        };
        const auto one = play (128, false), turned = play (1, true);
        CHECK (one.l != one.r);
        CHECK (turned.l != one.l);
        for (const int block : { 1, 16, 2048, 0 }) { const auto s = play (block, false); CHECK (s.l == one.l && s.r == one.r); }
        for (const int block : { 16, 128, 2048 }) { const auto s = play (block, true); CHECK (s.l == turned.l && s.r == turned.r); }
    }
}

TEST ("pedals_a", "the same sound at every rate")
{
    for (const auto& c : cases())
        for (const bool up : { false, true })
        {
            if (up && c.type != PedalType::Railo) continue; // Railo's octave above is off by default
            std::vector<double> reference;
            double worst = 0;
            for (const int rate : { 48000, 44100, 88200, 96000, 192000 })
            {
                const auto x = drawnRiff (rate);
                const auto bands = thirds (pedal (c.type, with (c, up ? Knobs { { knobOf (c.type, "up"), 0.6f } } : Knobs {}), { x, x }, x, rate).l, rate);
                if (reference.empty()) { reference = bands; continue; }
                for (std::size_t i = 0; i < bands.size(); ++i)
                    if (std::abs (bands[i] - reference[i]) > std::abs (worst)) worst = bands[i] - reference[i];
            }
            CHECK_NEAR (nameOf (c) + (up ? " with the octave above" : "") + ", worst third octave at 44.1 to 192 kHz, dB", worst, 0, 0.5);
        }
}

TEST ("pedals_a", "no click when a knob or the mode moves")
{
    // On the riff, with the click detector. A driven wave has corners of its own that it marks, so what counts is
    // whether the marks gather in the 30 ms after a knob has jumped. That happens every 90 ms.
    for (const auto& c : cases())
    {
        const auto& info = pedalInfo (c.type);
        auto p = ready (c.type, with (c), 48000);
        Rng rng (8);
        Sound s { guitar(), guitar() };
        through (*p, s, guitar(), 48000, [] { return 480; }, [&] (std::size_t i)
        {
            if (i % 4320 == 0) p->setParam (static_cast<int> (rng.uniform() * static_cast<float> (info.numKnobs + 1)), rng.uniform() < 0.4f ? std::round (rng.uniform()) : rng.uniform());
        });
        double after = 0, otherwise = 0;
        for (const auto& click : measure::clicks (s.l, 48000)) (std::fmod (click.seconds, 0.09) < 0.03 ? after : otherwise) += 1;
        std::cout << "    " << nameOf (c) << ": " << after << " marks in the 30 ms after a move, " << otherwise / 2 << " in other 30 ms\n";
        CHECK (after <= 2 + 1.5 * otherwise / 2);
    }
    // On a steady tone, where the smallest break stands out: the roughest moment of the turn over the roughest before and after.
    const auto x = sine (110, 0.05, 3);
    for (const auto t : kMine)
    {
        const auto& info = pedalInfo (t);
        double worst = -200;
        std::string where;
        for (int k = 0; k < info.numKnobs + (info.numModes > 0 ? 1 : 0); ++k)
            for (const bool up : { false, true })
            {
                auto p = ready (t, { { k, up ? 0.0f : 1.0f } }, 48000);
                Sound s { x, x };
                through (*p, s, x, 48000, [] { return 480; }, [&] (std::size_t i) { if (i == 72000) p->setParam (k, up ? 1.0f : 0.0f); });
                const double calm = std::max (roughness (s.l, 1.2, 1.49), roughness (s.l, 2.5, 2.99)), turn = 20 * std::log10 (roughness (s.l, 1.49, 1.8) / std::max (calm, 1.0e-7));
                if (turn > worst) { worst = turn; where = k < info.numKnobs ? std::string (info.knobs[static_cast<std::size_t> (k)].name) : "mode"; }
            }
        CHECK_NEAR (std::string (info.name) + ", worst turn (" + where + "), roughness over calm, dB", std::max (0.0, worst), 0, 9);
    }
}

TEST ("pedals_a", "random knobs and wild input: no NaN, no runaway, no stuck level, no allocation")
{
    const DenormalGuard guard;
    for (const int rate : { 44100, 96000, 192000 })
        for (const auto t : kMine)
        {
            auto p = ready (t, {}, rate, 512);
            Rng rng (11);
            Buffer l (512), r (512), clean (512);
            float most = 0, left = 0;
            bool finite = true;
            int allocations = 0;
            const auto play = [&] (std::size_t n)
            {
                Context c;
                c.sampleRate = rate;
                c.clean = clean.data();
                p->process (l.data(), r.data(), static_cast<int> (n), c);
                for (std::size_t i = 0; i < n; ++i)
                {
                    finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]);
                    most = std::max ({ most, std::abs (l[i]), std::abs (r[i]) });
                }
            };
            {
                const AllocationCounter counter;
                for (int b = 0; b < 1500; ++b)
                {
                    const auto n = static_cast<std::size_t> (rng.uniform() * 513);
                    const double level = std::pow (10.0, 4 * rng.uniform() - 3); // up to +20 dBFS
                    const int kind = static_cast<int> (rng.uniform() * 4);
                    for (std::size_t i = 0; i < n; ++i)
                    {
                        l[i] = static_cast<float> (level * (kind == 0 ? 1 : kind == 1 ? (i / 40 % 2 ? 1 : -1) : 2 * rng.uniform() - 1));
                        r[i] = kind == 2 ? 0.0f : static_cast<float> (level * (2 * rng.uniform() - 1));
                        if (b % 100 == 50 && i == 7) l[i] = std::numeric_limits<float>::quiet_NaN();
                        if (b % 100 == 60 && i == 9) r[i] = std::numeric_limits<float>::infinity();
                        clean[i] = b % 100 == 70 ? std::numeric_limits<float>::quiet_NaN() : 0.5f * (l[i] + r[i]);
                    }
                    p->setParam (static_cast<int> (rng.uniform() * 9) - 1, b % 200 == 0 ? std::numeric_limits<float>::quiet_NaN() : static_cast<float> (rng.uniform() * 1.2 - 0.1));
                    if (b % 400 == 399) p->reset();
                    play (n);
                }
                // Then the input stops. Two seconds later nothing may be left.
                for (int b = 0; b < 2 * rate / 512; ++b)
                {
                    std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f); std::fill (clean.begin(), clean.end(), 0.0f);
                    play (512);
                }
                for (std::size_t i = 0; i < 512; ++i) left = std::max ({ left, std::abs (l[i]), std::abs (r[i]) });
                allocations = counter.count();
            }
            CHECK (finite);
            CHECK (most <= 16.0f);
            CHECK (left < 1.0e-5f);
            CHECK_NEAR (std::string (pedalInfo (t).name) + " at " + std::to_string (rate) + ": highest peak " + std::to_string (most) + ", allocations", allocations, 0, 0);
        }
}

TEST ("pedals_a", "a 5 kHz tone at full drive has its false tones 60 dB down")
{
    for (const auto& c : cases())
        for (const int rate : { 44100, 48000, 96000 })
        {
            if (c.type == PedalType::Railo) continue; // half and double the tone are meant there: it has its own test
            const double hz = measure::aliasTestFrequency (5000, rate);
            const auto x = sine (hz, 0.25, 1.0 + static_cast<double> (measure::kAliasLength) / rate, rate);
            // Every pedal at the setting that bends the wave most.
            Knobs knobs;
            if (c.type != PedalType::Routa) knobs.push_back ({ 0, 1.0f });
            if (c.type == PedalType::Isku) knobs.push_back ({ 1, 1.0f });
            const auto y = pedal (c.type, with (c, knobs), { x, x }, x, rate).l;
            const auto a = measure::aliasing (measure::Signal (y).subspan (static_cast<std::size_t> (rate)), rate, hz);
            std::cout << "    " << nameOf (c) << " at " << rate << ": worst " << a.worstDb << " dB at " << a.worstHz << " Hz, together " << a.totalDb << " dB\n";
            CHECK (a.toneDb > -40);
            CHECK (a.worstDb < -60);
        }
}

//==============================================================================
TEST ("pedals_a", "Routa opens once and shuts once on a dying note")
{
    int wrong = 0, played = 0;
    for (const float palm : { 0.0f, 0.3f, 0.6f, 1.0f })
        for (const auto& [string, fret] : { std::pair { 0, 0 }, { 0, 5 }, { 3, 0 }, { 8, 3 } })
        {
            auto key = strings (std::vector<Note> { { 0.1, string, fret, palm, 0.8f, 3.5 } }, 4, 48000);
            addNoise (key, -70);
            for (const float threshold : { 0.25f, 0.5f, 0.75f, 1.0f })
                for (const float hold : { 0.0f, 0.2f })
                    for (const float mode : { 0.0f, 1.0f })
                    {
                        // On the clean string a steady 0.5 goes through, so the output is the gate's own movement.
                        Buffer steady (key.size(), 0.5f);
                        const auto y = pedal (PedalType::Routa, { { 0, threshold }, { 1, hold }, { 4, mode } }, mode > 0 ? Sound { key, key } : Sound { steady, steady }, key, 48000).l;
                        int opened = 0;
                        if (mode == 0) for (std::size_t i = 1; i < y.size(); ++i) opened += y[i] > 0.25f && y[i - 1] <= 0.25f;
                        else
                        {
                            bool open = false; // the gate has no sound of its own: look for silence of 1 ms after sound
                            int zeros = 0;
                            for (const float v : y) { zeros = v == 0 ? zeros + 1 : 0; if (! open && v != 0) { open = true; ++opened; } if (zeros > 48) open = false; }
                        }
                        ++played;
                        wrong += opened > 1 || (opened == 0 && threshold < 1); // at the top end the own input may never open it
                    }
        }
    CHECK_NEAR ("notes of " + std::to_string (played) + " that chattered", wrong, 0, 0);
}

TEST ("pedals_a", "Routa lets the pick through and is shut 50 ms after a hard stop")
{
    auto x = strings (std::vector<Note> { { 0.2, 0, 0, 0.7f, 0.9f, 0.7 }, { 1.0, 0, 0, 0.7f, 0.9f, 1.5 } }, 2, 48000);
    addNoise (x, -70);
    for (const float mode : { 0.0f, 1.0f })
    {
        const auto y = pedal (PedalType::Routa, { { 4, mode } }, { x, x }, x, 48000).l;
        CHECK_NEAR ("change of the first 5 ms, dB", rms (y, 1.0, 1.005) - rms (x, 1.0, 1.005), 0, 0.5);
        CHECK_NEAR ("change of the note, dB", rms (y, 1.0, 1.5) - rms (x, 1.0, 1.5), 0, 0.1);
        CHECK (rms (y, 1.55, 1.6) - rms (y, 1.0, 1.5) < -60);
        CHECK (rms (y, 1.55, 1.6) <= -200);
    }
    const auto half = pedal (PedalType::Routa, { { 3, 0.5f } }, { x, x }, x, 48000).l;
    CHECK_NEAR ("depth at the middle, dB", rms (half, 1.6, 1.9) - rms (x, 1.6, 1.9), -18, 0.2);
}

TEST ("pedals_a", "Paine evens the playing out, keeps the pick, and at no blend is a wire")
{
    CHECK (pedal (PedalType::Paine, { { knobOf (PedalType::Paine, "blend"), 0.0f } }, { guitar(), guitar() }, guitar(), 48000).l == guitar());

    std::vector<Note> notes; // every second stroke is weaker
    for (int i = 0; i < 12; ++i) notes.push_back ({ 0.5 * i, 0, 0, 0.7f, i % 2 ? 0.55f : 0.9f });
    const auto x = strings (notes, 6, 48000), y = pedal (PedalType::Paine, {}, { x, x }, x, 48000).l;
    const auto mean = [] (const Buffer& b, double from, double to) { double sum = 0; for (int i = 4; i < 12; ++i) sum += rms (b, 0.5 * i + from, 0.5 * i + to) / 8; return sum; };
    const auto apart = [] (const Buffer& b) { double sum = 0; for (int i = 4; i < 12; i += 2) sum += (rms (b, 0.5 * i, 0.5 * i + 0.45) - rms (b, 0.5 * i + 0.5, 0.5 * i + 0.95)) / 4; return sum; };
    const auto tail = [&] (const Buffer& b) { return mean (b, 0.25, 0.4) - mean (b, 0.08, 0.12); };
    std::cout << "    0.3 s after the stroke against 0.1 s: in " << tail (x) << ", out " << tail (y) << " dB; strong over weak strokes: in " << apart (x) << ", out " << apart (y) << " dB\n";
    CHECK (tail (y) > tail (x) + 3);
    CHECK (apart (y) < apart (x) - 0.5);
    CHECK_NEAR ("change of the first 10 ms, dB", mean (y, 0, 0.01) - mean (x, 0, 0.01), 0.7, 1.2);
    CHECK_NEAR ("change of the highest peak, dB", measure::samplePeakDb (y) - measure::samplePeakDb (x), 0, 1);
}

TEST ("pedals_a", "Isku in the middle is a wire, and at its default hits harder without much higher peaks")
{
    CHECK (pedal (PedalType::Isku, { { 0, 0.5f }, { 1, 0.5f } }, { guitar(), guitar() }, guitar(), 48000).l == guitar());

    std::vector<Note> notes;
    for (int i = 0; i < 12; ++i) notes.push_back ({ 0.5 * i, 0, 0, 0.7f, i % 2 ? 0.75f : 0.9f });
    const auto clean = strings (notes, 6, 48000);
    const auto amped = rig ({ clean, clean }, clean, 48000).l;
    const auto mean = [] (const Buffer& b, double from, double to) { double sum = 0; for (int i = 2; i < 12; ++i) sum += rms (b, 0.5 * i + from, 0.5 * i + to) / 10; return sum; };
    const auto change = [&] (const Buffer& x, Knobs knobs, double from, double to) { return mean (pedal (PedalType::Isku, knobs, { x, x }, clean, 48000).l, from, to) - mean (x, from, to); };
    for (const auto* x : { &clean, &amped })
    {
        const std::string where = x == &clean ? "before the amp: " : "after the cabinet: ";
        const auto y = pedal (PedalType::Isku, {}, { *x, *x }, clean, 48000).l;
        const double hit = mean (y, 0, 0.02) - mean (*x, 0, 0.02), rest = mean (y, 0.1, 0.4) - mean (*x, 0.1, 0.4);
        std::cout << "    " << where << "first 20 ms " << hit << " dB, 0.1 to 0.4 s " << rest << " dB\n";
        CHECK (hit - rest > 2);
        CHECK_NEAR (where + "change of the highest peak, dB", measure::samplePeakDb (y) - measure::samplePeakDb (*x), 0, x == &clean ? 0.8 : 1.5); // see DriveCeiling
        CHECK (change (*x, { { 0, 0.0f } }, 0, 0.02) < -12);             // softer
        CHECK_NEAR (where + "softer strokes keep their tail, dB", change (*x, { { 0, 0.0f } }, 0.1, 0.4), 0, 0.1);
        CHECK (change (*x, { { 0, 0.5f }, { 1, 1.0f } }, 0.3, 0.45) > 8); // a longer body
        CHECK (change (*x, { { 0, 0.5f }, { 1, 0.0f } }, 0.3, 0.45) < -12); // and a shorter one
    }
}

TEST ("pedals_a", "Paine and Isku do not tick on hard strokes behind the cabinet")
{
    // The cabinet lets next to nothing through up there, so what is there is the pedal's own doing.
    const auto over12kHz = [] (const Buffer& x)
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
        return 20 * std::log10 (most + 1.0e-12);
    };
    const double top = measure::samplePeakDb (behindTheAmp().l);
    std::cout << "    without a pedal: " << over12kHz (behindTheAmp().l) - top << " dB\n";
    using T = PedalType;
    for (const auto& [type, knobs, name] : { std::tuple<T, Knobs, const char*> { T::Paine, {}, "Paine" }, { T::Paine, { { 0, 1.0f }, { 3, 1.0f } }, "Paine, all of it" },
                                             { T::Isku, {}, "Isku" }, { T::Isku, { { 0, 1.0f } }, "Isku, hardest strike" }, { T::Isku, { { 1, 1.0f } }, "Isku, longest body" } })
    {
        const double ticks = over12kHz (pedal (type, knobs, behindTheAmp(), guitar(), 48000).l) - top;
        std::cout << "    " << name << ": the highest over 12 kHz " << ticks << " dB under the peak\n";
        CHECK (ticks < (knobs.empty() ? -40 : -30));
    }
}

TEST ("pedals_a", "Pakkanen takes the mud out of the amp behind it")
{
    const auto share = [] (const Buffer& x, double from, double to) { return 20 * std::log10 (std::sqrt (std::pow (10, measure::levelBelow (x, 48000, to) / 10) - std::pow (10, measure::levelBelow (x, 48000, from) / 10))) - rms (x); };
    const auto& plain = behindTheAmp().l;
    for (const int mode : { 0, 1 })
    {
        const auto y = rig (pedal (PedalType::Pakkanen, with ({ PedalType::Pakkanen, mode }), { guitar(), guitar() }, guitar(), 48000), guitar(), 48000).l;
        const double mud = share (y, 30, 160) - share (plain, 30, 160), middle = share (y, 640, 2500) - share (plain, 640, 2500);
        std::cout << "    " << (mode ? "Bite" : "Tight") << ": 30 to 160 Hz " << mud << " dB, 640 to 2500 Hz " << middle << " dB\n";
        CHECK_NEAR ("mud, dB", mud, mode ? -8.5 : -5.5, 1);
        CHECK (middle > 1.5);
    }
    // Bite is uneven: a tone gets even harmonics. Tight has none.
    for (const int mode : { 0, 1 })
    {
        const auto x = sine (1000, 0.05, 1);
        const auto y = pedal (PedalType::Pakkanen, with ({ PedalType::Pakkanen, mode }), { x, x }, x, 48000).l;
        const auto level = [&] (double hz) { double re = 0, im = 0; for (std::size_t i = 24000; i < 48000; ++i) { const double w = 2 * std::numbers::pi * hz * static_cast<double> (i) / 48000; re += y[i] * std::cos (w); im += y[i] * std::sin (w); } return 20 * std::log10 (std::hypot (re, im) + 1.0e-9); };
        const double second = level (2000) - level (1000);
        std::cout << "    second harmonic, " << (mode ? "Bite" : "Tight") << ": " << second << " dB\n";
        CHECK (mode ? second > -30 : second < -80);
    }
}

TEST ("pedals_a", "Ahjo works without an amp, and the saw's equaliser stands behind the clipping")
{
    const auto share = [] (const Buffer& x, double from, double to) { return 10 * std::log10 (std::pow (10, measure::levelBelow (x, 48000, to) / 10) - std::pow (10, measure::levelBelow (x, 48000, from) / 10)) - rms (x); };
    const auto play = [] (int mode, Knobs more) { return pedal (PedalType::Ahjo, with ({ PedalType::Ahjo, mode }, more), { guitar(), guitar() }, guitar(), 48000).l; };
    // Straight from the strings: a bottom, a middle and a top, as behind an amp and a cabinet.
    const auto forge = play (0, {});
    const auto& amped = behindTheAmp().l;
    for (const auto& [from, to] : { std::pair { 80.0, 320.0 }, { 320.0, 1250.0 }, { 1250.0, 5000.0 }, { 5000.0, 12000.0 } })
        CHECK_NEAR ("Forge, share of " + std::to_string (static_cast<int> (from)) + " to " + std::to_string (static_cast<int> (to)) + " Hz against amp and cabinet, dB", share (forge, from, to) - share (amped, from, to), 0, 5);
    // The gain holds a note up: 0.3 s after a stroke the string has lost more than the pedal.
    std::vector<Note> notes;
    for (int i = 0; i < 6; ++i) notes.push_back ({ 0.5 * i, 0, 0, 0.7f, 0.9f });
    const auto x = strings (notes, 3, 48000);
    const auto tail = [] (const Buffer& b) { double sum = 0; for (int i = 2; i < 6; ++i) sum += (rms (b, 0.5 * i + 0.285, 0.5 * i + 0.315) - rms (b, 0.5 * i, 0.5 * i + 0.05)) / 4; return sum; };
    for (const int mode : { 0, 1 })
    {
        const double in = tail (x), out = tail (pedal (PedalType::Ahjo, with ({ PedalType::Ahjo, mode }), { x, x }, x, 48000).l);
        std::cout << "    " << (mode ? "Saw" : "Forge") << ", 0.3 s after a stroke: in " << in << ", out " << out << " dB\n";
        CHECK (out > in + 1.5);
    }
    // Ahead of the clipping, 14 dB of equaliser would be squashed to a few.
    const int mid = knobOf (PedalType::Ahjo, "mid");
    const double range = share (play (1, { { mid, 1.0f } }), 900, 1400) - share (play (1, { { mid, 0.0f } }), 900, 1400);
    std::cout << "    Saw, 900 to 1400 Hz from one end of Mid to the other: " << range << " dB of the whole\n";
    CHECK (range > 11);
}

TEST ("pedals_a", "Halla holds a note up, then chokes it, and is silent in rests")
{
    const auto x = strings (std::vector<Note> { { 0.2, 0, 0, 0.7f, 0.8f }, { 2.5, 0, 0, 0.0f, 0.8f } }, 9, 48000);
    const auto fall = [] (const Buffer& b, double start, double t) { return rms (b, start + t, start + t + 0.1) - rms (b, start, start + 0.1); };
    const auto y = pedal (PedalType::Halla, {}, { x, x }, x, 48000).l;
    for (const auto& [start, held, choked] : { std::tuple { 0.2, 0.3, 1.8 }, { 2.5, 0.8, 6.0 } })
    {
        std::cout << "    " << (start < 1 ? "palm-muted" : "open") << " C#1: after " << held << " s in " << fall (x, start, held) << ", out " << fall (y, start, held)
                  << " dB; after " << choked << " s in " << fall (x, start, choked) << ", out " << fall (y, start, choked) << " dB\n";
        CHECK (fall (y, start, held) > fall (x, start, held) + 3);
        CHECK (fall (y, start, choked) < fall (x, start, choked) - 6);
    }
    // Noise at -70 dBFS all along: in the rest after the riff's last stroke it is under the riff by more than it was going in.
    auto noisy = guitar();
    addNoise (noisy, -70);
    const auto z = pedal (PedalType::Halla, {}, { noisy, noisy }, noisy, 48000).l;
    const double in = rms (noisy, 18.0, 18.2) - rms (noisy), out = rms (z, 18.0, 18.2) - rms (z);
    std::cout << "    noise in a rest: in " << in << ", out " << out << " dB under the riff\n";
    CHECK (out < in - 20);
    // More tear chokes sooner.
    const auto torn = pedal (PedalType::Halla, { { knobOf (PedalType::Halla, "tear"), 1.0f } }, { x, x }, x, 48000).l;
    const auto whole = pedal (PedalType::Halla, { { knobOf (PedalType::Halla, "tear"), 0.0f } }, { x, x }, x, 48000).l;
    CHECK (fall (torn, 0.2, 0.8) < fall (whole, 0.2, 0.8) - 15);
}

namespace {
/** What is not within 3 Hz of a multiple of these tones, against everything between 15 Hz and 2.4 kHz, from 0.15 to 1.15 s after a note at 0.2 s. */
double besideTheLines (const Buffer& x, std::initializer_list<double> tones)
{
    std::vector<std::complex<double>> f (1 << 18);
    for (std::size_t i = 0; i < 48000; ++i) f[i] = static_cast<double> (x[at (0.35, 48000) + i]) * (0.5 - 0.5 * std::cos (2 * std::numbers::pi * static_cast<double> (i) / 48000));
    measure::fft (f);
    double all = 0, beside = 0;
    const double step = 48000.0 / static_cast<double> (f.size());
    for (auto k = static_cast<std::size_t> (15 / step); static_cast<double> (k) * step < 2400; ++k)
    {
        const double hz = static_cast<double> (k) * step, power = std::norm (f[k]);
        all += power;
        if (std::none_of (tones.begin(), tones.end(), [hz] (double tone) { return std::abs (hz - tone * std::round (hz / tone)) < 3; })) beside += power;
    }
    return 10 * std::log10 (beside / all);
}
}

TEST ("pedals_a", "Railo's octaves are octaves, on a palm-muted C#1 and on power chords")
{
    const int down = knobOf (PedalType::Railo, "down"), up = knobOf (PedalType::Railo, "up"), dry = knobOf (PedalType::Railo, "dry"), tone = knobOf (PedalType::Railo, "tone");
    const auto note = [] (int string, int fret, float palm) { return Note { 0.2, string, fret, palm, 0.8f }; };
    struct Played { const char* name; std::vector<Note> notes; double root; };
    for (const auto& [name, notes, root] : { Played { "C#1", { note (0, 0, 0) }, 34.65 }, { "palm-muted C#1", { note (0, 0, 0.7f) }, 34.65 }, { "E2", { note (3, 0, 0) }, 82.41 },
                                             { "C#1 and G#1", { note (0, 0, 0), note (1, 2, 0) }, 34.65 }, { "E2 and B2", { note (3, 0, 0), note (4, 2, 0) }, 82.41 } })
    {
        // Of a fifth the root and the fifth meet at half the root, and their octaves at a quarter of it below and at the root above.
        const bool chord = notes.size() > 1;
        const auto x = strings (notes, 1.8, 48000);
        const auto play = [&x] (Knobs knobs) { return pedal (PedalType::Railo, knobs, { x, x }, x, 48000).l; };
        const auto low = play ({ { down, 1.0f }, { up, 0.0f }, { dry, 0.0f }, { tone, 1.0f } }), high = play ({ { down, 0.0f }, { up, 1.0f }, { dry, 0.0f }, { tone, 1.0f } });
        const double fifth = 1.4983 * root; // tempered
        const auto beside = [&] (const Buffer& b, double times) { return chord ? besideTheLines (b, { times * root, times * fifth }) : besideTheLines (b, { times * root }); };
        const double in = beside (x, 1), below = beside (low, 0.5), above = beside (high, 2);
        std::cout << "    " << name << ", beside the lines: in " << in << ", octave below " << below << ", above " << above << " dB\n";
        CHECK (below < std::max (in + 6, -30.0));
        CHECK (above < std::max (in + 6, -30.0));
        CHECK_NEAR (std::string (name) + ", level of the octave above, dB", rms (high, 0.35, 1.35) - rms (x, 0.35, 1.35), 0, 1.5);
        CHECK (rms (low, 0.35, 1.35) > rms (x, 0.35, 1.35) - 3); // what falls under 28 Hz is taken out
    }
}

TEST ("pedals_a", "Railo's octaves come with the stroke and go with the hand")
{
    std::vector<Note> notes;
    for (int i = 0; i < 8; ++i) notes.push_back ({ 0.5 * i, 0, 0, 0.7f, 0.85f, 0.5 * i + 0.3 });
    const auto x = strings (notes, 4, 48000);
    const auto mean = [] (const Buffer& b, double from, double to) { double sum = 0; for (int i = 2; i < 8; ++i) sum += rms (b, 0.5 * i + from, 0.5 * i + to) / 6; return sum; };
    for (const bool above : { false, true })
    {
        const auto y = pedal (PedalType::Railo, { { 0, above ? 0.0f : 1.0f }, { 1, above ? 1.0f : 0.0f }, { 2, 0.0f }, { 3, 1.0f } }, { x, x }, x, 48000).l;
        const double start = mean (y, 0, 0.015) - mean (x, 0, 0.015), soon = mean (y, 0.34, 0.36) - mean (y, 0, 0.1), end = mean (y, 0.4, 0.45) - mean (y, 0, 0.1);
        std::cout << "    octave " << (above ? "above" : "below") << ": first 15 ms against the string " << start << " dB, 40 to 60 ms after the hand " << soon << ", after 0.1 s " << end << " dB\n";
        CHECK (start > -3);
        CHECK (soon < -34); // -29 when what is read is not told that the string has stopped
        CHECK (end < -50);
    }
}

TEST ("pedals_a", "Railo makes half and double a tone, and nothing else")
{
    for (const int rate : { 44100, 48000, 96000 })
        for (const double hz : { 69.3, 220.0, 440.0, 1318.5, 5000.0, 9000.0, 16000.0, 20000.0 })
        {
            const auto x = sine (hz, 0.25, 2.5, rate);
            const auto y = pedal (PedalType::Railo, { { 0, 1.0f }, { 1, 1.0f }, { 2, 1.0f }, { 3, 1.0f } }, { x, x }, x, rate).l;
            std::vector<std::complex<double>> f (1 << 16);
            for (std::size_t i = 0; i < f.size(); ++i)
            {
                const double w = 2 * std::numbers::pi * static_cast<double> (i) / static_cast<double> (f.size());
                f[i] = static_cast<double> (y[static_cast<std::size_t> (rate) + i]) * (0.42 - 0.5 * std::cos (w) + 0.08 * std::cos (2 * w));
            }
            measure::fft (f);
            // The highest note is 1319 Hz. Above that the period can't be told, and each jump leaves its marks around the lines.
            const double close = hz < 2000 ? 12 : 400;
            double most = 0, own = 0, at = 0;
            for (std::size_t k = 8; k < f.size() / 2; ++k)
            {
                const double here = static_cast<double> (k) * rate / static_cast<double> (f.size()), power = std::norm (f[k]);
                if (std::abs (here - hz) < close) own = std::max (own, power);
                else if (std::abs (here - hz / 2) > close && std::abs (here - 2 * hz) > close && power > most) { most = power; at = here; }
            }
            const double worst = 10 * std::log10 (most / own);
            std::cout << "    " << hz << " Hz at " << rate << ": worst " << worst << " dB at " << at << " Hz\n";
            CHECK (worst < (at > 11000 ? -20 : hz < 2000 ? -45 : -60)); // what the reading adds of the very top stays there
        }
}
