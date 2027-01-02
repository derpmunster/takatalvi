#include "AllocationCounter.h"
#include "Play.h"
#include "Test.h"
#include "measure/Measure.h"
#include <tkt/BoardText.h>
#include <algorithm>
#include <bit>
#include <deque>
#include <functional>
#include <numbers>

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
struct Clicks : StringInstrument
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
    m.guitarLeft = std::make_unique<Clicks>();
    m.guitarRight = std::make_unique<Clicks>();
    m.bass = std::make_unique<Clicks>();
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

//============================================================================== the whole instrument
namespace {
constexpr std::size_t at (Part p) { return static_cast<std::size_t> (p); }

/** A model that is only a gain, and counts the samples it works for. */
struct Gain : Processor
{
    explicit Gain (float g, long* counter = nullptr) : gain (g), ran (counter) {}
    void prepare (double, int) override { ++prepared; }
    void reset() noexcept override {}
    void setParam (int index, float value) noexcept override { if (index == 2) model = value; }
    void process (float* l, float* r, int n, const Context&) noexcept override
    {
        if (ran != nullptr) *ran += n;
        for (int i = 0; i < n; ++i) { l[i] *= gain; r[i] *= gain; }
    }
    int latencySamples() const noexcept override { return 0; }
    float gain, model = -1;
    long* ran;
    int prepared = 0;
};

/** A quiet sine for every string that rings, and a list of all that it was told. */
struct Tones : MachineLayer
{
    void prepare (double rate, int) override { rate_ = rate; }
    void reset (std::uint64_t) noexcept override { rings = {}; phase_ = {}; level_ = {}; }
    void setTuning (const Tuning&) noexcept override {}
    void setKind (int k) noexcept override { kind = k; }
    void setParam (int index, float v) noexcept override { params[static_cast<std::size_t> (index)] = v; }
    void stroke (const Stroke& s) noexcept override { rings[s.string] = true; ++strokes; last = s; }
    void release (const Release& r) noexcept override { rings[r.string] = false; ++releases; }
    void bend (int string, float cents) noexcept override
    {
        ++bends;
        if (! rings[static_cast<std::size_t> (string)]) ++bendsOfSilence;
        highest = std::max (highest, cents);
        lowest = std::min (lowest, cents);
        lastCents = cents;
    }
    void process (float* mono, int n) noexcept override
    {
        ran += n;
        for (int i = 0; i < n; ++i)
        {
            float sum = 0;
            for (std::size_t s = 0; s < rings.size(); ++s)
            {
                level_[s] += 0.002f * ((rings[s] ? 0.1f : 0.0f) - level_[s]);
                phase_[s] += 200.0 * static_cast<double> (s + 1) / rate_;
                sum += level_[s] * static_cast<float> (std::sin (2 * std::numbers::pi * (phase_[s] - std::floor (phase_[s]))));
            }
            mono[i] = sum;
        }
    }
    std::array<bool, kMaxStrings> rings {};
    std::array<float, kNumParams> params {};
    Stroke last {};
    int strokes = 0, releases = 0, bends = 0, bendsOfSilence = 0, kind = -1;
    float highest = 0, lowest = 0, lastCents = 0;
    long ran = 0;

private:
    double rate_ = 48000;
    std::array<double, kMaxStrings> phase_ {};
    std::array<float, kMaxStrings> level_ {};
};

/** An instrument of such models, all within reach. */
struct Band
{
    explicit Band (int maxBlock = 512, double rate = 48000)
    {
        Engine::Models m;
        const auto strings = [this] (Part p) { auto s = std::make_unique<Tones>(); part[at (p)] = s.get(); return s; };
        m.guitarLeft = strings (Part::GuitarLeft);
        m.guitarRight = strings (Part::GuitarRight);
        m.bass = strings (Part::Bass);
        m.guitarInnerLeft = strings (Part::GuitarInnerLeft);
        m.guitarInnerRight = strings (Part::GuitarInnerRight);
        const std::array<Engine::GuitarChain*, 4> chains { &m.left, &m.right, &m.innerLeft, &m.innerRight };
        for (std::size_t i = 0; i < chains.size(); ++i)
        {
            auto layer = std::make_unique<Tones>();
            machine[i] = layer.get();
            chains[i]->machine = std::move (layer);
            for (const float g : { 1.0f, 0.5f, 0.25f, 1.0f }) chains[i]->amp.add (std::make_unique<Gain> (g, &ampRan));
        }
        m.bassRig.add (std::make_unique<Gain> (0.5f, &rigRan));
        m.bassRig.add (std::make_unique<Gain> (1.0f, &rigRan));
        engine = std::make_unique<Engine> (std::move (m));
        engine->prepare (rate, maxBlock);
        engine->setParam (ParamId::MasterAmount, 0);
    }
    /** What comes out is added to the end of `l` and `r`. */
    void run (int samples)
    {
        for (int n = 0; samples > 0; samples -= n)
        {
            n = std::min (samples, 480);
            const auto start = l.size();
            l.resize (start + static_cast<std::size_t> (n));
            r.resize (l.size());
            engine->process (l.data() + start, r.data() + start, n, {});
        }
    }
    std::unique_ptr<Engine> engine;
    std::array<Tones*, kNumParts> part {};
    std::array<Tones*, 4> machine {};
    long ampRan = 0, rigRan = 0;
    std::vector<float> l, r;
};

/** The highest and the lowest level of a wave in steps of 10 ms, in dB. */
std::pair<double, double> levels (measure::Signal x, std::size_t step = 480)
{
    double most = -200, least = 200;
    for (std::size_t i = 0; i + step <= x.size(); i += step)
    {
        const double db = measure::rmsDb (x.subspan (i, step));
        most = std::max (most, db);
        least = std::min (least, db);
    }
    return { most, least };
}

/** Everything that the strings of an engine hear. */
struct Heard : PerformanceObserver
{
    struct Note { Part part; std::int64_t time; Stroke stroke; };
    void played (Part p, std::int64_t t, const Stroke& s) noexcept override { notes.push_back ({ p, t, s }); ringing[at (p)][s.string] = true; }
    void released (Part p, std::int64_t, const Release& r) noexcept override { ringing[at (p)][r.string] = false; }
    int count (Part p) const { return static_cast<int> (std::count_if (notes.begin(), notes.end(), [p] (const Note& n) { return n.part == p; })); }
    int rings() const
    {
        int n = 0;
        for (const auto& p : ringing) n += static_cast<int> (std::count (p.begin(), p.end(), true));
        return n;
    }
    std::vector<Note> notes;
    std::array<std::array<bool, kMaxStrings>, kNumParts> ringing {};
};
}

TEST ("engine", "amp, cabinet and bass amp change in 20 ms: no click, no gap, no overshoot, and only what is heard runs")
{
    // A sine that never stops, so that a gap or a step has nowhere to hide.
    for (const double rate : { 48000.0, 96000.0 })
    {
        long ran = 0;
        Engine::GuitarChain chain;
        for (const float g : { 1.0f, 0.5f, 0.25f, 2.0f }) { chain.amp.add (std::make_unique<Gain> (g, &ran)); chain.cabinet.add (std::make_unique<Gain> (g)); }
        Engine e (std::move (chain));
        e.setParam (ParamId::AmpModel, 0);
        e.prepare (rate, 256);
        const auto second = static_cast<std::size_t> (rate);
        std::vector<float> l (second * 4);
        for (std::size_t i = 0; i < l.size(); ++i) l[i] = 0.1f * static_cast<float> (std::sin (2 * std::numbers::pi * 200 * static_cast<double> (i) / rate));
        auto r = l;
        const auto run = [&] (std::size_t from, std::size_t n) { e.process (l.data() + from, r.data() + from, static_cast<int> (n), {}); };
        run (0, second);
        ran = 0;
        const int latency = e.latencySamples();
        e.setParam (ParamId::AmpModel, 1);
        run (second, second);
        CHECK_NEAR ("extra samples for one change, in ms", 1000.0 * static_cast<double> (ran - static_cast<long> (second)) / rate, 20, 0.05);
        e.setParam (ParamId::CabModel, 1);
        e.setParam (ParamId::AmpModel, 0);
        run (2 * second, second);
        for (int i = 0; i < 100; ++i) // and faster than it can follow
        {
            e.setParam (ParamId::AmpModel, static_cast<float> (i % 2));
            run (3 * second + static_cast<std::size_t> (i) * second / 100, second / 100);
        }
        CHECK (measure::clicks (l, rate).empty() && e.latencySamples() == latency);
        const auto [most, least] = levels (measure::Signal (l), second / 100);
        CHECK_NEAR ("loudest and softest 10 ms, dB", most - least, 12.04, 0.1);
        // Between the two levels it goes one way: never louder than the louder, never softer than the softer.
        const auto [first, last] = levels (measure::Signal (l).subspan (second, second / 10), second / 100);
        CHECK (first < -23.01 + 0.05 && last > -29.03 - 0.05);
        CHECK (! e.isChanging() || (run (0, second / 20), ! e.isChanging()));
    }
}

TEST ("engine", "an amp that is chosen under a ringing note is as loud as if it had always played")
{
    const auto play = [] (int note, int from, int to, int when)
    {
        const auto e = createEngine (Engine::Mode::Instrument);
        e->prepare (48000, 480);
        e->setParam (ParamId::AmpModel, static_cast<float> (from));
        e->reset (3);
        std::vector<float> all, l (480), r (480);
        for (int block = 0; block < 60; ++block)
        {
            if (block == 2) e->noteOn (0, note, 1.0f);
            if (block == when) e->setParam (ParamId::AmpModel, static_cast<float> (to));
            std::fill (l.begin(), l.end(), 0.0f);
            std::fill (r.begin(), r.end(), 0.0f);
            e->process (l.data(), r.data(), 480, {});
            all.insert (all.end(), l.begin(), l.end());
        }
        return all;
    };
    constexpr int kAmps = 4;
    double sum = 0, worst = 0;
    int count = 0;
    for (const int note : { 25, 40 })
        for (int to = 0; to < kAmps; ++to)
        {
            const auto always = play (note, to, to, 1000);
            CHECK (measure::rmsDb (measure::Signal (always).subspan (12 * 480)) > -40);
            for (int from = 0; from < kAmps; ++from)
                for (const int when : { 12, 41 })
                {
                    if (from == to) continue;
                    const auto changed = play (note, from, to, when);
                    const auto part = [&] (const std::vector<float>& x) { return measure::rmsDb (measure::Signal (x).subspan (static_cast<std::size_t> (when + 2) * 480, 960)); };
                    const double louder = part (changed) - part (always); // the 20 ms after the change
                    sum += louder;
                    worst = std::max (worst, std::abs (louder));
                    ++count;
                }
        }
    CHECK_NEAR ("louder in the 20 ms after the change, mean, dB", sum / count, 0, 0.6);
    CHECK_NEAR ("the worst of them, dB", worst, 0, 2.4);
}

TEST ("engine", "a pickup and a bass hand reach the strings, also of the takes that do not play")
{
    Band b;
    b.engine->setParam (ParamId::GuitarPickup, 2);
    b.engine->setParam (ParamId::BassHand, 1);
    for (const auto p : { Part::GuitarLeft, Part::GuitarRight, Part::GuitarInnerLeft, Part::GuitarInnerRight }) CHECK (b.part[at (p)]->kind == 2);
    CHECK (b.part[at (Part::Bass)]->kind == 1);
    b.engine->setParam (ParamId::GuitarPickup, 1.4f); // a choice is a whole number, whatever the host sends
    CHECK (b.part[0]->kind == 1);
}

TEST ("engine", "the bass amp and only the one that is heard")
{
    Band b;
    b.run (4800);
    CHECK (b.rigRan == 4800);
    b.engine->setParam (ParamId::BassAmp, 0);
    b.run (4800);
    CHECK_NEAR ("extra samples of the bass rigs", static_cast<double> (b.rigRan - 9600), 960, 0);
}

TEST ("engine", "a spare place of the amps and cabinets sounds like the usual one, also with a cabinet of one's own")
{
    for (const auto mode : { Engine::Mode::Effect, Engine::Mode::Instrument })
        for (const auto param : { ParamId::AmpModel, ParamId::CabModel })
        {
            const auto play = [&] (float place)
            {
                const auto e = createEngine (mode);
                Impulse knock;
                knock.l = { 1.0f, 0.5f, -0.25f };
                e->setOwnCabinet (std::move (knock));
                e->setParam (param, place);
                e->prepare (48000, 480);
                e->reset (3);
                if (mode == Engine::Mode::Instrument) e->noteOn (0, 25, 1.0f);
                std::vector<float> l (9600), r (9600);
                for (std::size_t i = 0; i < l.size(); ++i) l[i] = r[i] = 0.1f * static_cast<float> (std::sin (0.02 * static_cast<double> (i)));
                for (std::size_t at = 0; at < l.size(); at += 480) e->process (l.data() + at, r.data() + at, 480, {});
                return l;
            };
            const auto& info = paramInfo (param);
            const auto usual = play (info.def);
            CHECK (measure::rmsDb (usual) > -80 && play (info.def == 0.0f ? 1.0f : 0.0f) != usual);
            for (const int place : { info.steps, 10, 15 }) CHECK (play (static_cast<float> (place)) == usual);
            CHECK (param != ParamId::CabModel || play (static_cast<float> (kOwnCabinet)) != usual);
        }
}

TEST ("engine", "the user's own cabinet is faded to, replaced and handed back, and lies unused until it is chosen")
{
    std::vector<Gain*> made;
    const auto recording = [] (float gain) { Impulse i; i.l = { gain }; return i; };
    for (const auto mode : { Engine::Mode::Effect, Engine::Mode::Instrument })
    {
        made.clear();
        Engine::GuitarChain chain;
        chain.cabinet = std::make_unique<Gain> (1.0f);
        std::unique_ptr<Engine> e;
        std::unique_ptr<Band> band;
        if (mode == Engine::Mode::Effect) e = std::make_unique<Engine> (std::move (chain));
        else { band = std::make_unique<Band>(); e = std::move (band->engine); }
        e->setImpulseFactory ([&] (const Impulse& i) { auto g = std::make_unique<Gain> (i.l[0]); made.push_back (g.get()); return g; });
        e->prepare (48000, 480);
        std::vector<float> l (4800), r (4800);
        const auto level = [&]
        {
            for (int i = 0; i < 2; ++i) // the first time for the fade
            {
                for (std::size_t k = 0; k < l.size(); ++k) l[k] = r[k] = 0.1f * static_cast<float> (std::sin (0.05 * static_cast<double> (k)));
                e->process (l.data(), r.data(), 4800, {});
            }
            return measure::rmsDb (l);
        };
        if (mode == Engine::Mode::Instrument) e->noteOn (0, 25, 1.0f);
        const double plain = level();
        e->setParam (ParamId::CabModel, static_cast<float> (kOwnCabinet));
        CHECK_NEAR ("chosen before there is one, dB", level() - plain, 0, 0.1); // the closed four stands in
        e->setOwnCabinet (recording (0.5f));
        CHECK (made.size() == (mode == Engine::Mode::Effect ? 1u : 4u) && made[0]->prepared == 1);
        CHECK_NEAR ("the first recording, dB", level() - plain, -6.02, 0.1);
        e->setOwnCabinet (recording (0.25f));
        CHECK_NEAR ("another one while it plays, dB", level() - plain, -12.04, 0.1);
        for (const float g : { 0.9f, 0.8f, 0.5f }) e->setOwnCabinet (recording (g)); // the last one counts
        CHECK_NEAR ("three at once, dB", level() - plain, -6.02, 0.1);
        e->collect();
        e->prepare (48000, 480); // and it is there still
        if (mode == Engine::Mode::Instrument) e->noteOn (0, 25, 1.0f);
        CHECK_NEAR ("after another prepare(), dB", level() - plain, -6.02, 0.1);
        e->setOwnCabinet ({});
        CHECK_NEAR ("taken away again, dB", level() - plain, 0, 0.1);
    }
}

TEST ("engine", "four takes: two more performances, as loud as two, that join with a stroke and leave in 20 ms")
{
    // The shipped models, a riff of single notes and chords.
    const auto play = [] (int takes)
    {
        const auto e = createEngine (Engine::Mode::Instrument);
        e->prepare (48000, 512);
        e->setParam (ParamId::GuitarTakes, static_cast<float> (takes));
        e->reset (7);
        std::array<std::vector<float>, 2> mix;
        std::array<std::vector<float>, 5> strings;
        std::vector<float> l (480), r (480);
        for (int b = 0; b < 1000; ++b)
        {
            if (b % 25 == 0) { e->allNotesOff (0); e->noteOn (0, 25 + (b / 25) % 4, b % 50 == 0 ? 1.0f : 0.4f); if (b % 100 == 0) e->noteOn (0, 32 + (b / 25) % 4, 1.0f); }
            e->process (l.data(), r.data(), 480, {});
            mix[0].insert (mix[0].end(), l.begin(), l.end());
            mix[1].insert (mix[1].end(), r.begin(), r.end());
            for (const auto p : { Part::GuitarLeft, Part::GuitarRight, Part::GuitarInnerLeft, Part::GuitarInnerRight })
                strings[at (p)].insert (strings[at (p)].end(), e->partSignal (p).strings, e->partSignal (p).strings + 480);
        }
        const std::array<measure::Signal, 2> both { mix[0], mix[1] };
        return std::pair { measure::loudness (both, 48000).value_or (-200), strings };
    };
    const auto [two, strings2] = play (1);
    const auto [four, strings4] = play (2);
    CHECK_NEAR ("four takes against two, LU", four - two, 0, 1.0);
    CHECK (strings2[0] == strings4[0] && strings2[1] == strings4[1]); // the first two play what they always play
    CHECK (measure::samplePeakDb (strings2[3]) < -190);
    double alike = 0;
    for (const auto a : { 0, 1, 3 })
        for (const auto b : { 1, 3, 4 })
            if (a < b) alike = std::max (alike, measure::bestCorrelation (strings4[static_cast<std::size_t> (a)], strings4[static_cast<std::size_t> (b)], 600));
    CHECK (alike < 0.9);
    std::cout << "    the two most alike of the four takes: " << alike << "\n";

    Band b;
    auto& e = *b.engine;
    const auto inner = [&] { return b.part[at (Part::GuitarInnerLeft)]->ran + b.part[at (Part::GuitarInnerRight)]->ran; };
    e.noteOn (0, 25, 1.0f);
    b.run (4800);
    e.setParam (ParamId::GuitarTakes, 2);
    b.run (4800);
    CHECK (inner() == 0); // nothing to join yet
    e.noteOn (100, 32, 1.0f);
    b.run (4800);
    CHECK_NEAR ("they run from the stroke on, samples", static_cast<double> (inner()), 2 * 4700, 0);
    CHECK (b.part[at (Part::GuitarInnerLeft)]->strokes == 1 && b.part[at (Part::GuitarLeft)]->strokes == 2);
    e.setParam (ParamId::GuitarTakes, 1);
    b.run (4800);
    CHECK_NEAR ("and 20 ms after the change, samples", static_cast<double> (inner() - 2 * 4700), 2 * 960, 0);
    CHECK (measure::clicks (b.l, 48000).empty() && measure::clicks (b.r, 48000).empty());
    const auto [most, least] = levels (measure::Signal (b.l).subspan (4320, 4800));
    CHECK_NEAR ("the note that rang on while they were asked for, dB", most - least, 0, 0.3);
    CHECK (e.droppedEvents() == 0);
}

TEST ("engine", "one take: a single player in the middle, about as loud as two, and two come back at once")
{
    const auto play = [] (std::vector<int> takes)
    {
        const auto e = createEngine (Engine::Mode::Instrument);
        e->prepare (48000, 512);
        e->setParam (ParamId::GuitarTakes, static_cast<float> (takes[0]));
        e->reset (7);
        std::vector<float> l (480), r (480), left, right;
        for (int b = 0; b < 800; ++b)
        {
            if (b == 400) e->setParam (ParamId::GuitarTakes, static_cast<float> (takes[1]));
            if (b % 25 == 0) { e->allNotesOff (0); e->noteOn (0, 25 + (b / 25) % 4, 0.8f); }
            e->process (l.data(), r.data(), 480, {});
            left.insert (left.end(), l.begin(), l.end());
            right.insert (right.end(), r.begin(), r.end());
        }
        return std::pair { left, right };
    };
    const auto loud = [] (const auto& x, std::size_t from, std::size_t n)
    {
        const std::array<measure::Signal, 2> both { measure::Signal (x.first).subspan (from, n), measure::Signal (x.second).subspan (from, n) };
        return measure::loudness (both, 48000).value_or (-200);
    };
    const auto side = [] (const auto& x, std::size_t from, std::size_t n)
    {
        double apart = 0, all = 0;
        for (std::size_t i = from; i < from + n; ++i) { apart += std::pow (static_cast<double> (x.first[i] - x.second[i]), 2); all += std::pow (static_cast<double> (x.first[i] + x.second[i]), 2); }
        return 10 * std::log10 ((apart + 1e-12) / all);
    };
    const std::size_t half = 192000, second = 48000;
    const auto one = play ({ 0, 1 }), two = play ({ 1, 1 });
    CHECK_NEAR ("one take against two, LU", loud (one, second, half - second) - loud (two, second, half - second), 0, 1.5);
    std::cout << "    left against right: one take " << side (one, second, half - second) << " dB, then two " << side (one, half + second, half - second) << " dB\n";
    CHECK (side (one, second, half - second) < -60);
    CHECK (side (one, half + second, half - second) > -20);
    // A hard stroke through the amp counts as a click to the measure, so only the change itself is looked at.
    for (const auto& c : measure::clicks (one.first, 48000)) CHECK (c.seconds < 4.0 || c.seconds > 4.1);
}

TEST ("engine", "with the lock the bass plays the lowest note of the guitars, in unison or octaves up")
{
    Heard heard;
    Band b;
    auto& e = *b.engine;
    e.setObserver (&heard);
    e.setParam (ParamId::BassLock, 1);
    const auto guitar = Tuning::guitarStandard(), bass = Tuning::bassStandard();
    const auto pitch = [&] (const Heard::Note& n) { return (n.part == Part::Bass ? bass : guitar).midi[n.stroke.string] + n.stroke.fret; };
    const auto ofBass = [&] { std::vector<int> v; for (const auto& n : heard.notes) if (n.part == Part::Bass) v.push_back (pitch (n)); return v; };
    int lowest = 127;
    for (int s = 0; s < bass.strings; ++s) lowest = std::min (lowest, bass.midi[static_cast<std::size_t> (s)]);

    for (const int note : { 37, 32, 25 }) e.noteOn (0, note, 1.0f); // a chord, the highest key first
    b.run (2400);
    CHECK (ofBass() == std::vector<int> { std::max (25, lowest) });
    for (const int note : { 37, 32, 25 }) e.noteOff (0, note);
    b.run (2400);
    CHECK (heard.rings() == 0);

    heard.notes.clear();
    e.noteOn (0, 39, 1.0f);   // fingers never land at once
    e.noteOn (240, 34, 1.0f);
    e.noteOn (480, 27, 1.0f);
    b.run (4800);
    CHECK (! ofBass().empty() && ofBass().back() == 27);
    std::cout << "    strokes of the bass for a chord spread over 10 ms: " << ofBass().size() << "\n";
    e.noteOn (0, 41, 1.0f);   // later, and alone
    b.run (4800);
    CHECK (ofBass().back() == 41);
    CHECK (std::count (heard.ringing[at (Part::Bass)].begin(), heard.ringing[at (Part::Bass)].end(), true) == 1);

    // A slide of the note that it follows, and the vibrato of the player's hand.
    e.bend (0, 41, 150);
    b.run (4800);
    CHECK_NEAR ("the bass slides along, cents", b.part[at (Part::Bass)]->lastCents, 150, 0);
    e.setParam (ParamId::BassLock, 0);
    b.run (4800);
    CHECK (b.part[at (Part::Bass)]->rings == (std::array<bool, kMaxStrings> {}));
    e.allNotesOff (0);

    // A guitar tuned under the bass: octaves up.
    auto deep = guitar;
    for (auto& m : deep.midi) m -= 9;
    e.setTuning (deep);
    e.setParam (ParamId::BassLock, 1);
    b.run (4800);
    heard.notes.clear();
    e.noteOn (0, deep.midi[0], 1.0f);
    b.run (4800);
    CHECK (ofBass().size() == 1 && ofBass()[0] >= lowest && (ofBass()[0] - deep.midi[0]) % 12 == 0 && ofBass()[0] - deep.midi[0] <= 12);
    std::cout << "    lowest note of the bass " << lowest << ", guitar plays " << deep.midi[0] << ", bass plays " << ofBass()[0] << "\n";
}

TEST ("engine", "the machine layer hears its take's strokes, releases and bends, and goes through the same amp")
{
    Band b;
    auto& e = *b.engine;
    e.setParam (ParamId::MachineLevel, 0.5f);
    e.setParam (ParamId::MachineOctave, 1);
    e.setParam (ParamId::MachineTone, 0.25f);
    for (const auto* m : b.machine) CHECK (m->params[0] == 0.5f && m->params[4] == 0.5f && m->params[6] == 0.25f && m->params[1] == 0.5f);
    e.noteOn (0, 25, 1.0f);
    e.bend (0, 25, 100);
    b.run (4800);
    const auto* left = b.part[0];
    CHECK (b.machine[0]->strokes == 1 && b.machine[0]->last.velocity == left->last.velocity && b.machine[0]->last.velocity != b.machine[1]->last.velocity);
    CHECK (b.machine[0]->lastCents == 100.0f && b.machine[0]->bends == left->bends);
    // Two equal tones, one from the strings and one from the machine: 6 dB more than the strings alone say.
    const auto sum = e.partSignal (Part::GuitarLeft);
    std::vector<float> strings (sum.strings, sum.strings + 480), chain (sum.l, sum.l + 480);
    CHECK_NEAR ("strings and machine against the strings, dB", measure::rmsDb (chain) - measure::rmsDb (strings), 6.02, 0.1);
    e.noteOff (0, 25);
    b.run (4800);
    CHECK (b.machine[0]->releases == 1 && b.machine[2]->ran == 0);
}

TEST ("engine", "who watches the strings hears their bends, each take when it gets them, and that a reset silences all")
{
    struct Watch final : PerformanceObserver
    {
        void played (Part p, std::int64_t t, const Stroke& s) noexcept override { struck[at (p)] = t; string = s.string; }
        void released (Part, std::int64_t, const Release&) noexcept override { ++releases; }
        void bent (Part p, std::int64_t t, const Bend& b) noexcept override { ++bends[at (p)]; cents[at (p)] = b.cents; time[at (p)] = t; string = b.string; }
        void silenced() noexcept override { ++silences; }
        std::array<int, kNumParts> bends {};
        std::array<float, kNumParts> cents {};
        std::array<std::int64_t, kNumParts> time {}, struck {};
        int releases = 0, silences = 0, string = -1;
    } watch;
    Band b;
    auto& e = *b.engine;
    e.setObserver (&watch);
    e.noteOn (0, 32, 1.0f);
    b.run (4800);
    CHECK (watch.string >= 0 && watch.bends[0] == 0);
    e.bend (100, 32, 150);
    b.run (4800);
    CHECK (watch.bends[at (Part::GuitarLeft)] == 1 && watch.bends[at (Part::GuitarRight)] == 1 && watch.bends[at (Part::Bass)] == 0);
    for (const auto p : { Part::GuitarLeft, Part::GuitarRight })
    {
        const auto late = watch.time[at (p)] - 4900; // as late as the stroke it belongs to, or on the next step of the strings
        CHECK (watch.cents[at (p)] == 150.0f && late >= 0 && late <= 48 * 13 && std::abs (late - watch.struck[at (p)]) < 40);
    }
    e.reset (1);
    CHECK (watch.silences == 1 && watch.releases == 0);
    b.run (4800);
    CHECK (watch.silences == 1);
}

TEST ("engine", "pressure is a vibrato of up to 50 cents on what rings, and nothing when the hand rests")
{
    Band b;
    auto& e = *b.engine;
    e.noteOn (0, 25, 1.0f);
    e.noteOn (0, 32, 1.0f);
    b.run (4800);
    auto& left = *b.part[0];
    CHECK (left.bends == 0);
    e.pressure (100, 1.0f);
    b.run (48000);
    CHECK_NEAR ("highest, cents", left.highest, 49, 1.01);
    CHECK_NEAR ("lowest, cents", left.lowest, 0, 0.001);
    CHECK (left.bendsOfSilence == 0);
    e.noteOff (0, 32);
    e.pressure (0, 0.5f);
    b.run (24000);
    left.highest = 0;
    b.run (24000);
    CHECK_NEAR ("half pressure, cents", left.highest, 24.5, 0.6);
    e.pressure (0, 0);
    b.run (24000);
    const int before = left.bends;
    b.run (24000);
    CHECK (left.bends == before && std::abs (left.lastCents) < 0.001f && left.bendsOfSilence == 0);
    CHECK (b.part[at (Part::Bass)]->bends == 0);
}

TEST ("engine", "pick position, volume and the strum controller do what the contract says")
{
    Heard heard;
    Band b;
    auto& e = *b.engine;
    e.setObserver (&heard);
    e.pickPosition (0, 0.8f);
    e.noteOn (0, 25, 1.0f);
    b.run (4800);
    CHECK_NEAR ("pick position", heard.notes.front().stroke.position, 0.8, 0.05);

    // Volume: in front of the amp, and the gate still hears the string itself.
    const auto level = [&] { b.run (4800); const auto from = b.l.size() - 2400; return measure::rmsDb (measure::Signal (b.l).subspan (from)); };
    const double full = level();
    e.expression (0, 0.5f);
    CHECK_NEAR ("half way down, dB", level() - full, -12.04, 0.05);
    CHECK_NEAR ("the string itself, dB", measure::rmsDb ({ e.partSignal (Part::GuitarLeft).strings, 480 }) - full, -6.02, 0.05); // the machine doubles it
    e.expression (0, 0);
    CHECK (level() < -120);
    e.expression (0, 1);
    CHECK_NEAR ("and back, dB", level() - full, 0, 0.05);
    CHECK (measure::clicks (b.l, 48000).empty());

    // The strum controller. A pad: down when hit, up when let go. A knob: once for every movement.
    e.allNotesOff (0);
    b.run (4800);
    e.setParam (ParamId::StrumMode, 1);
    for (const int note : { 25, 32, 37 }) e.noteOn (0, note, 1.0f);
    b.run (4800);
    heard.notes.clear();
    const auto strokes = [&] { std::string s; for (const auto& n : heard.notes) if (n.part == Part::GuitarLeft) s += n.stroke.up ? 'u' : 'd'; heard.notes.clear(); return s; };
    CHECK (strokes().empty()); // held keys only finger
    e.strumWheel (0, 1);
    b.run (9600);
    e.strumWheel (0, 0);
    b.run (9600);
    CHECK (strokes() == "ddduuu");
    const auto sweep = [&] (float from, float to, int ms)
    {
        for (int i = 1; i <= 20; ++i) { e.strumWheel (0, from + (to - from) * static_cast<float> (i) / 20); b.run (48 * ms / 20); }
        b.run (9600);
    };
    sweep (0, 1, 60);
    float fast = 0;
    for (const auto& n : heard.notes) fast = std::max (fast, n.stroke.velocity);
    CHECK (strokes() == "ddd");
    sweep (1, 0.4f, 900);
    float slow = 0;
    for (const auto& n : heard.notes) slow = std::max (slow, n.stroke.velocity);
    CHECK (strokes() == "uuu" && slow < fast);
    std::cout << "    velocity of a fast sweep " << fast << ", of a slow one " << slow << "\n";
    for (int i = 0; i < 50; ++i) { e.strumWheel (0, 0.4f + 0.01f * static_cast<float> (i % 2)); b.run (480); }
    CHECK (strokes().empty()); // a knob that trembles
}

//============================================================================== riffs
namespace {
const std::string riffHead = "format: 1\nname: T\ntype: riff\nbpm: 120\nmeter: 4/4\nbars: 1\ntuning: standard\nroot: C#1\n\n";
const std::string bassHead = "format: 1\nname: T\ntype: bass\nbpm: 120\nmeter: 4/4\nbars: 1\ntuning: standard\nroot: C#1\n\n";
}

TEST ("engine", "the palm knob says how much a riff's mutes are muted, and leaves its open notes open")
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (riffHead + "1.1.0 9 0 d 0.8 1 0.6\n1.2.0 9 5 d 0 1 0.7\n1.3.0 8 1 d 0.4 1 0.7\n", errors);
    CHECK (riff && errors.empty());
    if (! riff) return;
    for (const float depth : { 1.0f, 0.5f, 0.0f })
    {
        Heard heard;
        Band b;
        b.engine->setObserver (&heard);
        b.engine->setRiff (&*riff);
        b.engine->setParam (ParamId::PalmDepth, depth);
        b.engine->noteOn (0, Engine::kRiffHome, 1.0f);
        std::vector<float> l (512), r (512);
        for (int done = 0; done < 90000; done += 512) b.engine->process (l.data(), r.data(), 512, { 120, 0, false });
        std::vector<Stroke> played;
        for (const auto& n : heard.notes) if (n.part == Part::GuitarLeft) played.push_back (n.stroke);
        CHECK (played.size() == 3);
        if (played.size() != 3) continue;
        CHECK_NEAR ("a tight mute", played[0].palm, 0.8f * depth, 0.08); // each take is played a little differently
        CHECK_NEAR ("a loose one", played[2].palm, 0.4f * depth, 0.08);
        CHECK (played[1].palm == 0.0f && played[1].art == Articulation::Open);
        CHECK (played[0].art == (depth > 0 ? Articulation::PalmMute : Articulation::Open));
    }
}

TEST ("engine", "a riff key plays what the riff player says, each take in its own way, and lets go of all of it")
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (riffHead + "1.1.0 9 0 d 0.9 0.5 0.6\n1.1.480 9 0 u 0.9 0.5 0.5\n1.2.0 9 5 d 0 1 0.7\n1.2.0 8 5 d 0 1 0.7\n1.3.0 9 1 d 0.3 2 0.7\n", errors);
    for (const auto& e : errors) std::cout << "    " << describe (e, "test.riff") << "\n";
    CHECK (riff.has_value());
    if (! riff) return;

    // The riff player by itself, with the same key at the same time, for five bars at 100 BPM.
    struct List : PerformanceSink
    {
        void stroke (const Stroke& s) noexcept override { strokes.push_back (s); times.push_back (at + s.sampleOffset); }
        void release (const Release&) noexcept override {}
        std::int64_t at = 0;
        std::vector<Stroke> strokes;
        std::vector<std::int64_t> times;
    } alone, nothing;
    const auto program = RiffPlayer::compile (*riff, nullptr, Tuning::guitarStandard(), Tuning::bassStandard());
    RiffPlayer player;
    player.prepare (48000);
    player.use (program.get());
    player.keyDown (300, riff->root + 2, 1.0f);
    const int length = 48000 * 12;
    for (int done = 0; done < length; done += 512) { alone.at = done; player.process (512, 100, 0, false, 0.2f, alone, nothing); }

    Heard heard;
    Band b;
    auto& e = *b.engine;
    e.setObserver (&heard);
    e.setRiff (&*riff);
    e.setParam (ParamId::PickPosition, 0.2f);
    e.noteOn (300, Engine::kRiffHome + 2, 1.0f);
    std::vector<float> l (512), r (512);
    const auto run = [&] (int samples) { for (int done = 0; done < samples; done += 512) e.process (l.data(), r.data(), 512, { 100, 0, false }); };
    run (length);
    std::cout << "    strokes in five bars: " << alone.strokes.size() << (alone.strokes.empty() ? " (the riff player is the stand-in)" : "") << "\n";
    CHECK (e.riffPosition() >= 0 || alone.strokes.empty());
    std::size_t found = 0;
    double latest = 0;
    for (const auto& n : heard.notes)
    {
        if (n.part != Part::GuitarLeft || found >= alone.strokes.size()) continue;
        const auto& wanted = alone.strokes[found];
        CHECK (n.stroke.string == wanted.string && n.stroke.fret == wanted.fret && n.stroke.up == wanted.up);
        const double late = static_cast<double> (n.time - alone.times[found]) / 48.0;
        CHECK (late >= 0);
        latest = std::max (latest, late);
        ++found;
    }
    CHECK (std::abs (static_cast<int> (found) - static_cast<int> (alone.strokes.size())) <= 2 && latest < 25);
    CHECK (heard.count (Part::Bass) == 0);

    e.noteOff (0, Engine::kRiffHome + 2);
    run (4800);
    CHECK (heard.rings() == 0);
    const auto before = heard.notes.size();
    run (48000);
    CHECK (heard.notes.size() == before && e.riffPosition() < 0);

    // With a bass line it plays that; with the lock and no line it follows the guitars.
    const auto line = parseRiff (bassHead + "1.1.0 5 7 d 0 2 0.7\n1.3.0 5 8 d 0 2 0.7\n", errors);
    for (const auto& e : errors) std::cout << "    " << describe (e, "test.bass") << "\n";
    CHECK (line.has_value());
    e.setParam (ParamId::BassLock, 1);
    for (const bool own : { true, false })
    {
        heard.notes.clear();
        e.setRiff (&*riff, own && line ? &*line : nullptr);
        e.noteOn (0, Engine::kRiffHome, 1.0f);
        run (48000);
        int sevens = 0, bass = 0;
        for (const auto& n : heard.notes) if (n.part == Part::Bass) { ++bass; sevens += n.stroke.fret == 7; }
        CHECK (alone.strokes.empty() || (own ? sevens > 0 && bass <= 2 : bass >= 3));
        e.noteOff (0, Engine::kRiffHome);
        run (4800);
        CHECK (heard.rings() == 0);
    }

    // All notes off while no riff plays must not reach the next one.
    heard.notes.clear();
    e.allNotesOff (400);
    run (512);
    e.noteOn (10, Engine::kRiffHome, 1.0f);
    run (48000);
    CHECK (alone.strokes.empty() || heard.count (Part::GuitarLeft) >= 3);
    e.noteOff (0, Engine::kRiffHome);
    run (4800);

    // No riff: the keys are silent, and a key that the instrument has is always the instrument's.
    e.setRiff (nullptr);
    heard.notes.clear();
    e.noteOn (0, Engine::kRiffHome, 1.0f);
    run (4800);
    CHECK (heard.notes.empty());
    e.setRiff (&*riff);
    auto deep = Tuning::guitarStandard();
    for (auto& m : deep.midi) m -= 5;
    e.setTuning (deep);
    e.setParam (ParamId::BassLock, 0);
    e.noteOn (0, 20, 1.0f);
    run (4800);
    CHECK (heard.count (Part::GuitarLeft) == 1 && heard.notes.front().stroke.fret == 0);
}

//============================================================================== who plays the keys
namespace {
/** What a hand does, without an engine. */
struct Wanted : PerformanceSink
{
    void stroke (const Stroke& s) noexcept override { strokes.push_back (s); fret[s.string] = s.fret; }
    void release (const Release& r) noexcept override { fret[r.string] = -1; }
    std::vector<Stroke> strokes;
    std::array<int, kMaxStrings> fret { -1, -1, -1, -1, -1, -1, -1, -1, -1 };
};

/** Something that a player does, to an engine or to a hand of its own. */
struct Deed
{
    enum What { On, Off, Bend, Pedal, Wheel, Palm, Pick, Strum, EndStrum, Mode, Pressure, Expression, StrumWheel, kinds } what = On;
    int key = 0;
    float amount = 0;
    bool on = false;
    void to (Engine& e) const
    {
        switch (what)
        {
            case On:         e.noteOn (0, key, amount, { -1, on ? amount - 0.5f : 0, on ? 0.5f - amount : 0, 0 }); break;
            case Off:        e.noteOff (0, key); break;
            case Bend:       e.bend (0, key, 200 * amount); break;
            case Pedal:      e.sustain (0, on); break;
            case Wheel:      e.pitchWheel (200 * amount); break;
            case Palm:       e.modWheel (amount); break;
            case Pick:       e.pickPosition (0, amount); break;
            case Strum:      e.strum (0, on, amount, 1.0f); break;
            case EndStrum:   e.endStrum (0); break;
            case Mode:       e.setParam (ParamId::StrumMode, on ? 1.0f : 0.0f); break;
            case Pressure:   e.pressure (0, amount); break;
            case Expression: e.expression (0, 0.5f + 0.5f * amount); break;
            case StrumWheel: e.strumWheel (0, amount); break;
            case kinds:      break;
        }
    }
    void to (Hand& h, PerformanceSink& sink) const
    {
        switch (what)
        {
            case On:       h.noteOn (0, key, amount, sink, { -1, on ? amount - 0.5f : 0, on ? 0.5f - amount : 0, 0 }); break;
            case Off:      h.noteOff (0, key, sink); break;
            case Bend:     h.bend (0, key, 200 * amount, sink); break;
            case Pedal:    h.sustain (0, on, sink); break;
            case Wheel:    h.setBend (200 * amount); break;
            case Palm:     h.setPalmWheel (amount); break;
            case Pick:     h.setPickPosition (amount); break;
            case Strum:    h.strum (0, on, amount, 1.0f, h.pickPosition(), sink); break;
            case EndStrum: h.endStrum (0, sink); break;
            case Mode:     h.setStrumMode (on); break;
            default:       break;
        }
    }
};
Deed anyDeed (Rng& dice, int kinds)
{
    Deed d;
    d.what = static_cast<Deed::What> (static_cast<int> (dice.uniform() * static_cast<float> (kinds)));
    if (dice.uniform() < 0.5f) d.what = dice.uniform() < 0.6f ? Deed::On : Deed::Off;
    d.key = dice.uniform() < 0.05f ? 96 + static_cast<int> (dice.uniform() * 12) : 23 + static_cast<int> (dice.uniform() * 50);
    d.amount = dice.uniform();
    d.on = dice.uniform() < 0.5f;
    return d;
}
}

TEST ("engine", "the keys, the wheels, the pedal and the strums play the bass as a bass's own hand would, and no guitar")
{
    Heard heard;
    Band b;
    auto& e = *b.engine;
    e.setObserver (&heard);
    CHECK (! e.playsBass());
    e.setParam (ParamId::KeysPlay, 1);
    e.setParam (ParamId::BassLock, 1); // idle
    CHECK (e.playsBass());
    const auto t = Tuning::bassStandard();
    Hand own;
    own.prepare (48000);
    own.setTuning (t);
    own.setPickPosition (0.2f);
    own.setPalmDepth (1);
    Wanted wanted;
    Rng dice (5);
    int strokes = 0, others = 0, outOfReach = 0;
    for (int i = 0; i < 1500; ++i)
    {
        wanted.strokes.clear();
        heard.notes.clear();
        const auto deed = anyDeed (dice, Deed::Expression);
        deed.to (e);
        deed.to (own, wanted);
        b.l.clear(); b.r.clear();
        b.run (5760); // the slowest strum is through
        own.advance (5760);
        // Each string in turn: neighbours in a quick strum may change places, as in any take.
        const auto byString = [] (const Stroke& x, const Stroke& y) { return x.string < y.string; };
        std::vector<Stroke> got;
        for (const auto& n : heard.notes)
        {
            if (n.part != Part::Bass) ++others;
            else got.push_back (n.stroke);
        }
        std::stable_sort (got.begin(), got.end(), byString);
        std::stable_sort (wanted.strokes.begin(), wanted.strokes.end(), byString);
        CHECK (got.size() == wanted.strokes.size());
        for (std::size_t k = 0; k < std::min (got.size(), wanted.strokes.size()); ++k)
        {
            const auto &x = got[k], &y = wanted.strokes[k];
            CHECK (x.string == y.string && x.fret == y.fret && x.up == y.up && x.art == y.art && x.palm == y.palm && x.bendCents == y.bendCents && std::abs (x.position - y.position) < 0.1f);
        }
        strokes += static_cast<int> (got.size());
        int low = 99, high = 0;
        for (int s = 0; s < kMaxStrings; ++s)
        {
            CHECK (heard.ringing[at (Part::Bass)][static_cast<std::size_t> (s)] == (wanted.fret[static_cast<std::size_t> (s)] >= 0));
            if (const int fret = own.fretOn (s); fret > 0) { low = std::min (low, fret); high = std::max (high, fret); }
            outOfReach += s >= t.strings && own.fretOn (s) >= 0;
        }
        outOfReach += high - low > kMaxStretch;
        for (const auto& x : got) outOfReach += x.string >= t.strings || x.fret > kMaxFret;
    }
    std::cout << "    strokes of the bass: " << strokes << "\n";
    CHECK (strokes > 400 && e.droppedEvents() == 0);
    CHECK_NEAR ("strokes of guitars, or of a bass that follows them", others, 0, 0);
    CHECK_NEAR ("strokes and chords out of a hand's reach", outOfReach, 0, 0);
}

TEST ("engine", "to give the player the other instrument lets go of all that is held, and the wheels and the pedal stay where they are")
{
    Heard heard;
    Band b;
    auto& e = *b.engine;
    e.setObserver (&heard);
    const auto bassAt = [&] { return b.part[at (Part::Bass)]; };
    const auto guitarAt = [&] { return b.part[at (Part::GuitarLeft)]; };
    e.setParam (ParamId::PalmDepth, 0);
    e.pitchWheel (-70);
    e.modWheel (0.25f);
    e.pickPosition (0, 0.8f);
    e.sustain (0, true);
    for (const int note : { 28, 35, 40 }) e.noteOn (0, note, 1.0f);
    e.noteOff (0, 35);
    b.run (4800);
    CHECK (heard.rings() == 6);

    e.setParam (ParamId::KeysPlay, 1);
    b.run (4800);
    CHECK (heard.rings() == 0);
    e.noteOff (0, 28); // too late, and nobody's
    e.noteOn (0, 30, 1.0f);
    b.run (4800);
    CHECK (heard.rings() == 1 && bassAt()->strokes == 1 && bassAt()->last.fret == 2 && bassAt()->last.bendCents == -70.0f);
    CHECK (std::abs (bassAt()->last.palm - 0.25f) < 1e-6f && std::abs (bassAt()->last.position - 0.8f) < 0.1f);
    e.noteOff (0, 30);
    b.run (4800);
    CHECK (heard.rings() == 1); // the pedal is still down

    // The vibrato is for the one that plays, and the volume for all.
    const int guitars = guitarAt()->bends, bass = bassAt()->bends;
    e.pressure (0, 1);
    b.run (9600);
    CHECK (guitarAt()->bends == guitars && bassAt()->bends > bass + 20);
    e.setParam (ParamId::KeysPlay, 0);
    b.run (4800);
    CHECK (heard.rings() == 0);
    const int bent = guitarAt()->bends;
    e.noteOn (0, 25, 1.0f);
    b.run (9600);
    CHECK (heard.rings() == 2 && guitarAt()->bends > bent + 20);
    e.pressure (0, 0);
    e.noteOff (0, 25);
    e.sustain (0, false);
    b.run (9600);
    CHECK (heard.rings() == 0);

    // A chord that nobody holds, in the middle of its strum; and one that a pad leaves behind.
    for (const int plays : { 1, 0, 1, 0 })
    {
        e.strum (0, false, 0, 1);
        b.run (960);
        e.setParam (ParamId::KeysPlay, static_cast<float> (plays));
        b.run (9600);
        CHECK (heard.rings() == 0);
        heard.notes.clear();
        e.strumWheel (0, plays == 1 ? 1.0f : 0.0f);
        b.run (9600);
        CHECK (heard.count (Part::Bass) == (plays == 1 ? 2 : 0) && heard.count (Part::GuitarLeft) == (plays == 1 ? 0 : 3));
    }
    e.endStrum (0);
    b.run (4800);
    CHECK (heard.rings() == 0);
}

TEST ("engine", "a riff goes on as it was, whoever plays the keys, and the lowest string of the bass is no riff key")
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (riffHead + "1.1.0 9 0 d 0 2 0.7\n1.1.0 8 2 d 0 2 0.7\n1.3.0 7 5 d 0 1 0.7\n1.4.0 9 3 d 0.3 1 0.7\n", errors);
    const auto line = parseRiff (bassHead + "1.1.0 5 7 d 0 2 0.7\n1.3.0 4 8 d 0 2 0.7\n", errors);
    CHECK (riff.has_value() && line.has_value());
    if (! riff || ! line) return;
    const auto play = [&] (bool changes, const Riff* ofBass)
    {
        Heard heard;
        Band b;
        auto& e = *b.engine;
        e.setObserver (&heard);
        e.setParam (ParamId::BassLock, 1);
        e.setRiff (&*riff, ofBass);
        e.noteOn (0, Engine::kRiffHome, 1.0f);
        std::string all;
        int cut = 0, followed = 0;
        for (int i = 0; i < 60; ++i)
        {
            const auto before = heard.ringing;
            const auto count = heard.notes.size();
            if (changes) e.setParam (ParamId::KeysPlay, static_cast<float> (i % 2));
            b.run (1200); // 25 ms
            const auto part = [&] (Part p) { return heard.ringing[at (p)]; };
            for (std::size_t s = 0; s < 9; ++s) cut += changes && count == heard.notes.size() && i % 20 < 8 && before[at (Part::GuitarLeft)][s] && ! part (Part::GuitarLeft)[s];
            b.run (1200);
        }
        for (const auto& n : heard.notes)
        {
            if (n.part == Part::Bass && ofBass == nullptr) { ++followed; continue; }
            if (n.part == Part::GuitarLeft || n.part == Part::Bass) all += std::to_string (at (n.part)) + "/" + std::to_string (n.stroke.string) + ":" + std::to_string (n.stroke.fret) + "@" + std::to_string (n.time) + " ";
        }
        CHECK (cut == 0 && ((followed > 0) == (ofBass == nullptr)));
        e.noteOff (0, Engine::kRiffHome);
        b.run (9600);
        CHECK (heard.rings() == 0);
        return all;
    };
    for (const auto* ofBass : { static_cast<const Riff*> (nullptr), &*line })
    {
        const auto plain = play (false, ofBass);
        CHECK (plain.size() > 60 && plain == play (true, ofBass));
    }

    // While the bass is played nobody follows the guitars, and its lowest string is B0, where the guitars have a riff key.
    Heard heard;
    Band b;
    auto& e = *b.engine;
    e.setObserver (&heard);
    e.setParam (ParamId::BassLock, 1);
    e.setParam (ParamId::KeysPlay, 1);
    e.setRiff (&*riff);
    e.noteOn (0, Engine::kRiffHome, 1.0f);
    b.run (24000);
    CHECK (heard.count (Part::GuitarLeft) >= 2 && heard.count (Part::Bass) == 0);
    e.noteOff (0, Engine::kRiffHome);
    b.run (4800);
    heard.notes.clear();
    e.noteOn (0, 23, 1.0f);
    b.run (4800);
    CHECK (heard.count (Part::Bass) == 1 && heard.count (Part::GuitarLeft) == 0 && heard.rings() == 1);
    e.noteOff (0, 23);
    e.setParam (ParamId::KeysPlay, 0);
    b.run (4800);
    heard.notes.clear();
    e.noteOn (0, 23, 1.0f);
    b.run (24000);
    CHECK (heard.count (Part::GuitarLeft) >= 2);
    e.noteOff (0, 23);
    b.run (4800);
    CHECK (heard.rings() == 0);
}

TEST ("engine", "keys, riffs and changes of the player's instrument in any order leave nothing ringing")
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (riffHead + "1.1.0 9 0 d 0.9 0.5 0.6\n1.1.480 9 0 u 0.9 0.5 0.5\n1.2.0 9 5 d 0 1 0.7\n1.2.0 8 5 d 0 1 0.7\n1.3.0 9 1 d 0.3 2 0.7\n", errors);
    const auto line = parseRiff (bassHead + "1.1.0 5 7 d 0 2 0.7\n1.3.0 4 8 d 0 2 0.7\n", errors);
    int hung = 0, wrong = 0, onBass = 0, onGuitar = 0;
    for (std::uint64_t seed = 1; seed <= 8; ++seed)
    {
        Heard heard;
        Band b;
        auto& e = *b.engine;
        e.setObserver (&heard);
        Rng dice (seed);
        if (seed % 2 == 0) e.setParam (ParamId::BassLock, 1);
        for (int i = 0; i < 2000; ++i)
        {
            const float what = dice.uniform();
            if (what < 0.05f)      e.setParam (ParamId::KeysPlay, e.playsBass() ? 0.0f : 1.0f);
            else if (what < 0.08f) e.noteOn (0, 8 + static_cast<int> (dice.uniform() * 8), 1.0f);
            else if (what < 0.12f) for (int k = 0; k < 23; ++k) e.noteOff (0, k);
            else if (what < 0.13f) e.setRiff (dice.uniform() < 0.2f ? nullptr : &*riff, dice.uniform() < 0.5f ? &*line : nullptr);
            else                   anyDeed (dice, Deed::kinds).to (e);
            const auto count = heard.notes.size();
            b.run (120 + static_cast<int> (dice.uniform() * 700));
            for (auto k = count; k < heard.notes.size(); ++k)
            {
                const auto& n = heard.notes[k];
                (n.part == Part::Bass ? onBass : onGuitar) += 1;
                wrong += n.part == Part::Bass && (n.stroke.string >= 5 || n.stroke.fret > kMaxFret);
            }
            b.l.clear(); b.r.clear();
        }
        // Everybody lets go of what they hold: the keys, the pedal, the pad.
        for (int k = 0; k < 128; ++k) e.noteOff (0, k);
        e.sustain (0, false);
        e.endStrum (0);
        b.run (14400);
        hung += heard.rings();
        CHECK (e.droppedEvents() == 0);
    }
    std::cout << "    strokes of the bass " << onBass << ", of the guitars " << onGuitar << "\n";
    CHECK (onBass > 1000 && onGuitar > 1000);
    CHECK_NEAR ("strings that hang after 16,000 events", hung, 0, 0);
    CHECK_NEAR ("notes that a bass has not got", wrong, 0, 0);
}

TEST ("engine", "600 changes of who plays the keys, with chords, slides and a riff under them: nothing allocated, clicked or lost")
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (riffHead + "1.1.0 9 0 d 0 1 0.7\n1.3.0 9 5 d 0 1 0.7\n", errors);
    const auto e = createEngine (Engine::Mode::Instrument);
    e->prepare (48000, 256);
    e->setRiff (&*riff);
    Rng dice (8);
    std::vector<float> l, r, blockL (256), blockR (256);
    std::vector<double> changes;
    l.reserve (256 * 6000);
    r.reserve (256 * 6000);
    int allocated = 0;
    for (int block = 0; block < 6000; ++block) // 32 s
    {
        const bool change = block % 10 == 9;
        if (change) changes.push_back ((block * 256.0 + e->latencySamples()) / 48000);
        {
            const AllocationCounter counter;
            if (change) e->setParam (ParamId::KeysPlay, e->playsBass() ? 0.0f : 1.0f);
            if (block % 3 == 0) anyDeed (dice, Deed::Mode).to (*e);
            if (block % 1500 == 700) e->noteOn (0, Engine::kRiffHome, 1.0f);
            if (block % 1500 == 1200) e->noteOff (0, Engine::kRiffHome);
            e->process (blockL.data(), blockR.data(), 256, {});
            allocated += counter.count();
        }
        l.insert (l.end(), blockL.begin(), blockL.end());
        r.insert (r.end(), blockR.begin(), blockR.end());
    }
    CHECK_NEAR ("allocations", allocated, 0, 0);
    CHECK (e->droppedEvents() == 0 && measure::rmsDb (l) > -40);
    // A sharp wave looks like a break here and there. After a change that may not be more often than elsewhere.
    int after = 0, elsewhere = 0;
    for (const auto* side : { &l, &r })
        for (const auto& c : measure::clicks (*side, 48000))
        {
            const auto next = std::upper_bound (changes.begin(), changes.end(), c.seconds + 0.001);
            (next != changes.begin() && c.seconds - *(next - 1) < 0.015 ? after : elsewhere) += 1; // 15 of 53 ms
        }
    std::cout << "    breaks in the wave: " << after << " in the 15 ms after a change, " << elsewhere << " in the 38 ms before the next\n";
    CHECK (after <= 2 + elsewhere * 15 / 38 * 2);
}

TEST ("engine", "a board that empties under four takes gives the same bytes at every block size")
{
    const auto play = [] (int blockSize)
    {
        const auto e = createEngine (Engine::Mode::Instrument);
        e->prepare (48000, blockSize);
        e->setParam (ParamId::GuitarTakes, 2); // four
        e->setParam (ParamId::GuitarLevel, -3.3f); // a level is applied before or after the sum, which rounds in another way
        std::vector<float> l (12 * 4000), r (l.size());
        for (int step = 0; step < 12; ++step)
        {
            std::string why;
            if (step == 0) for (const int note : { 25, 32, 37 }) e->noteOn (0, note, 1.0f);
            if (step > 0) e->setBoard (BoardKind::Guitar, parseBoard (step % 2 == 1 ? "| paine.1" : "", why).value());
            for (int done = 0; done < 4000;)
            {
                const int n = std::min (4000 - done, blockSize);
                const auto from = static_cast<std::size_t> (step * 4000 + done);
                e->process (l.data() + from, r.data() + from, n, {});
                done += n;
            }
        }
        l.insert (l.end(), r.begin(), r.end());
        return l;
    };
    const auto wanted = play (4000);
    CHECK (measure::rmsDb (wanted) > -40);
    for (const int size : { 64, 333 })
    {
        const auto cut = play (size);
        int different = 0;
        for (std::size_t i = 0; i < cut.size(); ++i) different += std::bit_cast<std::uint32_t> (cut[i]) != std::bit_cast<std::uint32_t> (wanted[i]);
        CHECK_NEAR ("blocks of " + std::to_string (size) + ", other samples", different, 0, 0);
    }
}

TEST ("engine", "the kill switch cuts the guitar off, whoever holds it, and the strings ring on behind it")
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (riffHead + "1.1.0 9 0 d 0 4 0.8\n1.2.0 kill 1\n", errors);
    CHECK (riff.has_value());
    constexpr int kBlock = 480, kBeat = 24000; // the second beat is cut, at 120 to the minute
    enum By { Nobody, Knob, Key, TheRiff, KnobAndKey, RiffAlone };
    struct Switch : Heard
    {
        void killed (std::int64_t t, bool down) noexcept override { moves.push_back ({ t, down }); }
        std::vector<std::pair<std::int64_t, bool>> moves;
    };
    const auto play = [&] (By by, bool bass, const char* board, Switch& seen)
    {
        const auto e = createEngine (Engine::Mode::Instrument);
        e->prepare (48000, kBlock);
        e->setObserver (&seen);
        if (*board != 0) { std::string why; e->setBoard (BoardKind::Guitar, parseBoard (board, why).value()); }
        if (bass) e->setParam (ParamId::KeysPlay, 1);
        auto given = *riff;
        if (by != TheRiff) given.kills.clear();
        e->setRiff (&given);
        std::vector<float> l (4 * kBeat), r (l.size());
        for (int at = 0; at < 4 * kBeat; at += kBlock)
        {
            if (at == 0) e->noteOn (0, bass ? 30 : by == TheRiff || by == RiffAlone ? Engine::kRiffHome : 25, 0.8f);
            const bool down = at == kBeat, up = at == 2 * kBeat;
            if (by == Knob || by == KnobAndKey) { if (down || up) e->setParam (ParamId::GuitarKill, down ? 1.0f : 0.0f); }
            if (by == Key && down) e->noteOn (0, Hand::kKill, 1.0f);
            if (by == Key && up) e->noteOff (0, Hand::kKill);
            if (by == KnobAndKey && at == kBeat + kBeat / 2) e->noteOn (0, Hand::kKill, 0.1f);
            if (by == KnobAndKey && at == 2 * kBeat + kBeat / 2) e->noteOff (0, Hand::kKill);
            e->process (l.data() + at, r.data() + at, kBlock, { 120, 0, false });
        }
        return std::pair { l, r };
    };
    const auto level = [] (const std::vector<float>& x, double fromBeat, double toBeat)
    {
        return measure::rmsDb (measure::Signal (x).subspan (static_cast<std::size_t> (fromBeat * kBeat), static_cast<std::size_t> ((toBeat - fromBeat) * kBeat)));
    };
    Switch none, seen;
    const auto note = play (Nobody, false, "", none), played = play (RiffAlone, false, "", none);
    CHECK (none.moves.empty() || ! none.moves.back().second);
    for (const By by : { Knob, Key, TheRiff, KnobAndKey })
    {
        seen.moves.clear();
        const auto cut = play (by, false, "", seen);
        const auto& whole = by == TheRiff ? played : note;
        for (const auto& [x, y] : { std::pair { &cut.first, &whole.first }, std::pair { &cut.second, &whole.second } })
        {
            CHECK_NEAR ("before, dB", level (*x, 0.2, 0.9) - level (*y, 0.2, 0.9), 0, 1);
            CHECK (level (*x, 1.1, 1.95) < -80);
            CHECK ((level (*x, 2.05, 2.45) < -80) == (by == KnobAndKey)); // the key still holds what the knob let go
            CHECK_NEAR ("after, dB", level (*x, 2.6, 3.4) - level (*y, 2.6, 3.4), 0, 1); // no new stroke: the string rang on
        }
        std::erase_if (seen.moves, [] (const auto& m) { return m.first == 0; }); // where it starts from
        CHECK (seen.moves.size() == 2 && seen.moves[0].second && ! seen.moves[1].second);
        if (seen.moves.size() == 2)
        {
            CHECK_NEAR ("goes down, samples", static_cast<double> (seen.moves[0].first), kBeat, by == TheRiff ? 1 : 0);
            CHECK_NEAR ("comes up, samples", static_cast<double> (seen.moves[1].first), by == KnobAndKey ? 2.5 * kBeat : 2 * kBeat, by == TheRiff ? 1 : 0);
        }
    }
    // What the pedals still have to say comes out: the switch is in the guitar.
    const auto echo = play (Key, false, "| kaiku.1", seen);
    CHECK (level (echo.first, 1.1, 1.95) > -60);
    // The bass has no such switch.
    const auto bass = play (Nobody, true, "", none);
    CHECK (level (bass.first, 0.2, 0.9) > -60);
    CHECK (bass == play (Key, true, "", seen) && bass == play (Knob, true, "", seen));
}

TEST ("engine", "a reset and all-notes-off let the kill switch go, but for the knob's")
{
    const auto e = createEngine (Engine::Mode::Instrument);
    e->prepare (48000, 480);
    std::vector<float> l (480), r = l;
    const auto sounds = [&]
    {
        e->noteOn (0, 25, 0.8f);
        for (int i = 0; i < 20; ++i) e->process (l.data(), r.data(), 480, {});
        return measure::rmsDb (l) > -60;
    };
    CHECK (sounds());
    e->noteOn (0, Hand::kKill, 1.0f);
    CHECK (! sounds());
    e->allNotesOff (0);
    CHECK (sounds());
    e->noteOn (0, Hand::kKill, 1.0f);
    CHECK (! sounds());
    e->reset (3);
    CHECK (sounds());
    e->setParam (ParamId::GuitarKill, 1);
    CHECK (! sounds());
    e->allNotesOff (0);
    CHECK (! sounds());
    e->reset (3);
    CHECK (! sounds());
    e->setParam (ParamId::GuitarKill, 0);
    CHECK (sounds());
}

TEST ("engine", "the six-string: six strings in its own tuning, riffs in their key, and no string left ringing at the change")
{
    struct Rings : PerformanceObserver
    {
        void played (Part p, std::int64_t, const Stroke& s) noexcept override { if (p == Part::GuitarLeft) { on[s.string] = true; last = s; ++strokes; highest = std::max<int> (highest, s.string); } }
        void released (Part p, std::int64_t, const Release& r) noexcept override { if (p == Part::GuitarLeft) on[r.string] = false; }
        int count() const { return static_cast<int> (std::count (on.begin(), on.end(), true)); }
        std::array<bool, kMaxStrings> on {};
        Stroke last;
        int strokes = 0, highest = 0;
    } seen;
    const auto e = createEngine (Engine::Mode::Instrument);
    e->prepare (48000, 480);
    e->setObserver (&seen);
    std::vector<float> l (480), r = l;
    const auto run = [&] (int blocks) { for (int i = 0; i < blocks; ++i) e->process (l.data(), r.data(), 480, { 120, 0, false }); return measure::rmsDb (l); };
    for (const int note : { 25, 32, 64 }) e->noteOn (0, note, 0.9f);
    run (10);
    CHECK (seen.count() == 3);
    e->setParam (ParamId::GuitarModel, 1);
    run (10);
    CHECK (seen.count() == 0);
    for (const int note : { 25, 32, 64 }) e->noteOff (0, note);
    e->noteOn (0, 37, 0.9f);
    CHECK (run (20) > -60 && seen.count() == 1 && seen.last.string == 0 && seen.last.fret == 0);
    e->noteOff (0, 37);
    seen.strokes = 0;
    e->noteOn (0, 85, 0.9f); // the last fret of its highest string
    run (10);
    CHECK (seen.strokes == 1 && seen.last.string == 5 && seen.last.fret == 24);
    e->noteOff (0, 85);
    run (10);

    // A riff on the lowest string: the same frets an octave up. And back on the nine-string while its key is held.
    std::vector<TextError> errors;
    const auto riff = parseRiff (riffHead + "1.1.0 9 0 d 0 1 0.9\n1.2.0 9 3 d 0 1 0.9\n1.3.0 8 5 d 0 1 0.9\n1.3.0 9 5 d 0 1 0.9\n1.4.0 3 2 d 0 1 0.9\n", errors);
    e->setRiff (&*riff);
    seen.strokes = seen.highest = 0;
    e->noteOn (0, Engine::kRiffHome, 1.0f);
    run (190);
    CHECK (seen.strokes == 5 && seen.highest < 6);
    e->setParam (ParamId::GuitarModel, 0);
    seen.strokes = seen.highest = 0;
    run (190);
    CHECK (seen.strokes == 5 && seen.highest == 6);
    e->noteOff (0, Engine::kRiffHome);
    run (10);
    CHECK (seen.count() == 0);
}

TEST ("engine", "the whole instrument gives the same bytes at every block size")
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (riffHead + "1.1.0 9 0 d 0.9 0.5 0.6\n1.1.480 9 0 u 0.9 0.5 0.5\n1.2.0 9 5 d 0 1 0.7\n1.2.0 8 5 d 0 1 0.7\n1.3.0 9 1 d 0.3 2 0.7\n1.2.480 kill 0.25\n", errors);
    constexpr int kEvery = 2048, kSteps = 280; // what is not a note changes between blocks, at these places
    const auto play = [&] (int blockSize)
    {
        const auto e = createEngine (Engine::Mode::Instrument);
        e->prepare (48000, blockSize == 0 ? 700 : blockSize);
        Impulse impulse;
        impulse.l.assign (300, 0.0f);
        impulse.l[0] = 1;
        impulse.l[200] = -0.5f;
        e->setOwnCabinet (impulse);
        e->setRiff (&*riff);
        Rng script (99), cuts (static_cast<std::uint64_t> (blockSize) + 1);
        std::vector<float> l (static_cast<std::size_t> (kEvery * kSteps)), r (l.size());
        struct Event { int time; std::function<void (int)> does; };
        for (int step = 0; step < kSteps; ++step)
        {
            const auto one = [&] { return script.uniform(); };
            const auto choice = [&] (ParamId p) { e->setParam (p, std::floor (one() * static_cast<float> (paramInfo (p).steps))); };
            switch (static_cast<int> (one() * 13))
            {
                case 12: choice (ParamId::GuitarModel); break;
                case 0: choice (ParamId::AmpModel); break;
                case 1: choice (ParamId::CabModel); break;
                case 2: choice (ParamId::GuitarTakes); break;
                case 3: choice (ParamId::BassLock); break;
                case 4: choice (ParamId::GuitarPickup); break;
                case 5: choice (ParamId::BassAmp); choice (ParamId::BassHand); break;
                case 6: choice (ParamId::StrumMode); break;
                case 7: e->setParam (ParamId::MachineLevel, one()); break;
                case 9: choice (ParamId::KeysPlay); break;
                case 10: choice (ParamId::GuitarKill); break;
                case 8:
                {
                    static constexpr std::array boards { "paine.1 | usva.1 kaiku.1", "| isku.1", "routa.1 |", "" };
                    const std::string text = boards[static_cast<std::size_t> (one() * 4)];
                    std::string why;
                    e->setBoard (BoardKind::Guitar, parseBoard (text, why).value());
                    break;
                }
                default: break;
            }
            std::vector<Event> events;
            const auto add = [&] (auto f) { events.push_back ({ static_cast<int> (one() * kEvery), f }); };
            const int note = 25 + static_cast<int> (one() * 30), key = static_cast<int> (one() * 24);
            const float amount = one();
            if (step % 2 == 0) add ([&, note, amount] (int o) { e->noteOn (o, note, amount); });
            if (step % 3 == 0) add ([&, note] (int o) { e->noteOff (o, note); });
            if (step % 9 == 0) add ([&, key] (int o) { e->noteOn (o, key, 1.0f); });
            if (step % 13 == 0) add ([&, key] (int o) { for (int k = 0; k < 24; ++k) e->noteOff (o, k); (void) key; });
            if (step % 5 == 0) add ([&, amount] (int o) { e->pressure (o, amount); });
            if (step % 7 == 0) add ([&, amount] (int o) { e->expression (o, 0.5f + 0.5f * amount); });
            if (step % 4 == 0) add ([&, amount] (int o) { e->strumWheel (o, amount); });
            if (step % 11 == 0) add ([&, amount] (int o) { e->strum (o, amount < 0.5f, amount, 1.0f); });
            if (step % 17 == 0) add ([&, amount] (int o) { e->pickPosition (o, amount); });
            if (step % 23 == 0) add ([&] (int o) { e->allNotesOff (o); });
            if (step % 6 == 0) add ([&] (int o) { e->noteOn (o, Hand::kKill, 1.0f); });
            if (step % 6 == 1) add ([&] (int o) { e->noteOff (o, Hand::kKill); });
            if (step % 19 == 0) add ([&, step] (int o) { e->sustain (o, step % 2 == 0); });
            if (step % 8 == 0) add ([&, note, amount] (int o) { e->bend (o, note, 200 * amount); });
            if (step % 21 == 0) add ([&, amount] (int o) { e->pitchWheel (100 * amount, o); e->modWheel (amount, o); });
            std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.time < b.time; });
            std::size_t next = 0;
            for (int done = 0; done < kEvery;)
            {
                const int n = std::min (kEvery - done, blockSize > 0 ? blockSize : 1 + static_cast<int> (cuts.uniform() * 700));
                for (; next < events.size() && events[next].time < done + n; ++next) events[next].does (events[next].time - done);
                const auto from = static_cast<std::size_t> (step * kEvery + done);
                e->process (l.data() + from, r.data() + from, n, { 100, (step * kEvery + done) * 100 / (60.0 * 48000), step > 100 });
                done += n;
            }
        }
        CHECK (e->droppedEvents() == 0);
        l.insert (l.end(), r.begin(), r.end());
        return l;
    };
    const auto wanted = play (2048);
    CHECK (measure::rmsDb (wanted) > -40);
    for (const int size : { 64, 333, 0 })
    {
        const auto cut = play (size);
        std::size_t same = 0;
        while (same < cut.size() && std::bit_cast<std::uint32_t> (cut[same]) == std::bit_cast<std::uint32_t> (wanted[same])) ++same;
        CHECK_NEAR ((size > 0 ? "blocks of " + std::to_string (size) : std::string ("blocks of random sizes")) + ", samples that differ from the first difference on",
                    static_cast<double> (cut.size() - same), 0, 0);
    }
}
