#include "Test.h"
#include "measure/Measure.h"
#include "measure/Wav.h"
#include "render/Render.h"
#include <tkt/Rng.h>
#include <algorithm>
#include <cstdio>
#include <numbers>

using namespace tkt;
using namespace tkt::measure;
using std::numbers::pi;

static std::vector<float> sine (double hz, double db, double seconds, int rate, double phase = 0)
{
    std::vector<float> x (static_cast<std::size_t> (std::llround (seconds * rate)));
    const double a = std::pow (10.0, db / 20);
    for (std::size_t i = 0; i < x.size(); ++i)
        x[i] = static_cast<float> (a * std::sin (2 * pi * hz * static_cast<double> (i) / rate + phase));
    return x;
}

static double stereoLoudness (const std::vector<float>& x, int rate)
{
    const Signal both[] = { x, x };
    return loudness (both, rate).value_or (-999);
}

TEST ("measure", "loudness: a 1 kHz sine at -23 dBFS in both channels is -23 LUFS")
{
    for (const int rate : { 44100, 48000, 96000, 192000 })
        CHECK_NEAR (std::to_string (rate) + " Hz, LUFS", stereoLoudness (sine (1000, -23, 20, rate), rate), -23, 0.1);
}

TEST ("measure", "loudness: the gates ignore quiet stretches (EBU Tech 3341, cases 3 and 4)")
{
    auto x = sine (1000, -36, 10, 48000);
    const auto loud = sine (1000, -23, 60, 48000), quiet = sine (1000, -36, 10, 48000), silent = sine (1000, -72, 10, 48000);
    x.insert (x.end(), loud.begin(), loud.end());
    x.insert (x.end(), quiet.begin(), quiet.end());
    CHECK_NEAR ("case 3, LUFS", stereoLoudness (x, 48000), -23, 0.1);
    x.insert (x.begin(), silent.begin(), silent.end());
    x.insert (x.end(), silent.begin(), silent.end());
    CHECK_NEAR ("case 4, LUFS", stereoLoudness (x, 48000), -23, 0.1);
    CHECK (! loudness (std::vector<Signal> { Signal (x).first (1000) }, 48000));
}

TEST ("measure", "true peak: finds peaks between the samples")
{
    const auto quarter = sine (12000, 0, 1, 48000, pi / 4);
    CHECK_NEAR ("quarter-rate sine at 45 degrees, sample peak dBFS", samplePeakDb (quarter), -3.01, 0.01);
    // Skip the hard start, whose own overshoot is real but not what is asked here.
    auto faded = quarter;
    for (std::size_t i = 0; i < 4800; ++i) { const auto g = static_cast<float> (i) / 4800.0f; faded[i] *= g; faded[faded.size() - 1 - i] *= g; }
    CHECK_NEAR ("the same, true peak dBTP", truePeakDb (faded), 0, 0.1);

    for (const auto& [divisor, degrees] : { std::pair { 6.0, 60.0 }, { 8.0, 67.5 } })
    {
        auto x = sine (48000 / divisor, -6, 1, 48000, degrees * pi / 180);
        for (std::size_t i = 0; i < 4800; ++i) { const auto g = static_cast<float> (i) / 4800.0f; x[i] *= g; x[x.size() - 1 - i] *= g; }
        CHECK_NEAR ("rate / " + std::to_string (static_cast<int> (divisor)) + ", sample peak " + std::to_string (samplePeakDb (x)) + ", true peak dBTP", truePeakDb (x), -6, 0.2);
    }
}

TEST ("measure", "third octaves: a sine lands in its band, and white noise rises 1 dB a band")
{
    auto x = sine (1000, -20, 10, 48000);
    for (std::size_t i = 0; i < 480; ++i) { const auto g = static_cast<float> (i) / 480.0f; x[i] *= g; x[x.size() - 1 - i] *= g; } // no click
    for (const auto& b : thirdOctaves (x, 48000))
    {
        if (b.hz == 1000) CHECK_NEAR ("1 kHz band, dBFS RMS", b.db, -23.01, 0.05);
        if (b.hz <= 500 || b.hz >= 2000) CHECK (b.db < -80);
    }

    Rng rng (1);
    std::vector<float> noise (48000 * 60);
    for (auto& v : noise) v = 0.5f * rng.bipolar();
    double low = 0, high = 0;
    for (const auto& b : thirdOctaves (noise, 48000)) { if (b.hz == 100) low = b.db; if (b.hz == 10000) high = b.db; }
    CHECK_NEAR ("white noise, 10 kHz band above the 100 Hz band, dB", high - low, 20, 0.5);
    // Uniform noise of +-0.5 has an RMS of 0.2887; the 10 kHz band holds 2308 Hz of 24000.
    CHECK_NEAR ("white noise, 10 kHz band, dBFS", high, 20 * std::log10 (0.5 / std::sqrt (3.0)) + 10 * std::log10 (2307.7 / 24000), 0.2);
}

TEST ("measure", "pitch: within 1 cent down to 23 Hz")
{
    const double notes[] = { 23.12, 30.87, 34.65, 82.41 };
    for (const int rate : { 44100, 48000, 192000 })
        for (const double hz : notes)
        {
            const auto name = std::to_string (hz) + " Hz at " + std::to_string (rate) + ", ";
            const auto check = [&] (const char* what, const std::vector<float>& x)
            {
                const auto found = pitch (x, rate);
                CHECK_NEAR (name + what + ", cents", found ? cents (*found, hz) : 9999, 0, 1);
            };

            check ("sine", sine (hz, -12, 0.5, rate, 0.7));

            // A weak fundamental under strong harmonics, dying fast, in noise, three periods long.
            Rng rng (9);
            const auto build = [&] (double seconds, double tau, double noise)
            {
                std::vector<float> x (static_cast<std::size_t> (seconds * rate));
                for (std::size_t i = 0; i < x.size(); ++i)
                {
                    const double t = static_cast<double> (i) / rate;
                    double v = 0.1 * std::sin (2 * pi * hz * t + 0.3);
                    for (int k = 2; k <= 20; ++k) v += std::sin (2 * pi * hz * k * t + k * k) / k;
                    x[i] = static_cast<float> (0.2 * v * std::exp (-t / tau) + noise * static_cast<double> (rng.bipolar()));
                }
                return x;
            };
            check ("weak fundamental", build (0.5, 1e9, 0));
            check ("palm-mute decay, 3 periods", build (3 / hz, 0.12, 0));
            check ("decay and noise at -46 dB", build (0.5, 0.5, 0.001));
        }
    CHECK_NEAR ("no octave error at 1 kHz, cents", cents (pitch (sine (1000, -12, 0.2, 48000), 48000).value_or (1), 1000), 0, 1);

    Rng rng (2);
    std::vector<float> noise (24000);
    for (auto& v : noise) v = rng.bipolar();
    CHECK (! pitch (noise, 48000));
    CHECK (! pitch (std::vector<float> (24000), 48000));
    CHECK (! pitch (sine (23.12, -12, 0.09, 48000), 48000)); // barely two periods: too short to say
}

TEST ("measure", "decay: a known exponential")
{
    for (const double hz : { 23.12, 34.65, 440.0 })
        for (const double perSecond : { 70.0, 20.0 }) // dB
        {
            auto x = sine (hz, -6, 1, 48000);
            for (std::size_t i = 0; i < x.size(); ++i) x[i] *= static_cast<float> (std::pow (10.0, -perSecond * static_cast<double> (i) / 48000 / 20));
            const auto d = decay (x, 48000, hz);
            const auto name = std::to_string (hz) + " Hz falling " + std::to_string (static_cast<int> (perSecond)) + " dB/s, ";
            CHECK_NEAR (name + "at 0.1 s", d.at100ms.value_or (99), -perSecond * 0.1, 0.1);
            CHECK_NEAR (name + "at 0.3 s", d.at300ms.value_or (99), -perSecond * 0.3, 0.1);
        }
    CHECK (! decay (sine (100, 0, 0.105, 48000), 48000, 100).at100ms); // the note ends too soon

    // Many harmonics, a tight mute, and a note that is over just after 0.1 s.
    std::vector<float> chug (static_cast<std::size_t> (0.125 * 48000));
    for (std::size_t i = 0; i < chug.size(); ++i)
        for (int k = 1; k <= 20; ++k)
            chug[i] += static_cast<float> (0.1 / k * std::sin (2 * pi * 34.65 * k * static_cast<double> (i) / 48000 + k * k) * std::pow (10.0, -70.0 * static_cast<double> (i) / 48000 / 20));
    CHECK_NEAR ("a rich 34.65 Hz chug of 125 ms falling 70 dB/s, at 0.1 s", decay (chug, 48000, 34.65).at100ms.value_or (99), -7, 0.1);
}

TEST ("measure", "gap noise: a known hum after a hard stop")
{
    std::vector<TextError> errors;
    const auto riff = parseRiff ("format: 1\nname: T\ntype: riff\nbpm: 120\nmeter: 4/4\nbars: 1\ntuning: standard\nroot: C#1\n\n1.1.0 1 0 d 0 1 1\n1.3.0 1 0 d 0 1 1\n", errors);
    CHECK (riff.has_value());
    if (! riff) return;

    // Notes of half a second at -10 dBFS; between them a tail for 40 ms, then hum at -62 dBFS.
    const auto loud = sine (1000, -10, 2, 48000), hum = sine (1000, -62, 2, 48000);
    Rendered a;
    a.output.sampleRate = 48000;
    a.strings.resize (loud.size());
    for (std::size_t i = 0; i < loud.size(); ++i)
    {
        const auto inHalf = i % 48000;
        a.strings[i] = inHalf < 24000 + 1920 ? loud[i] : hum[i];
    }
    a.output.channels = { a.strings, a.strings };
    const auto r = analyse (a, *riff, {});
    CHECK (r.gaps.size() == 2);
    for (const auto& g : r.gaps) CHECK_NEAR ("gap, dB under the riff", g.db, -52, 0.1);
}

namespace {
/** Bends the sound by a known amount: harmonic 9 at -40 dB for a tone of 0.25 at full drive. */
struct NinthHarmonic : Processor
{
    void prepare (double, int) override {}
    void reset() noexcept override {}
    void setParam (int, float v) noexcept override { drive = v; }
    void process (float* l, float* r, int n, const Context&) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double x = std::clamp (static_cast<double> (l[i]) * 4, -1.0, 1.0);
            l[i] = r[i] = static_cast<float> (0.25 * (x + 0.01 * static_cast<double> (drive) * std::cos (9 * std::acos (x))));
        }
    }
    int latencySamples() const noexcept override { return 0; }
    float drive = 0;
};
}

TEST ("measure", "aliasing: a known fold, at full drive")
{
    std::vector<std::unique_ptr<Processor>> chain;
    chain.push_back (std::make_unique<NinthHarmonic>());
    Engine e (nullptr, std::move (chain));
    const auto a = aliasTest (e, {}, 48000, 128);
    CHECK_NEAR ("tone, dBFS", a.toneDb, -12.04, 0.05);
    CHECK_NEAR ("alias, dB under the tone", a.worstDb, -40, 0.05);
    CHECK_NEAR ("alias, Hz (9 x tone folded at 48 kHz)", a.worstHz, 48000 - 9 * a.toneHz + 0, 1);
    CHECK_NEAR ("all aliases together, dB", a.totalDb, -40, 0.1);

    const auto clean = createEngine (Engine::Mode::Effect);
    const auto c = aliasTest (*clean, {}, 48000, 128);
    std::cout << "    placeholder amp: " << c.worstDb << " dB\n";
    CHECK (c.worstDb < -120);
}

TEST ("measure", "a WAV file comes back as it was written")
{
    const auto x = sine (100, -3, 0.1, 44100);
    const std::string path = "tkt_roundtrip_test.wav";
    writeFile (path, wavBytes ({ 44100, { x, x } }));
    const auto back = readWav (path);
    std::remove (path.c_str());
    CHECK (back.sampleRate == 44100 && back.channels.size() == 2 && back.channels[0] == x && back.channels[1] == x);
}
