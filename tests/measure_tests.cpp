#include "Test.h"
#include "measure/Measure.h"
#include "measure/Wav.h"
#include "render/Render.h"
#include <tkt/Models.h>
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
    auto& strings = a.strings[0];
    strings.resize (loud.size());
    for (std::size_t i = 0; i < loud.size(); ++i)
    {
        const auto inHalf = i % 48000;
        strings[i] = inHalf < 24000 + 1920 ? loud[i] : hum[i];
    }
    a.output = a.band = a.parts[0] = { 48000, { strings, strings } };
    a.strings[1] = strings;
    a.parts[1] = a.parts[0];
    for (const std::int64_t at : { 0, 48000 })
        for (auto* played : { &a.played[0], &a.played[1] })
        {
            Stroke s;
            s.string = 8;
            played->push_back ({ at, false, s });
            played->push_back ({ at + 24000, true, s });
        }
    const auto r = analyse (a, makeSession (*riff, {}, {}, 1), {});
    CHECK (r.gaps.size() == 2);
    for (const auto& g : r.gaps) CHECK_NEAR ("gap, dB under the riff", g.db, -52, 0.1);
}

namespace {
/** Bends the sound by a known amount: harmonic 9 at -40 dB for a tone of 0.25 at full drive. */
struct NinthHarmonic : Processor
{
    void prepare (double, int) override {}
    void reset() noexcept override {}
    void setParam (int index, float v) noexcept override { if (index == 0) drive = v; }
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
    Engine e (Engine::GuitarChain { nullptr, std::make_unique<NinthHarmonic>(), nullptr });
    const auto a = aliasTest (e, {}, 48000, 128);
    CHECK_NEAR ("tone, dBFS", a.toneDb, -12.04, 0.05);
    CHECK_NEAR ("alias, dB under the tone", a.worstDb, -40, 0.05);
    CHECK_NEAR ("alias, Hz (9 x tone folded at 48 kHz)", a.worstHz, 48000 - 9 * a.toneHz + 0, 1);
    CHECK_NEAR ("all aliases together, dB", a.totalDb, -40, 0.1);

    const auto clean = createEngine (Engine::Mode::Effect);
    const auto c = aliasTest (*clean, {}, 48000, 128);
    std::cout << "    guitar amp and cabinet: " << c.worstDb << " dB\n";
    CHECK (c.worstDb < -60); // the brief's limit
}

namespace {
/** A driven riff of eight tight chugs on C#1, each a hard and clean stroke: 140 partials that start
    within 0.3 ms, the noise of the pick, a high-gain stage and a speaker's roll-off. */
std::vector<float> chugs (int rate)
{
    std::vector<double> dry (static_cast<std::size_t> (2 * rate));
    Rng rng (6);
    for (int stroke = 0; stroke < 8; ++stroke)
    {
        const auto start = static_cast<std::size_t> (stroke * rate / 4) + 100;
        for (std::size_t i = 0; i < static_cast<std::size_t> (rate / 4) - 200; ++i)
        {
            const double t = static_cast<double> (i) / rate;
            double v = 0;
            for (int k = 1; k <= 140; k += k < 20 ? 1 : 3)
                v += std::sin (2 * pi * 34.65 * k * t + k * k * 0.7) / std::sqrt (k) * std::exp (-t * (8 + 0.6 * k));
            const double rise = std::min (1.0, t / 0.0003), end = std::min (1.0, (0.24 - t) / 0.01);
            dry[start + i] = rise * std::max (0.0, end) * (0.2 * v + 0.3 * static_cast<double> (rng.bipolar()) * std::exp (-t / 0.003));
        }
    }
    std::vector<float> out (dry.size());
    double a = 0, b = 0;
    const double c = 1 - std::exp (-2 * pi * 5000 / rate);
    for (std::size_t i = 0; i < dry.size(); ++i)
    {
        a += c * (std::tanh (12 * dry[i]) - a);
        b += c * (a - b);
        out[i] = static_cast<float> (0.4 * b);
    }
    return out;
}
}

TEST ("measure", "clicks: quiet on hard clean strokes, and finds planted breaks")
{
    for (const int rate : { 44100, 48000, 96000 })
    {
        const auto clean = chugs (rate);
        CHECK_NEAR (std::to_string (rate) + " Hz, clicks in eight clean driven chugs", static_cast<double> (clicks (clean, rate).size()), 0, 0);

        // Without any noise of the pick, straight out of silence: a corner, not a jump.
        std::vector<float> bare (static_cast<std::size_t> (rate));
        for (std::size_t i = bare.size() / 4; i < bare.size(); ++i)
        {
            const double t = static_cast<double> (i - bare.size() / 4) / rate;
            for (int k = 1; k <= 140; ++k) bare[i] += static_cast<float> (0.05 * std::sin (2 * pi * 34.65 * k * t) * std::exp (-t * (5 + 0.3 * k)));
        }
        CHECK_NEAR (std::to_string (rate) + " Hz, clicks in a bare pluck out of silence", static_cast<double> (clicks (bare, rate).size()), 0, 0);

        const double peak = samplePeakDb (clean);
        struct Place { const char* name; double seconds; bool rings, masked; };
        for (const auto& place : { Place { "ringing", 1.13, true, false }, Place { "in a gap", 0.245, false, false },
                                    Place { "2.6 ms before a stroke, a known blind spot", 0.2495, false, true } })
            for (const double under : { 20.0, 30.0, 40.0, 50.0 })
            {
                // A jump: from here on the wave is shifted, and slides back within 5 ms as it would in a filter.
                auto x = clean;
                const auto at = static_cast<std::size_t> (place.seconds * rate);
                const double h = std::pow (10.0, (peak - under) / 20);
                for (std::size_t i = at; i < x.size(); ++i) x[i] += static_cast<float> (h * std::exp (-static_cast<double> (i - at) / (0.005 * rate)));
                const auto found = clicks (x, rate);
                const bool hit = found.size() == 1 && std::abs (found[0].seconds - place.seconds) < 0.001;
                std::cout << "    " << rate << " Hz, jump " << under << " dB under the peak, " << place.name << ": "
                          << (hit ? "found, read as " + std::to_string (found[0].stepDb - peak) + " dB" : found.empty() ? "missed" : "wrong place") << "\n";
                if (! place.masked && (under <= 30 || ! place.rings)) CHECK (hit);
            }

        auto dropped = clean;
        const auto at = static_cast<std::size_t> (1.13 * rate);
        for (std::size_t i = at; i < at + 64; ++i) dropped[i] = 0;
        CHECK (! clicks (dropped, rate).empty());

        auto stray = clean;
        stray[at] += static_cast<float> (std::pow (10.0, (peak - 30) / 20));
        CHECK (clicks (stray, rate).size() == 1);
    }
}

TEST ("measure", "clicks: quiet on hard strokes of our own strings")
{
    for (const bool bass : { false, true })
        for (int string = 0; string < (bass ? 5 : 9); ++string)
        {
            const auto strings = bass ? makeBass (BassHand::Pick) : makeGuitar (PickupKind::TightHumbucker);
            strings->setTuning (bass ? Tuning::bassStandard() : Tuning::guitarStandard());
            strings->prepare (48000, 48000);
            strings->reset (static_cast<std::uint64_t> (string) + 1);
            std::vector<float> x (44800);
            strings->process (x.data() + 0, 4800);
            Stroke s;
            s.string = static_cast<std::uint8_t> (string);
            strings->stroke (s);
            strings->process (x.data() + 4800, 40000);
            const auto found = clicks (x, 48000);
            for (const auto& c : found) std::cout << "    " << (bass ? "bass" : "guitar") << " string " << string << ": " << c.seconds << " s, " << c.stepDb << " dBFS\n";
            CHECK (found.empty());
        }
}

TEST ("measure", "correlation: a delayed copy is found, and noise is like nothing")
{
    Rng rng (3);
    std::vector<float> a (48000), b (48000), other (48000);
    for (auto& v : a) v = rng.bipolar();
    for (auto& v : other) v = rng.bipolar();
    for (std::size_t i = 200; i < b.size(); ++i) b[i] = -0.5f * a[i - 200];
    CHECK_NEAR ("the same", correlation (a, a), 1, 1e-6);
    CHECK_NEAR ("a delayed copy, unmoved", correlation (a, b), 0, 0.03);
    for (auto& v : b) v = -v;
    CHECK_NEAR ("a copy 200 samples late, moved", bestCorrelation (a, b, 720), 1, 0.01);
    CHECK_NEAR ("the copy 200 samples early, moved", bestCorrelation (b, a, 720), 1, 0.01);
    CHECK_NEAR ("other noise, moved", bestCorrelation (a, other, 720), 0, 0.03);
}

TEST ("measure", "level under 100 Hz: only what lies there counts")
{
    auto x = sine (50, -20, 10, 48000);
    const auto high = sine (400, -6, 10, 48000);
    for (std::size_t i = 0; i < x.size(); ++i) x[i] += high[i];
    CHECK_NEAR ("a 50 Hz sine at -20 dBFS under a loud 400 Hz one, dBFS RMS", levelBelow (x, 48000, 100), -23.01, 0.05);
}

TEST ("measure", "loudness matching: equal, and under the ceiling")
{
    std::vector<Audio> pieces;
    for (const double db : { -30.0, -12.0, -20.0 })
    {
        const auto x = sine (1000, db, 3, 48000);
        pieces.push_back ({ 48000, { x, x } });
    }
    pieces[2].channels[0][70000] = 0.9f; // one peak that limits the whole set
    for (const double target : { -23.0, -8.0 })
    {
        const auto m = matchLoudness (pieces, target, -1);
        std::cout << "    target " << target << " LUFS, reached " << m.lufs << "\n";
        CHECK (target == -23.0 ? m.lufs == target : m.lufs < target);
        double highest = -99;
        for (std::size_t i = 0; i < pieces.size(); ++i)
        {
            auto a = pieces[i];
            applyGain (a, m.gainsDb[i]);
            const Signal both[] = { a.channels[0], a.channels[1] };
            CHECK_NEAR ("piece, LUFS", loudness (both, 48000).value_or (0), m.lufs, 0.01);
            highest = std::max ({ highest, truePeakDb (a.channels[0]), truePeakDb (a.channels[1]) });
        }
        CHECK (highest <= -0.999);
    }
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
