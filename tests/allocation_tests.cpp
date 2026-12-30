#include "AllocationCounter.h"
#include "Play.h"
#include "Test.h"
#include "measure/Measure.h"
#include <algorithm>
#include <array>
#include <cmath>

using namespace tkt;

TEST ("allocation", "the counter notices an allocation")
{
    int seen = 0;
    {
        const AllocationCounter counter;
        auto* p = new std::vector<int> (100);
        seen = counter.count();
        delete p;
        CHECK (counter.count() > seen);
    }
    CHECK (seen >= 2);
}

TEST ("allocation", "the engine never allocates on the audio thread")
{
    for (const auto mode : { Engine::Mode::Instrument, Engine::Mode::Effect })
    {
        const auto e = createEngine (mode);
        e->prepare (48000, 256);
        std::vector<float> l (1000), r (1000);
        Rng rng (5);
        int total = 0;
        {
            const AllocationCounter counter;
            for (int block = 0; block < 5000; ++block)
            {
                const int n = static_cast<int> (rng.uniform() * 1000); // also 0, and more than prepared
                playRandomly (*e, rng, n);
                e->process (l.data(), r.data(), n, {});
                if (block % 1000 == 999) e->reset (static_cast<std::uint64_t> (block));
            }
            total = counter.count();
        }
        CHECK_NEAR ("allocations in 5000 blocks", total, 0, 0);
        CHECK (e->droppedEvents() == 0);
    }
}

namespace {
/** Every stroke and every release that the strings get. */
struct Ringing : PerformanceObserver
{
    void played (Part p, std::int64_t, const Stroke& s) noexcept override { on[static_cast<std::size_t> (p)][s.string] = true; ++strokes; }
    void released (Part p, std::int64_t, const Release& r) noexcept override { on[static_cast<std::size_t> (p)][r.string] = false; }
    int count() const
    {
        int n = 0;
        for (const auto& p : on) n += static_cast<int> (std::count (p.begin(), p.end(), true));
        return n;
    }
    std::array<std::array<bool, kMaxStrings>, kNumParts> on {};
    int strokes = 0;
};

/** Of the pedals that have no sharp edges in their own sound, which could be taken for a click. */
BoardOrder randomBoard (Rng& rng, bool ofBass)
{
    BoardOrder b;
    for (const auto type : { PedalType::Routa, PedalType::Paine, PedalType::Avanto, PedalType::Napa, PedalType::Kaiku, PedalType::Usva })
        if (rng.uniform() < 0.4f) b.pedals[static_cast<std::size_t> (b.count++)] = { type, ofBass ? 2 : 1 }; // no pedal stands on both boards
    b.beforeAmp = static_cast<int> (rng.uniform() * static_cast<float> (b.count + 1));
    return b;
}
}

TEST ("allocation", "1000 changes of kinds, takes, lock, riffs and boards during a riff: nothing allocated, clicked, stuck, lost or broken")
{
    std::vector<TextError> errors;
    const std::string head = "format: 1\nname: T\nbpm: 160\nmeter: 4/4\nbars: 1\ntuning: standard\nroot: C#1\ntype: ";
    const auto one = parseRiff (head + "riff\n\n1.1.0 9 0 d 0.9 0.5 0.6\n1.1.480 9 0 u 0.9 0.5 0.5\n1.2.0 9 5 d 0 1 0.7\n1.2.0 8 5 d 0 1 0.7\n1.3.0 9 1 d 0.3 2 0.7\n", errors);
    const auto two = parseRiff (head + "riff\n\n1.1.0 9 3 d 0 1 0.9\n1.2.0 8 2 d 0.5 1 0.6\n1.3.0 7 2 u 0 2 0.7\n", errors);
    const auto line = parseRiff (head + "bass\n\n1.1.0 5 2 d 0 2 0.7\n1.3.0 4 3 d 0 2 0.7\n", errors);
    CHECK (one && two && line);
    if (! one || ! two || ! line) return;

    // The same notes twice, the second time with the changes.
    for (const bool changing : { false, true })
    {
        const auto e = createEngine (Engine::Mode::Instrument);
        e->prepare (48000, 256);
        Ringing strings;
        e->setObserver (&strings);
        e->setRiff (&*one, &*line);
        const int latency = e->latencySamples();
        Rng notes (31), rng (77);
        std::vector<float> l, r, blockL (256), blockR (256);
        int allocated = 0, bad = 0, changes = 0;
        for (int block = 0; block < 6000; ++block) // 32 s
        {
            if (changing && block % 6 == 5)
            {
                ++changes;
                const auto choose = [&] (ParamId p) { e->setParam (p, std::floor (rng.uniform() * static_cast<float> (paramInfo (p).steps))); };
                switch (static_cast<int> (rng.uniform() * 12))
                {
                    case 0:
                    {
                        const auto* bass = rng.uniform() < 0.5f ? &*line : nullptr; // one after the other, or each compiler plays something else
                        const auto* guitar = rng.uniform() < 0.1f ? nullptr : rng.uniform() < 0.5f ? &*one : &*two;
                        e->setRiff (guitar, bass);
                        break;
                    }
                    case 1: e->setBoard (BoardKind::Guitar, randomBoard (rng, false)); break;
                    case 2: e->setBoard (BoardKind::Bass, randomBoard (rng, true)); break;
                    case 3:
                    {
                        Impulse i;
                        i.l.assign (400, 0.0f);
                        i.l[0] = 1;
                        i.l[static_cast<std::size_t> (rng.uniform() * 399)] = 0.5f;
                        e->setOwnCabinet (i);
                        break;
                    }
                    default:
                    {
                        const AllocationCounter counter;
                        constexpr std::array kinds { ParamId::AmpModel, ParamId::CabModel, ParamId::GuitarTakes, ParamId::BassLock, ParamId::GuitarPickup,
                                                     ParamId::BassAmp, ParamId::BassHand, ParamId::MachineOctave };
                        choose (kinds[static_cast<std::size_t> (rng.uniform() * static_cast<float> (kinds.size()))]);
                        if (rng.uniform() < 0.2f) e->setParam (ParamId::MachineLevel, rng.uniform());
                        allocated += counter.count();
                    }
                }
            }
            const AllocationCounter counter;
            if (block % 375 == 0) // another riff key every two seconds, before the last one is let go
            {
                e->noteOn (static_cast<int> (notes.uniform() * 256), Engine::kRiffHome + block / 375 % 5, 1.0f);
                if (block > 0) e->noteOff (255, Engine::kRiffHome + (block / 375 - 1) % 5);
            }
            if (block % 80 == 40) e->noteOn (0, 40 + block / 80 % 7, notes.uniform());
            if (block % 80 == 70) e->noteOff (0, 40 + block / 80 % 7);
            if (block % 500 == 250) e->pressure (0, notes.uniform());
            e->process (blockL.data(), blockR.data(), 256, { 160, block * 256 * 160 / (60.0 * 48000), true });
            allocated += counter.count();
            for (const float v : blockL) bad += ! std::isfinite (v);
            l.insert (l.end(), blockL.begin(), blockL.end());
            r.insert (r.end(), blockR.begin(), blockR.end());
        }
        // The sound is so distorted that some of its own edges count as breaks: 7 to 115 in 40 such runs, 22 without any
        // change. A click of ours comes at the same time after each change that makes it, and theirs come at any time.
        constexpr int apart = 6 * 256;
        std::array<int, 12> after {};
        int breaks = 0;
        for (const auto* side : { &l, &r })
            for (const auto& c : measure::clicks (*side, 48000))
            {
                const int sample = static_cast<int> (std::lround (c.seconds * 48000));
                ++after[static_cast<std::size_t> ((sample + 256) % apart * 12 / apart)];
                ++breaks;
            }
        CHECK_NEAR (changing ? "with 1000 changes: allocations" : "without changes: allocations", allocated, 0, 0);
        CHECK (bad == 0 && e->droppedEvents() == 0 && e->latencySamples() == latency && changes == (changing ? 1000 : 0));
        std::cout << "    strokes " << strings.strokes << ", peak " << measure::samplePeakDb (l) << " dBFS, breaks in the wave " << breaks << "\n";
        if (changing)
        {
            const double each = breaks / 12.0;
            CHECK_NEAR ("most breaks at one time after a change", *std::max_element (after.begin(), after.end()), 0, each + 4 * std::sqrt (each) + 3); // one break often counts left and right
        }

        for (int key = 0; key < Engine::kRiffKeys; ++key) e->noteOff (0, key);
        for (int key = 40; key < 47; ++key) e->noteOff (0, key);
        for (int i = 0; i < 20; ++i) e->process (blockL.data(), blockR.data(), 256, {});
        CHECK_NEAR ("strings still held at the end", strings.count(), 0, 0);
    }
}
