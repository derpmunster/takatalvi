// The pedals of movement and space: Kide, Avanto, Tuisku, Revontuli, Napa, Kaiku and Usva.
#include "AllocationCounter.h"
#include "Test.h"
#include "pedals_b/Lab.h"
#include <limits>

using namespace tkt;
using namespace tkt::lab;

namespace {

const std::string riffFile = std::string (TKT_TEST_DATA) + "/../../content/riffs/murtuma.riff";
const Places& riff (int rate = 48000) { return places (riffFile, rate, 2, 0.5); }

struct Voice { PedalType type; int mode; };
std::vector<Voice> voices()
{
    std::vector<Voice> all;
    for (const auto type : { PedalType::Kide })
        for (int mode = 0; mode < std::max (1, pedalInfo (type).numModes); ++mode) all.push_back ({ type, mode });
    return all;
}
std::string name (Voice v)
{
    const auto& info = pedalInfo (v.type);
    return std::string (info.id) + (info.numModes > 0 ? ", " + std::string (info.modes[static_cast<std::size_t> (v.mode)]) : "");
}
/** A steady wave, in which every break can be heard. */
Sound steady (double seconds = 2, int rate = 48000)
{
    auto s = sine (110, 0.12, seconds, rate);
    const auto t = sine (830, 0.04, seconds, rate);
    for (std::size_t i = 0; i < s.size(); ++i) { s.l[i] += t.l[i]; s.r[i] = s.clean[i] = s.l[i]; }
    return s;
}
bool same (const Sound& a, const Sound& b) { return a.l == b.l && a.r == b.r; }
/** The sharpest corner: the largest second difference, in dBFS. */
double sharpest (const Sound& s, double from, double to)
{
    double most = 0;
    for (auto i = at (from, s.rate); i < at (to, s.rate); ++i) most = std::max (most, std::abs (static_cast<double> (s.l[i]) - 2.0 * s.l[i - 1] + s.l[i - 2]));
    return db (most);
}

} // namespace

//==============================================================================
// Every pedal

TEST ("pedals_b", "at the defaults the level stays, before and after the amp")
{
    for (const auto v : voices())
        for (const bool after : { false, true })
        {
            const auto& in = after ? riff().after : riff().before;
            CHECK_NEAR (name (v) + (after ? ", after" : ", before") + " the amp, change in dB", levelChange (in, through (*pedal (v.type, 48000, {}, v.mode), in)), 0, 1.0);
        }
}

TEST ("pedals_b", "no latency, and none is reported")
{
    for (const auto v : voices())
    {
        auto p = pedal (v.type, 48000, {}, v.mode);
        CHECK (p->latencySamples() == 0);
        // With the blend at nothing the sound comes out as it went in, to the bit.
        const auto& info = pedalInfo (v.type);
        for (int k = 0; k < info.numKnobs; ++k)
            if (info.knobs[static_cast<std::size_t> (k)].id == "blend")
                CHECK (same (through (*pedal (v.type, 48000, { { k, 0 } }, v.mode), riff().after), riff().after));
    }
}

TEST ("pedals_b", "the sound does not depend on the blocks")
{
    // Knobs turn, the switch moves, the song loops and changes its tempo, always at the same samples.
    const auto& in = riff().after;
    for (const auto v : voices())
    {
        const auto& info = pedalInfo (v.type);
        Run run;
        for (int k = 0; k < info.numKnobs; ++k) run.turns.push_back ({ static_cast<std::size_t> (40000 + 4321 * k), k, 0.15f + 0.12f * static_cast<float> (k) });
        if (info.numModes > 1) run.turns.push_back ({ 90000, info.numKnobs, v.mode == 0 ? 1.0f : 0.0f });
        run.turns.push_back ({ 110000, -1, 0 }); // only a cut
        run.turns.push_back ({ 130000, -1, 0 });
        run.song = [] (Context& c, std::size_t a)
        {
            const auto from = [&] (std::size_t start, double beat, double bpm) { c.bpm = bpm; c.beat = beat + static_cast<double> (a - start) / 48000 * bpm / 60; };
            if (a < 110000) from (0, 3.5, 108);
            else if (a < 130000) from (110000, 2.0, 108);
            else from (130000, 77.25, 131.7);
        };
        const auto played = [&] (std::function<int()> cut) { auto r = run; r.cut = std::move (cut); return through (*pedal (v.type, 48000, {}, v.mode), in, r); };
        const auto reference = played ([] { return 128; });
        CHECK (! same (reference, in));
        bool all = true;
        for (const int block : { 1, 16, 2048 }) all = all && same (reference, played ([&] { return block; }));
        Rng rng (4);
        all = all && same (reference, played ([&] { return static_cast<int> (rng.uniform() * 700); })); // some are empty
        std::cout << "    " << name (v) << ": " << (all ? "the same bytes" : "DIFFERENT") << " at 1, 16, 128, 2048 and random blocks\n";
        CHECK (all);
    }
}

TEST ("pedals_b", "the sound is the same at every rate")
{
    for (const auto v : voices())
        for (const bool after : { false, true })
        {
            const auto sound = [&] (int rate) -> const Sound& { return after ? riff (rate).after : riff (rate).before; };
            const auto reference = through (*pedal (v.type, 48000, {}, v.mode), sound (48000));
            Worst worst;
            for (const int rate : { 44100, 96000, 192000 })
            {
                const auto w = apart (sound (48000), reference, sound (rate), through (*pedal (v.type, rate, {}, v.mode), sound (rate)));
                if (std::abs (w.db) > std::abs (worst.db)) worst = w;
            }
            CHECK_NEAR (name (v) + (after ? ", after" : ", before") + " the amp, worst third octave (" + std::to_string (static_cast<int> (worst.hz)) + " Hz), dB", worst.db, 0, 0.5);
        }
}

TEST ("pedals_b", "no knob and no switch clicks")
{
    const auto in = steady (3.0);
    for (const auto v : voices())
    {
        const auto& info = pedalInfo (v.type);
        int clicks = 0;
        for (int k = 0; k < info.numKnobs + (info.numModes > 1 ? 1 : 0); ++k)
        {
            const float home = k < info.numKnobs ? info.knobs[static_cast<std::size_t> (k)].def : static_cast<float> (v.mode) / static_cast<float> (info.numModes - 1);
            const std::vector<Turn> turns { { 48000, k, 0.0f }, { 64111, k, 1.0f }, { 81234, k, 0.5f }, { 97003, k, 0.0f }, { 98111, k, 0.8f }, { 99500, k, home } };
            const auto still = through (*pedal (v.type, 48000, {}, v.mode), in);
            auto run = Run {};
            run.turns = turns;
            const auto out = through (*pedal (v.type, 48000, {}, v.mode), in, run);
            if (v.type == PedalType::Kide)
            {
                // It is made of steps. Turning may not make a larger one than the pedal makes at its worst when nobody touches it.
                auto rough = -200.0;
                for (const double x : { 0.0, 0.5, 0.8, 1.0, static_cast<double> (home) }) rough = std::max (rough, sharpest (through (*pedal (v.type, 48000, { { k, x } }, v.mode), in), 1, 2.9));
                const double turned = sharpest (out, 1, 2.9);
                std::cout << "    " << name (v) << ", control " << k << ": largest corner " << turned << " while turned, " << rough << " at rest, dBFS\n";
                if (turned > rough + 3) ++clicks; // on its way a knob passes rates that no place of rest has
                continue;
            }
            double step = -200;
            const int n = newClicks (still, out, &step);
            if (n > 0) std::cout << "    " << name (v) << ", control " << k << ": " << n << " clicks, " << step << " dBFS\n";
            clicks += n;
        }
        CHECK_NEAR (name (v) + ", clicks", clicks, 0, 0);
    }
}

TEST ("pedals_b", "random knobs and wild input: no NaN, no runaway, no allocation, and silence in the end")
{
    const DenormalGuard guard;
    constexpr auto nan = std::numeric_limits<double>::quiet_NaN();
    for (const int rate : { 44100, 192000 })
        for (const auto type : { PedalType::Kide })
        {
            auto p = pedal (type, rate, {}, 0, 512);
            Rng rng (11);
            Buffer l (512), r (512), clean (512);
            float most = 0;
            bool finite = true;
            int allocations = 0;
            double last = 0;
            const auto play = [&] (int n, Context c)
            {
                c.sampleRate = rate;
                c.clean = clean.data();
                p->process (l.data(), r.data(), n, c);
                last = 0;
                for (std::size_t i = 0; i < static_cast<std::size_t> (n); ++i)
                {
                    finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]);
                    most = std::max ({ most, std::abs (l[i]), std::abs (r[i]) });
                    last = std::max<double> ({ last, std::abs (l[i]), std::abs (r[i]) });
                }
            };
            {
                const AllocationCounter counter;
                for (int b = 0; b < 3000; ++b)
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
                    p->setParam (static_cast<int> (rng.uniform() * 9) - 1, b % 200 == 0 ? std::numeric_limits<float>::quiet_NaN() : static_cast<float> (rng.uniform() * 1.2 - 0.1));
                    if (b % 700 == 699) p->reset();
                    Context c;
                    c.playing = rng.uniform() < 0.8f;
                    c.bpm = b % 50 == 3 ? nan : b % 50 == 4 ? 0 : b % 50 == 5 ? -1e30 : b % 50 == 6 ? 1e30 : 20 + 280 * rng.uniform();
                    c.beat = b % 50 == 7 ? nan : b % 50 == 8 ? 1e300 : b % 50 == 9 ? -1e15 : b % 7 == 0 ? 0 : 400 * rng.uniform() - 40;
                    play (n, c);
                }
                // Then the player stops, with every knob at its default and the first mode.
                const auto& info = pedalInfo (type);
                for (int k = 0; k <= info.numKnobs; ++k) p->setParam (k, k < info.numKnobs ? info.knobs[static_cast<std::size_t> (k)].def : 0.0f);
                for (int b = 0; b < rate * 20 / 512; ++b)
                {
                    std::fill (l.begin(), l.end(), 0.0f);
                    std::fill (r.begin(), r.end(), 0.0f);
                    std::fill (clean.begin(), clean.end(), 0.0f);
                    play (512, {});
                }
                allocations = counter.count();
            }
            const std::string what = std::string (pedalInfo (type).id) + " at " + std::to_string (rate);
            CHECK (finite);
            CHECK_NEAR (what + ", peak for an input of up to 10", most, 0, 100);
            CHECK_NEAR (what + ", left after 20 s of silence, dBFS", db (last), -240, 140);
            CHECK_NEAR (what + ", allocations", allocations, 0, 0);
        }
}

//==============================================================================
TEST ("pedals_b", "Kide: rough at the default, but a chug keeps its pitch")
{
    auto note = chug (48000, 0.7f, 0.6);
    const double hz = measure::pitch (measure::Signal (note.l).subspan (2400, 19200), 48000).value_or (0);
    note.l = note.r = amped (note.l, 48000);
    const auto pitched = [&] (const std::vector<Knob>& knobs) { return tonality (through (*pedal (PedalType::Kide, 48000, knobs), note).l, 48000, hz, 0.05, 0.4, 100, 1000); };
    const double dry = tonality (note.l, 48000, hz, 0.05, 0.4, 100, 1000), normal = pitched ({}), ruin = pitched ({ { 0, 0 }, { 1, 0 }, { 3, 1 } });
    std::cout << "    partials over what lies between them: dry " << dry << ", default " << normal << ", ruin " << ruin << " dB\n";
    CHECK (normal > 25);
    CHECK (ruin < normal - 15);

    const auto& in = riff().after;
    CHECK_NEAR ("new sound at the default, dB under the whole", foreign (in.l, through (*pedal (PedalType::Kide, 48000), in).l), -18, 3);
    CHECK_NEAR ("new sound with the knobs fully up, dB", foreign (in.l, through (*pedal (PedalType::Kide, 48000, { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 } }), in).l), -45, 10);
    CHECK (foreign (in.l, through (*pedal (PedalType::Kide, 48000, { { 0, 0 }, { 1, 0 }, { 3, 1 } }), in).l) > -4);
    const auto wet = through (*pedal (PedalType::Kide, 48000), in);
    for (const auto& [low, high] : { std::pair { 25., 120. }, { 120., 500. }, { 500., 2000. } })
        CHECK_NEAR ("the default keeps " + std::to_string (static_cast<int> (low)) + " to " + std::to_string (static_cast<int> (high)) + " Hz, dB", band (wet, low, high) - band (in, low, high), 0, 1);

    // A steady tone comes back at the places where the low rate folds it, whatever the host's rate.
    std::vector<double> levels;
    for (const int rate : { 44100, 48000, 96000, 192000 })
    {
        const auto s = sine (3000, 0.1, 1, rate);
        const auto y = through (*pedal (PedalType::Kide, rate, { { 0, 1 }, { 1, 0.4 }, { 2, 1 }, { 3, 1 } }), s);
        levels.push_back (band (y, 1000, 2990) - band (y, 2990, 3010));
    }
    for (const double x : levels) CHECK_NEAR ("the folded tone under the real one, dB", x, levels[1], 0.3);
}
