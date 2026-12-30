// The pedals of movement and space: Kide, Avanto, Tuisku, Revontuli, Napa, Kaiku and Usva.
#include "AllocationCounter.h"
#include "Test.h"
#include "pedals_b/Lab.h"
#include <map>
#include <cstdlib>
#include <limits>

using namespace tkt;
using namespace tkt::lab;

namespace {

const std::string riffFile = std::string (TKT_TEST_DATA) + "/../../content/riffs/murtuma.riff";
const Places& riff (int rate = 48000) { return places (riffFile, rate, 2, 0.5); }

struct Voice { PedalType type; int mode; };
constexpr std::array mine { PedalType::Kide, PedalType::Avanto, PedalType::Tuisku, PedalType::Revontuli, PedalType::Napa, PedalType::Kaiku, PedalType::Usva };
/** All of them, or the one named in TKT_PEDAL while working on it. */
std::vector<PedalType> chosen()
{
    const char* only = std::getenv ("TKT_PEDAL");
    std::vector<PedalType> all;
    for (const auto type : mine) if (only == nullptr || pedalInfo (type).id == only) all.push_back (type);
    return all;
}
std::vector<Voice> voices()
{
    std::vector<Voice> all;
    for (const auto type : chosen())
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
    for (std::size_t i = 0; i < s.size(); ++i)
    {
        const double in = std::min (1.0, static_cast<double> (i) / (0.02 * rate)); // a wave that starts at once starts with a corner
        s.r[i] = s.clean[i] = s.l[i] = static_cast<float> (in * in * (3 - 2 * in)) * (s.l[i] + t.l[i]);
    }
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

/** What a pedal does to a steady tone, in dB. */
double gainAt (PedalType type, const std::vector<Knob>& knobs, double hz, int rate = 48000, int mode = 0)
{
    const auto in = sine (hz, 0.1, 1.5, rate), out = through (*pedal (type, rate, knobs, mode), in);
    return level (out, 0.5, 1.5) - level (in, 0.5, 1.5);
}

/** A song whose tempo and place change on the way. */
struct Song
{
    struct Part { double from, beat, bpm, toBpm; bool playing = true; }; // from is in seconds; the tempo goes from bpm to toBpm in a straight line
    std::vector<Part> parts;
    double end;
    int rate = 48000;
    const Part& part (std::size_t a) const
    {
        std::size_t k = 0;
        while (k + 1 < parts.size() && at (parts[k + 1].from, rate) <= a) ++k;
        return parts[k];
    }
    double until (const Part& p) const { const auto k = static_cast<std::size_t> (&p - parts.data()); return k + 1 < parts.size() ? parts[k + 1].from : end; }
    double tempo (std::size_t a) const { const auto& p = part (a); return p.bpm + (p.toBpm - p.bpm) * (static_cast<double> (a) / rate - p.from) / (until (p) - p.from); }
    double beat (std::size_t a) const
    {
        const auto& p = part (a);
        const double t = static_cast<double> (a) / rate - p.from;
        return p.beat + (p.bpm * t + 0.5 * (p.toBpm - p.bpm) * t * t / (until (p) - p.from)) / 60;
    }
    Run run (std::function<int()> cut = {}) const
    {
        Run r;
        r.cut = std::move (cut);
        r.song = [this] (Context& c, std::size_t a) { c.bpm = tempo (a); c.playing = part (a).playing; c.beat = c.playing ? beat (a) : 0; };
        for (const auto& p : parts) r.turns.push_back ({ at (p.from, rate), -1, 0 }); // a host starts a block where it jumps
        return r;
    }
};
struct Try { std::string name; Song song; std::function<int()> cut; };
std::vector<Try> songs()
{
    static Rng rng (21);
    const auto odd = [] { return 1 + static_cast<int> (rng.uniform() * 900); };
    return {
        { "steady, blocks of 128", { { { 0, 0, 120, 120 } }, 8 }, [] { return 128; } },
        { "from beat 13.3, odd blocks", { { { 0, 13.3, 97.3, 97.3 } }, 8 }, odd },
        { "120 to 170 bpm in 8 s, blocks of 512", { { { 0, 0, 120, 170 } }, 8 }, [] { return 512; } },
        { "loop back every 2.5 beats, odd blocks", { { { 0, 4, 120, 120 }, { 1.25, 4, 120, 120 }, { 2.5, 4, 120, 120 }, { 3.75, 4, 120, 120 }, { 5, 4, 120, 120 } }, 6.25 }, odd },
        { "90 bpm, then 150 at once", { { { 0, 0, 90, 90 }, { 4, 6, 150, 150 } }, 8 }, odd },
    };
}
/** How late a movement is that repeats every `beats` and should be at its loudest on the beat, in ms. */
double lateness (const Sound& out, const Song& song, double beats, double from)
{
    // The best c0 + c1 cos + c2 sin for the power
    double m[3][4] {}, pace = 0;
    std::size_t n = 0;
    for (std::size_t a = at (from, song.rate); a < out.size(); ++a)
    {
        // Only whole turns, and not the first after a jump, while it is still on its way there
        const auto& p = song.part (a);
        const double first = std::ceil ((p.beat + 0.03 * p.bpm / 60) / beats), last = std::floor (song.beat (at (song.until (p), song.rate) - 1) / beats + 0.01), turn = song.beat (a) / beats;
        if (turn < first || turn >= last) continue;
        const double w = 2 * std::numbers::pi * song.beat (a) / beats, row[] { 1, std::cos (w), std::sin (w) };
        for (int i = 0; i < 3; ++i)
        {
            for (int k = 0; k < 3; ++k) m[i][k] += row[i] * row[k];
            m[i][3] += row[i] * out.l[a] * out.l[a];
        }
        pace += song.tempo (a);
        ++n;
    }
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k)
            if (k != i) { const double f = m[k][i] / m[i][i]; for (int c = 0; c < 4; ++c) m[k][c] -= f * m[i][c]; }
    // What stands still is not on time.
    if (std::hypot (m[2][3] / m[2][2], m[1][3] / m[1][1]) < 0.03 * m[0][3] / m[0][0]) return 1e9;
    return std::atan2 (m[2][3] / m[2][2], m[1][3] / m[1][1]) / (2 * std::numbers::pi) * beats * 60000 / (pace / static_cast<double> (n));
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
    auto in = riff().after;
    for (auto* x : { &in.l, &in.r, &in.clean }) x->resize (150000);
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
    // On a sound that is the same at every rate to begin with. The bench compares the rates on the riff.
    std::map<int, Sound> in;
    for (const int rate : { 44100, 48000, 192000 }) in[rate] = formula (3.0, rate);
    for (const auto v : voices())
    {
        const auto reference = through (*pedal (v.type, 48000, {}, v.mode), in[48000]);
        // The band at 8 kHz is not that good in two of them. Kide rounds its steps over two samples, which are
        // shorter at a high rate. The stages of the phaser turn too far there at a low rate, and putting that
        // right moves the notches, which is worse.
        const bool softTop = v.type == PedalType::Kide || (v.type == PedalType::Revontuli && v.mode == 0);
        for (const int rate : { 44100, 192000 })
        {
            const auto out = through (*pedal (v.type, rate, {}, v.mode), in[rate]);
            const auto most = apart (in[48000], reference, in[rate], out, -50, 7000), all = apart (in[48000], reference, in[rate], out);
            const std::string title = name (v) + " at " + std::to_string (rate) + ", worst third octave ";
            CHECK_NEAR (title + "up to 6.3 kHz (" + std::to_string (static_cast<int> (most.hz)) + " Hz), dB", most.db, 0, 0.5);
            CHECK_NEAR (title + "of all (" + std::to_string (static_cast<int> (all.hz)) + " Hz), dB", all.db, 0, softTop ? 1.0 : 0.5);
        }
    }
}

TEST ("pedals_b", "no knob and no switch clicks")
{
    const auto in = steady (3.0);
    for (const auto v : voices())
    {
        const auto& info = pedalInfo (v.type);
        const auto still = through (*pedal (v.type, 48000, {}, v.mode), in);
        if (v.type != PedalType::Kide) CHECK_NEAR (name (v) + " untouched, clicks that were not played", newClicks (in, still), 0, 0);
        int clicks = 0;
        for (int k = 0; k < info.numKnobs + (info.numModes > 1 ? 1 : 0); ++k)
        {
            const float home = k < info.numKnobs ? info.knobs[static_cast<std::size_t> (k)].def : static_cast<float> (v.mode) / static_cast<float> (info.numModes - 1);
            const std::vector<Turn> turns { { 48000, k, 0.0f }, { 64111, k, 1.0f }, { 81234, k, 0.5f }, { 97003, k, 0.0f }, { 98111, k, 0.8f }, { 99500, k, home } };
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

TEST ("pedals_b", "a dragged knob, a jump in the song and a new tempo do not click")
{
    const auto in = steady (6.25);
    for (const auto v : voices())
    {
        if (v.type == PedalType::Kide) continue; // made of steps, see above
        const auto& info = pedalInfo (v.type);
        const auto still = through (*pedal (v.type, 48000, {}, v.mode), in);
        double step = -200;
        int clicks = 0;
        // Every knob goes up and down once, 2 % for each block, as a host sends it
        for (int k = 0; k < info.numKnobs; ++k)
        {
            Run run;
            for (int b = 0; b < 100; ++b) run.turns.push_back ({ static_cast<std::size_t> (24000 + 512 * b), k, 1.0f - std::abs (static_cast<float> (b) / 50.0f - 1.0f) });
            const int n = newClicks (still, through (*pedal (v.type, 48000, {}, v.mode), in, run), &step);
            if (n > 0) std::cout << "    " << name (v) << ", knob " << k << " dragged: " << n << " clicks, " << step << " dBFS\n";
            clicks += n;
        }
        for (const auto& s : songs())
        {
            const int n = newClicks (still, through (*pedal (v.type, 48000, {}, v.mode), in, s.song.run (s.cut)), &step);
            if (n > 0) std::cout << "    " << name (v) << ", " << s.name << ": " << n << " clicks, " << step << " dBFS\n";
            clicks += n;
        }
        CHECK_NEAR (name (v) + ", clicks", clicks, 0, 0);
    }
}

TEST ("pedals_b", "random knobs and wild input: no NaN, no runaway, no allocation, and silence in the end")
{
    const DenormalGuard guard;
    constexpr auto nan = std::numeric_limits<double>::quiet_NaN();
    for (const int rate : { 44100, 192000, 8000, 384000 })
        for (const auto type : chosen())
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
                for (int b = 0; b < (rate == 44100 ? 3000 : 1000); ++b)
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
            CHECK_NEAR (what + ", peak for an input of up to 10", most, 0, 500);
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

TEST ("pedals_b", "Napa: flat in the middle, steep at the bottom, broad above")
{
    enum { Cut, Low, Mud, Bite, High, Level };
    CHECK (same (through (*pedal (PedalType::Napa, 48000, { { Cut, 0 } }), riff().after), riff().after));

    const auto cut = [] (double knob, double hz) { return gainAt (PedalType::Napa, { { Cut, knob } }, hz); };
    CHECK_NEAR ("low cut at its default, 34.65 Hz, dB", cut (0.3, 34.65), -13, 1.5);
    CHECK_NEAR ("the same, 80 Hz", cut (0.3, 80), 0, 1);
    CHECK_NEAR ("the same, 200 Hz", cut (0.3, 200), 0, 0.3);
    CHECK_NEAR ("low cut fully up, 80 Hz less 40 Hz (24 dB an octave)", cut (1, 80) - cut (1, 40), 24, 1);
    CHECK_NEAR ("the same, 500 Hz", cut (1, 500), 0, 1);

    const std::array<std::pair<int, double>, 4> bands { { { Low, 45. }, { Mud, 340. }, { Bite, 2100. }, { High, 11000. } } };
    for (const auto& [knob, own] : bands)
        for (const double to : { 0.0, 1.0 })
            for (const int rate : { 44100, 192000 })
            {
                const std::vector<Knob> knobs { { Cut, 0 }, { knob, to } };
                CHECK_NEAR (std::string (pedalInfo (PedalType::Napa).knobs[static_cast<std::size_t> (knob)].name) + (to > 0.5 ? " up" : " down") + " at " + std::to_string (rate) + ", its own band, dB",
                            gainAt (PedalType::Napa, knobs, own, rate), to > 0.5 ? 12 : -12, 1.5);
                for (const auto& other : bands)
                    if (std::abs (std::log2 (other.second / own)) > 3.5) CHECK (std::abs (gainAt (PedalType::Napa, knobs, other.second, rate)) < 1.0);
            }
    CHECK_NEAR ("level fully up, dB", gainAt (PedalType::Napa, { { Cut, 0 }, { Level, 1 } }, 1000), 12, 0.01);
}

TEST ("pedals_b", "Avanto: goes where it is told, follows a chug, and keeps time")
{
    enum { Frequency, Peak, Amount, Speed, Blend };
    // By hand: the peak stands where the knob says and is no higher than it should be.
    for (const auto& [knob, hz] : { std::pair { 0.2, 160 * std::exp2 (0.2 * 5.7) }, { 0.45, 160 * std::exp2 (0.45 * 5.7) }, { 0.8, 160 * std::exp2 (0.8 * 5.7) } })
    {
        double best = -200, place = 0;
        for (double f = hz / 2; f < hz * 2; f *= 1.03)
            if (const double g = gainAt (PedalType::Avanto, { { Frequency, knob } }, f); g > best) { best = g; place = f; }
        CHECK_NEAR ("place of the peak for " + std::to_string (static_cast<int> (hz)) + " Hz, octaves off", std::log2 (place / hz), 0, 0.1);
        CHECK_NEAR ("its height, dB", best, 8.5, 1.5);
    }
    CHECK_NEAR ("the bottom under it, 40 Hz, dB", gainAt (PedalType::Avanto, {}, 40), -1, 0.3);
    for (const double hz : { 200., 1000., 5000. }) CHECK (gainAt (PedalType::Avanto, { { Peak, 1 }, { Frequency, std::log2 (hz / 160) / 5.7 } }, hz) < 17);

    // Playing: a steady 4 kHz tone is heard more the further the filter opens. The riff's first strokes are the key.
    auto in = sine (4000, 0.1, riff().before.size() / 48000.0, 48000);
    in.clean = riff().before.clean;
    const auto y = through (*pedal (PedalType::Avanto, 48000, {}, 1), in);
    const auto loud = [&] (double t) { return level (y, t, t + 0.003); };
    const double stroke = 60.0 / 108 * 2; // bar 1, beat 3 of the riff starts with a rest; its beat 1.0 is at 0
    double top = -200, when = 0;
    for (double t = 0; t < 0.08; t += 0.001) if (loud (t) > top) { top = loud (t); when = t; }
    double early = 0;
    for (double t = 0; t < 0.08 && early == 0; t += 0.0005) if (loud (t) > top - 3) early = t;
    std::cout << "    opens to within 3 dB " << 1000 * early << " ms after the stroke, most at " << 1000 * when << " ms, " << top - loud (stroke - 0.01) << " dB down before the next beat\n";
    CHECK (early < 0.015);

    // In time
    for (const auto& s : songs())
        for (const double beats : { 1.0, 0.25 })
        {
            const auto tone = sine (6000, 0.1, s.song.end, 48000);
            const auto out = through (*pedal (PedalType::Avanto, 48000, { { Speed, beats == 1 ? 0.5 : 1 }, { Peak, 0 } }, 2), tone, s.song.run (s.cut));
            CHECK_NEAR (s.name + ", every " + std::to_string (beats) + " beats, late by ms", lateness (out, s.song, beats, 0), 0, 1);
        }
}

TEST ("pedals_b", "Tuisku: every step starts on the beat, and a slice comes back as it was")
{
    enum { Depth, Speed, Shape, Swing, Blend };
    for (const auto& s : songs())
    {
        // Tremolo and gate on a constant, which shows the gain itself
        auto flat = silence (s.song.end, 48000);
        for (auto* x : { &flat.l, &flat.r, &flat.clean }) std::fill (x->begin(), x->end(), 0.1f);
        const auto wave = through (*pedal (PedalType::Tuisku, 48000, { { Speed, 0.5 } }, 0), flat, s.song.run (s.cut));
        CHECK_NEAR (s.name + ": tremolo late by ms", lateness (wave, s.song, 0.25, 0), 0, 1);

        for (const double swing : { 0.0, 1.0 })
        {
            const auto gate = through (*pedal (PedalType::Tuisku, 48000, { { Depth, 1 }, { Speed, 0.25 }, { Swing, swing } }, 2), flat, s.song.run (s.cut)); // eighths
            const float half = 0.5f * *std::max_element (gate.l.begin(), gate.l.end());
            double worst = 0;
            int steps = 0;
            for (std::size_t a = 2000; a < gate.size(); ++a)
                if (gate.l[a - 1] < half && gate.l[a] >= half && static_cast<double> (a) / 48000 > s.song.part (a).from + 0.03)
                {
                    // the nearest step of a pair that is one beat long, the second at a half or at three quarters
                    const double in = s.song.beat (a) - std::floor (s.song.beat (a)), second = swing > 0 ? 0.75 : 0.5;
                    double off = in < second ? (in < second - 0.2 ? in : in - second) : (in > 0.95 ? in - 1 : in - second);
                    off *= 60000 / s.song.tempo (a);
                    if (std::abs (off) > std::abs (worst)) worst = off;
                    ++steps;
                }
            CHECK (steps > 8);
            CHECK_NEAR (s.name + (swing > 0 ? ": gate with swing" : ": gate") + ", the latest of " + std::to_string (steps) + " steps, ms", worst, 0.5, 0.5);
        }

        // Stutter on noise, in which every sample is different: a group of four sixteenths is one played and three repeats
        const auto hiss = noise (0.05, s.song.end, 48000);
        const auto out = through (*pedal (PedalType::Tuisku, 48000, { { Depth, 1 } }, 1), hiss, s.song.run (s.cut));
        double farthest = 0, error = 0;
        int repeats = 0;
        std::size_t caught = 0;
        for (std::size_t a = 1; a < out.size(); ++a)
        {
            const double was = s.song.beat (a - 1) * 4 + 1e-6, now = s.song.beat (a) * 4 + 1e-6;
            const auto step = static_cast<long> (std::floor (now));
            if (step == static_cast<long> (std::floor (was)) && a > 1) continue;
            if (step % 4 == 0) { caught = now - static_cast<double> (step) < 0.01 ? a : 0; continue; }
            if (caught == 0 || a + 2400 > out.size() || step != static_cast<long> (std::floor (was)) + 1) continue;
            // Which shift of the input is it? Within two samples of the one it should be.
            double best = 1e9;
            int shift = 99;
            for (int d = -3; d <= 3; ++d)
            {
                double e = 0;
                for (std::size_t i = 200; i < 2200; ++i) e = std::max<double> (e, std::abs (out.l[a + i] - hiss.l[caught + i + static_cast<std::size_t> (d + 3) - 3]));
                if (e < best) { best = e; shift = d; }
            }
            farthest = std::max (farthest, std::abs (shift) / 48.0);
            error = std::max (error, best);
            ++repeats;
        }
        CHECK (repeats > 10);
        CHECK_NEAR (s.name + ": stutter, " + std::to_string (repeats) + " repeats, farthest off in ms", farthest, 0, 0.05);
        CHECK_NEAR (s.name + ": stutter, difference from what was played", error, 0, 1e-6);
    }

    // With the host stopped it runs on at the last tempo.
    {
        const Song stops { { { 0, 0, 120, 120 }, { 2, 0, 120, 120, false } }, 8 };
        Song expected = stops;
        expected.parts[1] = { 2, 4, 120, 120 };
        auto flat = silence (8, 48000);
        std::fill (flat.l.begin(), flat.l.end(), 0.1f);
        CHECK_NEAR ("stopped: tremolo late by ms", lateness (through (*pedal (PedalType::Tuisku, 48000), flat, stops.run()), expected, 0.25, 2), 0, 1);
    }
    // Depth at nothing leaves the sound alone, and fully up the gate is silent between the steps.
    const auto& in = riff().after;
    CHECK_NEAR ("tremolo without depth, change in dB", levelChange (in, through (*pedal (PedalType::Tuisku, 48000, { { Depth, 0 } }, 0), in)), 0, 0.001);
    auto flat = silence (1, 48000);
    std::fill (flat.l.begin(), flat.l.end(), 0.1f);
    const auto shut = through (*pedal (PedalType::Tuisku, 48000, { { Depth, 1 }, { Shape, 0.2 } }, 2), flat);
    CHECK (*std::min_element (shut.l.begin(), shut.l.end()) == 0.0f);
}

TEST ("pedals_b", "Revontuli: deep notches that move, wide, with the bottom in place")
{
    enum { Speed, Depth, Feedback, Colour, Blend };
    for (const int mode : { 0, 1 })
    {
        const std::string which = mode == 0 ? "phaser" : "flanger";
        // Standing still, and without feedback, it is a row of notches
        std::vector<double> gains;
        for (double hz = 200; hz < 8000; hz *= 1.015) gains.push_back (gainAt (PedalType::Revontuli, { { Depth, 0 }, { Feedback, 0 } }, hz, 48000, mode));
        int notches = 0;
        double deepest = 0;
        for (std::size_t i = 1; i + 1 < gains.size(); ++i)
            if (gains[i] < gains[i - 1] && gains[i] < gains[i + 1] && gains[i] < -8) { ++notches; deepest = std::min (deepest, gains[i]); }
        std::cout << "    " << which << ": " << notches << " notches from 200 Hz to 8 kHz, the deepest " << deepest << " dB\n";
        CHECK (notches >= (mode == 0 ? 2 : 8));
        CHECK (deepest < -15);
        for (const double hz : { 35., 50., 80. }) CHECK_NEAR (which + ", " + std::to_string (static_cast<int> (hz)) + " Hz, dB", gainAt (PedalType::Revontuli, {}, hz, 48000, mode), 0, 1.6);

        // Moving: the level of a 1 kHz tone follows the slow wave, a quarter of a turn apart on the two sides
        auto in = sine (1000, 0.1, 20, 48000);
        const auto y = through (*pedal (PedalType::Revontuli, 48000, {}, mode), in);
        double low = 0, high = -200;
        for (double t = 0; t < 19.9; t += 0.05)
        {
            const double g = measure::rmsDb (measure::Signal (y.l).subspan (at (t, 48000), 2400));
            low = std::min (low, g);
            high = std::max (high, g);
        }
        CHECK_NEAR (which + ", how far a 1 kHz tone rises and falls, dB", high - low, 20, 14);
        const auto& mono = riff().before;
        const auto wide = through (*pedal (PedalType::Revontuli, 48000, {}, mode), mono);
        CHECK_NEAR (which + ", likeness of the sides over 300 Hz for a mono riff", likeness (wide, 300, 6000), 0.6, 0.3);
        CHECK_NEAR (which + ", level of the riff under 120 Hz, dB", band (wide, 25, 120) - band (mono, 25, 120), 0, 1.6);
    }
}

/** Where `sound` comes back in `out`, in samples after it was played: the best likeness within `reach` of `expected`. */
static double foundLate (const Buffer& in, const Buffer& out, std::size_t start, std::size_t length, double expected, int reach)
{
    double best = -1;
    int place = 0;
    std::vector<double> found (static_cast<std::size_t> (2 * reach + 1));
    for (int d = -reach; d <= reach; ++d)
    {
        double sum = 0;
        for (std::size_t i = 0; i < length; ++i) sum += static_cast<double> (in[start + i]) * out[start + i + static_cast<std::size_t> (std::lround (expected) + d)];
        found[static_cast<std::size_t> (d + reach)] = sum;
        if (sum > best) { best = sum; place = d; }
    }
    if (std::abs (place) == reach) return 1e9;
    const auto i = static_cast<std::size_t> (place + reach);
    const double a = found[i - 1], b = found[i], c = found[i + 1];
    return std::round (expected) + place + 0.5 * (a - c) / (a - 2 * b + c);
}

TEST ("pedals_b", "Kaiku: echoes on the beat, darker each time, and behind the playing")
{
    enum { Time, Repeats, Tone, Drift, Duck, Blend };
    const std::array names { "1/32", "1/16", "1/8 triplet", "dotted 1/16", "1/8", "1/4 triplet", "dotted 1/8", "1/4", "1/2 triplet", "dotted 1/4", "1/2", "dotted 1/2", "a bar" };
    const std::array beats { 0.125, 0.25, 1.0 / 3, 0.375, 0.5, 2.0 / 3, 0.75, 1.0, 4.0 / 3, 1.5, 2.0, 3.0, 4.0 };
    const auto burst = [] (double when, double seconds, int rate)
    {
        auto s = silence (seconds, rate);
        const auto n = sine (0, 0, 0.03, rate);
        Rng rng (6);
        double low = 0;
        for (std::size_t i = 0; i < n.size(); ++i) { low += 0.2 * (0.3 * rng.gaussian() - low); s.l[at (when, rate) + i] = static_cast<float> (low); }
        s.r = s.clean = s.l;
        return s;
    };
    double worst = 0;
    for (const int rate : { 44100, 48000, 96000 })
        for (std::size_t k = 0; k < beats.size(); ++k)
        {
            const double seconds = beats[k] * 60 / 108;
            const auto in = burst (0.5, seconds + 0.8, rate);
            const auto out = through (*pedal (PedalType::Kaiku, rate, { { Time, static_cast<double> (k) / 12 }, { Blend, 1 }, { Repeats, 0 } }), in);
            const double ms = 1000 * (foundLate (in.l, out.l, at (0.5, rate), at (0.03, rate), seconds * rate, 200) / rate - seconds);
            if (std::abs (ms) > std::abs (worst)) worst = ms;
            if (rate == 48000) std::cout << "    " << names[k] << ": " << ms << " ms off\n";
        }
    CHECK_NEAR ("worst of all divisions at three rates, with the default drift, ms", worst, 0, 1);
    for (const double knob : { 0.0, 0.5, 1.0 })
    {
        const double seconds = 0.025 * std::pow (80, knob);
        const auto in = burst (0.5, seconds + 0.8, 48000);
        const auto out = through (*pedal (PedalType::Kaiku, 48000, { { Time, knob }, { Blend, 1 }, { Repeats, 0 }, { Drift, 0 } }, 1), in);
        CHECK_NEAR ("free, " + std::to_string (seconds) + " s, ms off", 1000 * (foundLate (in.l, out.l, 24000, 1440, seconds * 48000, 200) / 48000 - seconds), 0, 0.2);
    }

    // While the tempo moves and the song jumps: a burst that is played on a beat comes back three quarters of a beat later.
    for (const auto& s : songs())
    {
        double off = 0;
        for (double when = 0.6; when < s.song.end - 1.2; when += 0.77)
        {
            const auto in = burst (when, s.song.end, 48000);
            const auto start = at (when, 48000);
            double passed = 0;
            std::size_t then = start;
            for (; passed < 0.75; ++then) passed += s.song.tempo (then) / 60 / 48000;
            bool jumpsTempo = false; // the echo of a note from before a new tempo has no right place
            for (const auto& p : s.song.parts) jumpsTempo = jumpsTempo || (at (p.from, 48000) >= start && at (p.from, 48000) <= then && p.from > 0 && s.song.tempo (at (p.from, 48000) - 1) != p.bpm);
            if (jumpsTempo) continue;
            const auto out = through (*pedal (PedalType::Kaiku, 48000, { { Blend, 1 }, { Repeats, 0 } }), in, s.song.run (s.cut));
            const double ms = (foundLate (in.l, out.l, start, 1440, static_cast<double> (then - start), 400) - static_cast<double> (then - start)) / 48;
            if (std::abs (ms) > std::abs (off)) off = ms;
        }
        CHECK_NEAR (s.name + ": echo off by ms", off, 0, 1);
    }

    // Each echo is weaker, darker and thinner than the one before, and they change sides.
    {
        const auto in = burst (0.1, 3, 48000);
        const auto out = through (*pedal (PedalType::Kaiku, 48000, { { Blend, 1 }, { Repeats, 0.5 }, { Drift, 0 } }), in);
        std::vector<double> loud, bright, lean;
        for (int k = 1; k <= 3; ++k)
        {
            const double t = 0.1 + k * 0.75 * 60 / 108;
            Sound one = silence (0.05, 48000);
            for (std::size_t i = 0; i < one.size(); ++i) { one.l[i] = out.l[at (t, 48000) + i]; one.r[i] = out.r[at (t, 48000) + i]; }
            loud.push_back (level (one));
            bright.push_back (band (one, 3000, 8000) - band (one, 300, 1500));
            lean.push_back (measure::rmsDb (one.l) - measure::rmsDb (one.r));
        }
        std::cout << "    three echoes: " << loud[0] << ", " << loud[1] << ", " << loud[2] << " dBFS; highs over middle " << bright[0] << ", " << bright[1] << ", " << bright[2] << " dB; left over right " << lean[0] << ", " << lean[1] << ", " << lean[2] << " dB\n";
        CHECK (loud[1] < loud[0] - 5 && loud[2] < loud[1] - 5);
        CHECK (bright[1] < bright[0] - 4 && bright[2] < bright[1] - 4);
        CHECK (lean[0] > 4 && lean[1] < -4 && lean[2] > 4);
    }

    // The untouched sound is untouched, to the bit until the first echo comes, and the echo only adds to it.
    const auto& in = riff().after;
    const auto normal = through (*pedal (PedalType::Kaiku, 48000), in), wet = through (*pedal (PedalType::Kaiku, 48000, { { Blend, 1 } }), in);
    const auto first = at (0.75 * 60 / 108, 48000) - 200;
    CHECK (std::equal (in.l.begin(), in.l.begin() + static_cast<std::ptrdiff_t> (first), normal.l.begin()));
    double error = 0;
    for (std::size_t i = 0; i < in.size(); ++i) error = std::max<double> (error, std::abs (normal.l[i] - in.l[i] - std::pow (0.6, 1.5) * wet.l[i]));
    CHECK_NEAR ("the default is the untouched sound plus echoes, largest error", error, 0, 1e-5);

    // Ducking: under the riff the echoes step back, after it they return.
    const auto loud = through (*pedal (PedalType::Kaiku, 48000, { { Blend, 1 }, { Duck, 0 } }), in);
    const double during = level (wet, 1, 4) - level (loud, 1, 4), after = level (wet, 4.9) - level (loud, 4.9);
    CHECK_NEAR ("echoes under the riff at the default duck, dB", during, -4.5, 2);
    CHECK_NEAR ("almost half a second after it", after, 0, 1.5);

    // With the repeats fully up they stay, and do not grow without end.
    {
        auto in20 = silence (20, 48000);
        const auto hiss = noise (0.3, 10, 48000);
        std::copy (hiss.l.begin(), hiss.l.end(), in20.l.begin());
        in20.r = in20.clean = in20.l;
        const auto out = through (*pedal (PedalType::Kaiku, 48000, { { Blend, 1 }, { Repeats, 1 }, { Duck, 0 } }), in20);
        std::cout << "    repeats fully up: noise at " << level (in20, 0, 10) << " dBFS gives " << level (out, 8, 10) << ", then " << level (out, 11, 12) << " after 1 s and " << level (out, 19, 20) << " after 9 s\n";
        CHECK (level (out, 8, 10) < 3);
        CHECK (level (out, 19, 20) < level (out, 11, 12));
        CHECK (level (out, 19, 20) > -40);
    }
}

TEST ("pedals_b", "Usva: a dense dark room without a ring, and a sound that stands still")
{
    enum { Size, Decay, Tone, Delay, Blend };
    // One click in a room that is heard alone: how long, how dense, and whether one tone outlives the others
    struct Room { double size, decay, dense; };
    for (const auto& room : { Room { 0, 0, 0.014 }, { 0.45, 0.4, 0.05 }, { 1, 0.4, 0.2 }, { 1, 0.7, 0.11 } })
    {
        const double wanted = 0.2 * std::exp2 (6.6 * room.decay), length = 1.4 * wanted + 0.3;
        const std::string name = "size " + std::to_string (room.size).substr (0, 4) + ", decay " + std::to_string (room.decay).substr (0, 4) + ": ";
        std::vector<double> falls;
        for (const int rate : { 48000, 44100, 192000 })
        {
            if (rate != 48000 && room.decay != 0.4) continue;
            const auto x = answer (*pedal (PedalType::Usva, rate, { { Size, room.size }, { Decay, room.decay }, { Delay, 0 }, { Blend, 1 } }), rate, length);
            falls.push_back (fallTime (x, rate, 1000, 2000));
            if (rate != 48000) continue;
            auto hiss = noise (0.1, length, rate).l;
            for (std::size_t i = 0; i < hiss.size(); ++i) hiss[i] *= static_cast<float> (std::pow (10, -3.0 * static_cast<double> (i) / rate / wanted));
            const double window = std::min (1.0, 0.4 * wanted), ring = ringing (x, rate, 0.6 * wanted, window), plain = ringing (hiss, rate, 0.6 * wanted, window);
            if (room.decay > 0) CHECK_NEAR (name + "seconds to fall by 60 dB at 500 Hz to 1 kHz, against " + std::to_string (wanted), fallTime (x, rate, 500, 1000) / wanted, 1, 0.12);
            if (room.decay > 0) CHECK_NEAR (name + "and at 2 to 4 kHz, share of that", fallTime (x, rate, 2000, 4000) / wanted, 0.55, 0.15);
            CHECK_NEAR (name + "ms until it is as dense as noise", 1000 * denseAfter (x, rate), 0, 1000 * room.dense);
            std::cout << "    " << name << "strongest tone " << ring << " dB over its neighbours, in noise " << plain << "\n";
            CHECK (ring < plain + 2);
        }
        for (const double x : falls) CHECK_NEAR (name + "the same fall at every rate, share", x / falls[0], 1, 0.1);
    }

    // The untouched sound is untouched: to the bit until the first reflection, and then the room only adds to it.
    const auto& in = riff().after;
    const auto normal = through (*pedal (PedalType::Usva, 48000), in), wet = through (*pedal (PedalType::Usva, 48000, { { Blend, 1 } }), in);
    CHECK (std::equal (in.l.begin(), in.l.begin() + 300, normal.l.begin()));
    double error = 0;
    for (std::size_t i = 0; i < in.size(); ++i) error = std::max<double> (error, std::abs (normal.l[i] - in.l[i] - std::pow (0.5, 1.5) * wet.l[i]));
    CHECK_NEAR ("the default is the untouched sound plus the room, largest error", error, 0, 1e-5);
    CHECK_NEAR ("the room under the riff at the default, dB", level (wet) + db (std::pow (0.5, 1.5)) - level (in), -10, 3);
    CHECK (band (wet, 25, 70) - band (in, 25, 70) < -8);
    CHECK_NEAR ("likeness of the sides of the room alone", likeness (wet, 300, 6000), 0, 0.25);

    // Frozen while it plays on: what rang at that moment stays as it is, and nothing is added. Then it is let go.
    {
        auto longer = in;
        for (auto* x : { &longer.l, &longer.r, &longer.clean }) x->resize (48000 * 34, 0.0f);
        Run run;
        run.turns = { { 96000, 5, 1.0f }, { 48000 * 30, 5, 0.0f } };
        const auto out = through (*pedal (PedalType::Usva, 48000, { { Blend, 1 } }), longer, run);
        const double first = level (out, 5, 7);
        std::cout << "    frozen: " << first - level (in) << " dB re the riff\n";
        for (const double t : { 7., 12., 20., 28. }) CHECK_NEAR ("frozen for " + std::to_string (static_cast<int> (t) - 2) + " s, change in dB", level (out, t, t + 2) - first, 0, 1);
        CHECK_NEAR ("let go, a second later, dB", level (out, 31, 31.5) - first, -45, 15);

        // Switched on in silence it catches the first thing that is played, and then no more.
        const auto caught = through (*pedal (PedalType::Usva, 48000, { { Blend, 1 } }, 1), longer);
        CHECK_NEAR ("caught at the start: 20 s later, change in dB", level (caught, 27, 29) - level (caught, 5, 7), 0, 1);
        CHECK (level (caught, 5, 7) > level (in) - 12);
        auto again = longer;
        for (auto i = at (10, 48000); i < at (14, 48000); ++i) again.l[i] = again.r[i] = again.clean[i] = in.l[i - at (10, 48000)];
        const auto held = through (*pedal (PedalType::Usva, 48000, { { Blend, 1 } }, 1), again);
        CHECK_NEAR ("and what is played later does not get in, dB", level (held, 20, 22) - level (caught, 20, 22), 0, 0.001);

        // Three minutes on. A small loss is made up for by the slow levelling at first, so a short wait does not show it.
        auto p = pedal (PedalType::Usva, 48000, { { Blend, 1 } }, 1);
        Sound second = longer;
        for (auto* x : { &second.l, &second.r, &second.clean }) x->resize (48000 * 10);
        const double soon = level (through (*p, second), 8, 10);
        const auto nothing = silence (10, 48000);
        Sound late;
        for (int k = 0; k < 18; ++k) late = through (*p, nothing);
        CHECK_NEAR ("frozen for three minutes, change in dB", level (late, 8, 10) - soon, 0, 1);
    }
}
