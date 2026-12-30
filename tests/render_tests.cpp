#include "Play.h"
#include "Test.h"
#include "render/Render.h"
#include <algorithm>

using namespace tkt;

static Riff readRiff (const std::string& name)
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (readFile (TKT_TEST_DATA "/" + name), errors);
    for (const auto& e : errors) std::cout << describe (e, name) << "\n";
    return riff.value();
}

static Session guitarOnly() { return makeSession (readRiff ("neutral.riff"), {}, {}, 1); }

static Session wholeBand()
{
    std::vector<TextError> errors;
    const auto drums = parseDrums (readFile (TKT_TEST_DATA "/neutral.drums"), errors);
    for (const auto& e : errors) std::cout << describe (e, "neutral.drums") << "\n";
    return makeSession (readRiff ("neutral.riff"), readRiff ("neutral-bass.riff"), drums.value(), 1);
}

/** The strokes of one take. */
static std::vector<PlayedEvent> strokesOf (const Rendered& a, Part p)
{
    std::vector<PlayedEvent> out;
    for (const auto& e : a.played[static_cast<std::size_t> (p)]) if (! e.isRelease) out.push_back (e);
    return out;
}

static std::string bytes (int rate, int block, std::uint64_t seed)
{
    const auto e = createEngine (Engine::Mode::Instrument);
    const auto a = render (*e, wholeBand(), {}, { rate, block, seed, 1.0 });
    std::string all = wavBytes (a.output);
    for (const auto& s : a.strings) all += wavBytes ({ rate, { s } });
    return all;
}

TEST ("repeatability", "the same seed gives the same bytes, at any block size")
{
    for (const int rate : { 44100, 48000, 96000, 192000 })
    {
        const auto reference = bytes (rate, 128, 1);
        CHECK (bytes (rate, 128, 1) == reference);
        for (const int block : { 16, 2048, 1, 333 }) CHECK (bytes (rate, block, 1) == reference);
        CHECK (bytes (rate, 128, 2) != reference);
        std::cout << "    " << rate << " Hz: " << reference.size() << " bytes compared at blocks 1, 16, 128, 333 and 2048\n";
    }
}

TEST ("repeatability", "live notes and strums do not depend on the block size")
{
    const auto play = [] (int block)
    {
        struct Note { int time, note; float velocity; };
        std::vector<Note> notes; // velocity below 0 lets go, above 1 strums
        Rng rng (4);
        for (int i = 0; i < 400; ++i)
            notes.push_back ({ i * 480 + static_cast<int> (rng.uniform() * 480), 25 + static_cast<int> (rng.uniform() * 60), rng.uniform() * 2.0f - 0.7f });

        const auto e = createEngine (Engine::Mode::Instrument);
        e->prepare (48000, block);
        std::vector<float> l (48000 * 5), r = l;
        std::size_t next = 0;
        for (int at = 0; at < static_cast<int> (l.size()); at += block)
        {
            const int n = std::min (block, static_cast<int> (l.size()) - at);
            for (; next < notes.size() && notes[next].time < at + n; ++next)
            {
                const auto& k = notes[next];
                if (k.velocity < 0) e->noteOff (k.time - at, k.note);
                else if (k.velocity > 1) e->strum (k.time - at, k.note % 2 == 0, 0.2f, 1.0f);
                else e->noteOn (k.time - at, k.note, k.velocity);
            }
            e->process (l.data() + at, r.data() + at, n, {});
        }
        return l;
    };
    const auto reference = play (128);
    for (const int block : { 16, 2048, 77 }) CHECK (play (block) == reference);
}

TEST ("render", "the neutral riff measures as it was written")
{
    const auto session = guitarOnly();
    double firstLoudness = 0;
    for (const int rate : { 44100, 48000, 96000, 192000 })
    {
        RenderSettings s;
        s.rate = rate;
        const auto e = createEngine (Engine::Mode::Instrument);
        const auto a = render (*e, session, {}, s);
        const auto r = analyse (a, session, s);
        CHECK (a.droppedEvents == 0);
        CHECK (r.notes.size() == 11 && r.gaps.size() == 6);
        int pitched = 0;
        double worst = 0;
        for (const auto& n : r.notes)
            if (n.cents) { ++pitched; worst = std::max (worst, std::abs (*n.cents)); }
        CHECK (pitched == 9); // all but the power chord
        CHECK_NEAR (std::to_string (rate) + " Hz, worst pitch error, cents", worst, 0, 3);
        // The brief's target for the string model. How exactly it is measured is checked in measure_tests.
        CHECK_NEAR ("tight mute at 0.1 s, dB", r.notes[1].decay.at100ms.value_or (99), -7, 2);
        CHECK (std::all_of (r.gaps.begin(), r.gaps.end(), [] (const auto& g) { return g.db < -60; }));
        CHECK (r.loudness.has_value());
        if (rate == 44100) firstLoudness = r.loudness.value_or (0);
        CHECK_NEAR ("loudness, LUFS, against 44100 Hz", r.loudness.value_or (0), firstLoudness, 0.1);
    }
}

TEST ("render", "two takes of a riff are two performances")
{
    auto riff = readRiff ("neutral.riff");
    for (const std::uint64_t seed : { 1, 2, 3 })
    {
        RenderSettings s;
        s.seed = seed;
        const auto session = makeSession (riff, {}, {}, 4);
        const auto e = createEngine (Engine::Mode::Instrument);
        const auto a = render (*e, session, {}, s);
        const auto r = analyse (a, session, s);
        const auto l = strokesOf (a, Part::GuitarLeft), q = strokesOf (a, Part::GuitarRight);
        CHECK (l.size() == q.size() && l.size() == session.guitar->events.size());
        CHECK (r.takes.has_value());
        if (! r.takes) return;

        int same = 0;
        for (std::size_t i = 0; i < l.size(); ++i) same += l[i].time == q[i].time && l[i].stroke.velocity == q[i].stroke.velocity;
        CHECK (same == 0);
        CHECK (a.strings[0] != a.strings[1]);
        const auto name = "seed " + std::to_string (seed);
        std::cout << "    " << name << ": correlation " << r.takes->correlation << ", best within 15 ms " << r.takes->bestCorrelation << ", widest " << r.takes->widestMs << " ms\n";
        CHECK (r.takes->bestCorrelation < 0.98);
        CHECK_NEAR (name + ", spread of left against right, ms", r.takes->spreadMs, 3, 1.5); // so it is not a fixed offset
        CHECK (r.takes->latestMs <= 12.1 && r.takes->widestMs <= 12.1);
    }
}

TEST ("render", "each time round the riff is played afresh")
{
    const auto session = makeSession (readRiff ("neutral.riff"), {}, {}, 2);
    const auto e = createEngine (Engine::Mode::Instrument);
    const auto l = strokesOf (render (*e, session, {}, {}), Part::GuitarLeft);
    int same = 0;
    for (std::size_t i = 0; i < l.size() / 2; ++i) same += l[i].time + 8 * 48000 == l[i + l.size() / 2].time;
    CHECK (l.size() == 22 && same <= 1);
}

TEST ("render", "the takes play alike at every sample rate")
{
    std::vector<double> first;
    for (const int rate : { 48000, 44100, 192000 })
    {
        RenderSettings s;
        s.rate = rate;
        const auto e = createEngine (Engine::Mode::Instrument);
        std::vector<double> seconds;
        for (const auto& k : strokesOf (render (*e, guitarOnly(), {}, s), Part::GuitarRight)) seconds.push_back (static_cast<double> (k.time) / rate);
        if (first.empty()) first = seconds;
        CHECK (seconds.size() == first.size());
        for (std::size_t i = 0; i < first.size(); ++i) CHECK (std::abs (seconds[i] - first[i]) < 5e-5);
    }
}

TEST ("render", "a part played alone is the part as it plays in the band")
{
    auto band = wholeBand();
    auto alone = band;
    alone.guitar.reset();
    alone.drums.reset();
    const auto e = createEngine (Engine::Mode::Instrument);
    const auto a = render (*e, band, {}, {});
    const auto b = render (*e, alone, {}, {});
    CHECK (a.strings[2] == b.strings[2] && measure::rmsDb (b.strings[2]) > -60);
    CHECK (a.parts[2].channels == b.parts[2].channels);
    CHECK (measure::rmsDb (b.strings[0]) <= measure::kFloorDb);
}

TEST ("render", "a macro of a preset sounds like its parameters, also when it is turned in the middle")
{
    std::vector<TextError> errors;
    const auto with = parsePreset ("format: 1\nname: A\namp_drive: 0.5\nped_napa_1_low: 0.5\nboard: napa.1 |\nmacro 1: Weight 0.5 | amp_drive 0.5 | ped_napa_1_low -1\n", errors);
    const auto turned = parsePreset ("format: 1\nname: B\namp_drive: 0.75\nped_napa_1_low: 0\nboard: napa.1 |\n", errors);
    CHECK (with && turned && errors.empty());
    if (! with || ! turned) return;
    const auto e = createEngine (Engine::Mode::Instrument);
    const auto play = [&] (const Preset& p, float macro, double at)
    {
        RenderSettings s;
        if (at >= 0) s.turns.push_back ({ at, findParam ("macro_1"), -1, macro });
        return render (*e, guitarOnly(), p, s).output.channels;
    };
    auto from = *with;
    from.values[static_cast<std::size_t> (ParamId::Macro1)] = 1;
    CHECK (play (from, 0, -1) == play (*turned, 0, -1));
    const auto later = play (*with, 1, 1.0), still = play (*with, 0, -1);
    CHECK (later != still && std::equal (still[0].begin(), still[0].begin() + 40000, later[0].begin()));
}

TEST ("render", "a pick position that is turned is where the next strokes fall")
{
    std::vector<TextError> errors;
    const auto rest = parsePreset ("format: 1\nname: A\npick_position: 0.2\n", errors), away = parsePreset ("format: 1\nname: B\npick_position: 0.8\n", errors);
    CHECK (rest && away && errors.empty());
    if (! rest || ! away) return;
    const auto e = createEngine (Engine::Mode::Instrument);
    const auto play = [&] (const Preset& p, double at)
    {
        RenderSettings s;
        if (at >= 0) s.turns.push_back ({ at, findParam ("pick_position"), -1, 0.8f });
        return render (*e, guitarOnly(), p, s).output.channels;
    };
    const auto still = play (*rest, -1), later = play (*rest, 1.0);
    CHECK (play (*rest, 0) == play (*away, -1));
    CHECK (later != still && std::equal (still[0].begin(), still[0].begin() + 40000, later[0].begin()));
}

TEST ("render", "parts that do not fit together are refused with a reason")
{
    const auto riff = readRiff ("neutral.riff"), bass = readRiff ("neutral-bass.riff");
    const auto refused = [&] (const Riff& g, const Riff& b)
    {
        try { makeSession (g, b, {}, 1); return std::string(); }
        catch (const std::exception& e) { std::cout << "    " << e.what() << "\n"; return std::string (e.what()); }
    };
    auto fast = bass; fast.bpm = 140;
    auto odd = bass; odd.bars = 3;
    CHECK (refused (riff, bass).empty());
    CHECK (! refused (riff, fast).empty());
    CHECK (! refused (riff, odd).empty());
    CHECK (! refused (riff, riff).empty());

    std::vector<TextError> errors;
    CHECK (! parseDrums ("format: 1\nname: D\ntype: drums\nmeter: 4/4\nbars: 1\n\n1.5.0 kick 1\n1.1.0 cowbell 1\n1.1.0 hat 2\n1.1 hat 1\n", errors));
    CHECK (errors.size() == 4 && errors[0].line == 7 && errors[1].line == 8 && errors[2].line == 9 && errors[3].line == 10);
}
