#include "Play.h"
#include "Test.h"
#include "render/Render.h"
#include <algorithm>

using namespace tkt;

static Riff neutral()
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (readFile (TKT_TEST_DATA "/neutral.riff"), errors);
    for (const auto& e : errors) std::cout << describe (e, "neutral.riff") << "\n";
    return riff.value();
}

static std::string bytes (int rate, int block, std::uint64_t seed)
{
    const auto e = createEngine (Engine::Mode::Instrument);
    const auto a = render (*e, neutral(), {}, { rate, block, seed, 1.0 });
    return wavBytes (a.output) + wavBytes ({ rate, { a.strings } });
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
    const auto riff = neutral();
    double firstLoudness = 0;
    for (const int rate : { 44100, 48000, 96000, 192000 })
    {
        const RenderSettings s { rate, 128, 1, 2.0 };
        const auto e = createEngine (Engine::Mode::Instrument);
        const auto a = render (*e, riff, {}, s);
        const auto r = analyse (a, riff, s);
        CHECK (a.droppedEvents == 0);
        CHECK (r.notes.size() == 11 && r.gaps.size() == 6);
        int pitched = 0;
        double worst = 0;
        for (const auto& n : r.notes)
            if (n.cents) { ++pitched; worst = std::max (worst, std::abs (*n.cents)); }
        CHECK (pitched == 9); // all but the power chord
        CHECK_NEAR (std::to_string (rate) + " Hz, worst pitch error, cents", worst, 0, 1);
        // The placeholder's tight mute falls by e every 0.12 s, which is 7.24 dB in 0.1 s.
        CHECK_NEAR ("tight mute at 0.1 s, dB", r.notes[1].decay.at100ms.value_or (99), -7.24, 0.25);
        CHECK (std::all_of (r.gaps.begin(), r.gaps.end(), [] (const auto& g) { return g.db < -60; }));
        CHECK (r.loudness.has_value());
        if (rate == 44100) firstLoudness = r.loudness.value_or (0);
        CHECK_NEAR ("loudness, LUFS, against 44100 Hz", r.loudness.value_or (0), firstLoudness, 0.1);
    }
}
