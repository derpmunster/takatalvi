#include "Play.h"
#include "Test.h"
#include "measure/Measure.h"
#include <algorithm>
#include <deque>

using namespace tkt;

TEST ("engine", "random playing gives no NaN and no runaway level at any rate")
{
    for (const int rate : { 44100, 48000, 96000, 192000 })
        for (const auto mode : { Engine::Mode::Instrument, Engine::Mode::Effect })
        {
            const auto e = createEngine (mode);
            e->prepare (rate, 512);
            Rng rng (static_cast<std::uint64_t> (rate));
            std::vector<float> l (512), r (512);
            double peak = 0;
            int bad = 0;
            for (int done = 0; done < 20 * rate;)
            {
                const int n = 1 + static_cast<int> (rng.uniform() * 512);
                playRandomly (*e, rng, n);
                if (mode == Engine::Mode::Effect)
                    for (int i = 0; i < n; ++i) l[static_cast<std::size_t> (i)] = r[static_cast<std::size_t> (i)] = 0.05f * rng.bipolar();
                e->process (l.data(), r.data(), n, {});
                for (int i = 0; i < n; ++i)
                    for (const float v : { l[static_cast<std::size_t> (i)], r[static_cast<std::size_t> (i)] })
                    {
                        if (! std::isfinite (v)) ++bad; else peak = std::max (peak, std::abs (static_cast<double> (v)));
                    }
                done += n;
            }
            CHECK_NEAR (std::to_string (rate) + " Hz, bad samples in 20 s", bad, 0, 0);
            CHECK (peak > 0.01 && peak < 10.0); // output gain may add 12 dB, and nine strings may ring
            CHECK (e->droppedEvents() == 0);

            if (mode == Engine::Mode::Instrument)
            {
                e->allNotesOff (0);
                for (int done = 0; done < rate; done += 512) e->process (l.data(), r.data(), 512, {});
                CHECK (measure::rmsDb (l) < -100);
            }
        }
}

TEST ("engine", "the lowest string at full force peaks near -12 dBFS and is in tune at every rate")
{
    for (const int rate : { 44100, 48000, 96000, 192000 })
    {
        const auto e = createEngine (Engine::Mode::Instrument);
        e->prepare (rate, 128);
        // The level and the tuning are promised for the strings, before the amp (CONTRACTS.md).
        std::vector<float> l (128), r = l, string, out;
        e->noteOn (0, 25, 1.0f);
        while (string.size() < static_cast<std::size_t> (rate))
        {
            e->process (l.data(), r.data(), 128, {});
            const float* x = e->partSignal (Part::GuitarLeft).strings;
            string.insert (string.end(), x, x + 128);
            out.insert (out.end(), l.begin(), l.end());
        }
        const auto settled = [rate] (const std::vector<float>& x) { return measure::Signal (x).subspan (static_cast<std::size_t> (rate) / 20); };
        const double wanted = Tuning::guitarStandard().frequency (0, 0);
        const auto hz = measure::pitch (settled (string), rate);
        CHECK (hz.has_value());
        CHECK_NEAR (std::to_string (rate) + " Hz, peak dBFS", measure::samplePeakDb (string), -12, 3);
        // 3 cents is the brief's own target. A stiff string sounds a little above its lowest partial.
        CHECK_NEAR ("cents", measure::cents (hz.value_or (1), wanted), 0, 3);
        // Through the amp the stretched partials pull the reading up. Open question, see LEDGER.md.
        std::cout << "    after the amp, cents: " << measure::cents (measure::pitch (settled (out), rate).value_or (1), wanted) << "\n";
    }
}

TEST ("engine", "a strum let go before it is finished leaves nothing ringing")
{
    const auto e = createEngine (Engine::Mode::Instrument);
    e->prepare (48000, 64);
    e->hand().setStrumMode (true);
    for (const int note : { 25, 32, 37 }) e->noteOn (0, note, 1.0f);
    e->strum (0, false, 0.0f, 1.0f);
    std::vector<float> l (48000), r = l;
    e->process (l.data(), r.data(), 64, {});
    for (const int note : { 25, 32, 37 }) e->noteOff (0, note);
    e->process (l.data(), r.data(), 48000, {});
    CHECK (measure::rmsDb (measure::Signal (l).subspan (24000)) < -100);
}

TEST ("engine", "a flood of notes is counted as dropped and never leaves one stuck")
{
    const auto e = createEngine (Engine::Mode::Instrument);
    e->prepare (48000, 64);
    for (int i = 0; i < 5000; ++i) e->noteOn (i % 64, 25 + i % 60, 1.0f);
    CHECK (e->droppedEvents() > 0);
    std::vector<float> l (48000), r = l;
    e->process (l.data(), r.data(), 64, {});
    e->allNotesOff (0);
    e->process (l.data(), r.data(), 48000, {});
    CHECK (measure::rmsDb (measure::Signal (l).subspan (24000)) < -100);
}

namespace {
/** Delays by a fixed number of samples, and says so. */
struct Late : Processor
{
    explicit Late (int samples) : late (samples) {}
    void prepare (double, int) override { l_.assign (static_cast<std::size_t> (late), 0.0f); r_ = l_; }
    void reset() noexcept override { std::fill (l_.begin(), l_.end(), 0.0f); r_ = l_; }
    void setParam (int, float) noexcept override {}
    void process (float* l, float* r, int n, const Context&) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            l_.push_back (l[i]); l[i] = l_.front(); l_.pop_front();
            r_.push_back (r[i]); r[i] = r_.front(); r_.pop_front();
        }
    }
    int latencySamples() const noexcept override { return late; }
    const int late;
    std::deque<float> l_, r_;
};

/** A click of 1 on every stroke, so that times can be read off. */
struct Impulse : StringInstrument
{
    void prepare (double, int) override {}
    void reset (std::uint64_t) noexcept override { next = 0; }
    void setTuning (const Tuning&) noexcept override {}
    void stroke (const Stroke&) noexcept override { next = 1; }
    void release (const Release&) noexcept override {}
    void process (float* mono, int n) noexcept override
    {
        std::fill_n (mono, n, 0.0f);
        if (n > 0) { mono[0] = next; next = 0; }
    }
    float next = 0;
};
}

TEST ("engine", "parts with different latencies stay together, and are late by what is reported")
{
    Engine::Models m;
    m.guitarLeft = std::make_unique<Impulse>();
    m.guitarRight = std::make_unique<Impulse>();
    m.bass = std::make_unique<Impulse>();
    m.left.cabinet = std::make_unique<Late> (100);
    m.right.cabinet = std::make_unique<Late> (100);
    m.bassRig = std::make_unique<Late> (30);
    m.master = std::make_unique<Late> (7);
    Engine e (std::move (m));

    struct Times : PerformanceObserver
    {
        void played (Part p, std::int64_t t, const Stroke&) noexcept override { at[static_cast<std::size_t> (p)] = t; }
        void released (Part, std::int64_t, const Release&) noexcept override {}
        std::array<std::int64_t, kNumParts> at {};
    } times;
    e.setObserver (&times);
    e.prepare (48000, 4096);
    CHECK (e.latencySamples() == 107 && e.partLatencySamples() == 100);

    std::vector<float> l (4096), r (4096);
    e.perform (Stroke {});
    e.performBass (Stroke {});
    e.process (l.data(), r.data(), 4096, {});
    for (const auto p : { Part::GuitarLeft, Part::GuitarRight, Part::Bass })
    {
        const auto signal = e.partSignal (p);
        const auto* side = p == Part::GuitarRight ? signal.r : signal.l;
        const auto found = std::max_element (side, side + 4096) - side;
        CHECK_NEAR ("part, samples late", static_cast<double> (found - times.at[static_cast<std::size_t> (p)]), 100, 0);
        const auto& mix = p == Part::GuitarRight ? r : l;
        CHECK (mix[static_cast<std::size_t> (times.at[static_cast<std::size_t> (p)] + 107)] > 0.5f);
    }
    // Hard left and hard right at full width, and the bass in the middle.
    const auto left = e.partSignal (Part::GuitarLeft), right = e.partSignal (Part::GuitarRight);
    CHECK (*std::max_element (left.r, left.r + 4096) == 0.0f && *std::max_element (right.l, right.l + 4096) == 0.0f);
}

TEST ("engine", "a note let go late never cuts off the next one on its string")
{
    struct Strings : PerformanceObserver
    {
        void played (Part p, std::int64_t, const Stroke&) noexcept override { ringing[static_cast<std::size_t> (p)] = true; }
        void released (Part p, std::int64_t, const Release&) noexcept override { ringing[static_cast<std::size_t> (p)] = false; }
        std::array<bool, kNumParts> ringing {};
    } strings;
    const auto e = createEngine (Engine::Mode::Instrument);
    e->prepare (48000, 6000);
    e->setObserver (&strings);
    std::vector<float> l (6000), r (6000);
    int cut = 0;
    e->noteOn (0, 25, 1.0f);
    for (int i = 0; i < 200; ++i) // fast repeats: up and down again at the same moment, both takes with their own lateness
    {
        e->process (l.data(), r.data(), 6000, {});
        cut += (! strings.ringing[0]) + (! strings.ringing[1]);
        e->noteOff (0, 25);
        e->noteOn (0, 25, 1.0f);
    }
    CHECK_NEAR ("notes cut off in 200 repeats of two takes", cut, 0, 0);
}
