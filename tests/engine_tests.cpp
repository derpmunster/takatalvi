#include "Play.h"
#include "Test.h"
#include "measure/Measure.h"
#include <algorithm>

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
                CHECK (measure::rmsDb (l) < -120);
            }
        }
}

TEST ("engine", "the lowest string at full force peaks near -12 dBFS and is in tune at every rate")
{
    for (const int rate : { 44100, 48000, 96000, 192000 })
    {
        const auto e = createEngine (Engine::Mode::Instrument);
        e->prepare (rate, 128);
        std::vector<float> l (static_cast<std::size_t> (rate)), r = l;
        e->noteOn (0, 25, 1.0f);
        e->process (l.data(), r.data(), rate, {});
        const auto hz = measure::pitch (measure::Signal (l).subspan (static_cast<std::size_t> (rate) / 20), rate);
        CHECK (hz.has_value());
        CHECK_NEAR (std::to_string (rate) + " Hz, peak dBFS", measure::samplePeakDb (l), -12, 3);
        CHECK_NEAR ("cents", measure::cents (hz.value_or (1), Tuning::guitarStandard().frequency (0, 0)), 0, 1);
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
    CHECK (measure::rmsDb (measure::Signal (l).subspan (24000)) < -120);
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
    CHECK (measure::rmsDb (measure::Signal (l).subspan (24000)) < -120);
}
