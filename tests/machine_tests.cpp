#include "AllocationCounter.h"
#include "Test.h"
#include "measure/Fft.h"
#include "measure/Measure.h"
#include "render/Render.h"
#include <tkt/DenormalGuard.h>
#include <tkt/Models.h>
#include <tkt/Rng.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <numbers>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

// The machine layer on its own. Levels are against the strings themselves, playing the same strokes.

using namespace tkt;
using measure::Signal;
using std::numbers::pi;
using Samples = std::vector<float>;

namespace {

enum Knob { Level, Sine, Saw, Noise, Octave, Decay, Tone };
using Knobs = std::array<float, MachineLayer::kNumParams>;
constexpr Knobs kDefaults { 0.5f, 0.5f, 0.5f, 0.2f, 0, 0.5f, 0.5f };                   // the plugin's, but on
constexpr Knobs only (Knob source, float octave = 0.5f, float decay = 1, float tone = 0.5f)
{
    Knobs k { 0.5f, 0, 0, 0, octave, decay, tone };
    k[source] = 1;
    return k;
}

std::unique_ptr<MachineLayer> make (const Knobs& knobs, int rate = 48000, std::uint64_t seed = 1, const Tuning& tuning = Tuning::guitarStandard())
{
    auto m = makeMachine();
    m->prepare (rate, 2048);
    m->setTuning (tuning);
    for (int i = 0; i < MachineLayer::kNumParams; ++i) m->setParam (i, knobs[static_cast<std::size_t> (i)]);
    m->reset (seed);
    return m;
}

Stroke hit (int string, int fret = 0, float velocity = 1, float palm = 0, Articulation art = Articulation::Open)
{
    Stroke s;
    s.string = static_cast<std::uint8_t> (string);
    s.fret = static_cast<std::uint8_t> (fret);
    s.velocity = velocity;
    s.palm = palm;
    s.art = palm > 0 ? Articulation::PalmMute : art;
    return s;
}

Release lift (int string) { return { 0, static_cast<std::uint8_t> (string) }; }

void run (StringInstrument& i, Samples& out, double seconds, int rate = 48000)
{
    const auto from = out.size();
    out.resize (from + static_cast<std::size_t> (seconds * rate));
    for (auto at = from; at < out.size(); at += 512)
        i.process (out.data() + at, static_cast<int> (std::min<std::size_t> (512, out.size() - at)));
}

Samples note (const Knobs& knobs, const Stroke& s, double seconds, int rate = 48000, std::uint64_t seed = 1)
{
    const auto m = make (knobs, rate, seed);
    Samples x;
    m->stroke (s);
    run (*m, x, seconds, rate);
    return x;
}

Signal part (const Samples& x, double from, double to, int rate = 48000)
{
    return Signal (x).subspan (static_cast<std::size_t> (from * rate), static_cast<std::size_t> ((to - from) * rate));
}

Riff riffOf (const std::string& name)
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (readFile (TKT_TEST_DATA "/../../content/riffs/" + name + ".riff"), errors);
    for (const auto& e : errors) std::cout << describe (e, name) << "\n";
    return riff.value();
}

Samples play (StringInstrument& i, const Riff& riff, int rate = 48000)
{
    const auto events = scheduleRiff (riff, rate, 0.2f);
    Samples x (static_cast<std::size_t> ((riff.seconds() + 0.5) * rate));
    std::size_t next = 0;
    for (std::size_t at = 0; at < x.size();)
    {
        for (; next < events.size() && static_cast<std::size_t> (events[next].time) <= at; ++next)
            if (events[next].isRelease) i.release (events[next].release); else i.stroke (events[next].stroke);
        auto n = std::min<std::size_t> (128, x.size() - at);
        if (next < events.size()) n = std::min (n, static_cast<std::size_t> (events[next].time) - at);
        i.process (x.data() + at, static_cast<int> (n));
        at += n;
    }
    return x;
}

double loudness (const Samples& x, int rate = 48000)
{
    const Signal s (x);
    return measure::loudness (std::span<const Signal> (&s, 1), rate).value_or (measure::kFloorDb);
}

/** How far what lies nearest `hz` is from it, in cents, from the turn of its phase. */
double centsOff (const Samples& x, double hz, double at, double window, int rate = 48000)
{
    std::complex<double> z[2];
    const auto n = static_cast<std::size_t> (window * rate), h = n / 4, a = static_cast<std::size_t> (at * rate);
    for (std::size_t j = 0; j < 2; ++j)
        for (std::size_t i = 0; i < n; ++i)
        {
            const double u = 2 * pi * static_cast<double> (i) / static_cast<double> (n);
            const double w = 0.35875 - 0.48829 * std::cos (u) + 0.14128 * std::cos (2 * u) - 0.01168 * std::cos (3 * u);
            const auto k = a + j * h + i;
            z[j] += static_cast<double> (x[k]) * w * std::polar (1.0, -2 * pi * hz * static_cast<double> (k) / rate);
        }
    const double found = hz + std::arg (z[1] / z[0]) / (2 * pi * static_cast<double> (h) / rate);
    return std::abs (z[0]) > 0 ? measure::cents (found, hz) : 1e9;
}

/** The level of one line: everything else must be a few hertz away. */
double lineDb (const Samples& x, double hz, double from, double to)
{
    std::complex<double> z;
    const auto a = static_cast<std::size_t> (from * 48000), n = static_cast<std::size_t> ((to - from) * 48000);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double u = 2 * pi * static_cast<double> (i) / static_cast<double> (n);
        const double w = 1 - 1.36109 * std::cos (u) + 0.39381 * std::cos (2 * u) - 0.03256 * std::cos (3 * u);
        z += static_cast<double> (x[a + i]) * w * std::polar (1.0, -2 * pi * hz * static_cast<double> (a + i) / 48000);
    }
    return measure::toDb (std::abs (z) * 2 / static_cast<double> (n));
}

/** Sample by sample, what lies over `hz`: eighth order, so that a sine far below leaves nothing. */
Samples above (const Samples& x, double hz, int rate = 48000)
{
    Samples out (x.size());
    struct { double z1 = 0, z2 = 0; } state[4];
    const double qs[] = { 0.5098, 0.6013, 0.9, 2.5629 }, w = 2 * pi * hz / rate, c = std::cos (w);
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        double v = static_cast<double> (x[i]);
        for (int k = 0; k < 4; ++k)
        {
            const double al = std::sin (w) / (2 * qs[k]), a0 = 1 + al, b0 = (1 + c) / 2 / a0;
            const double y = b0 * v + state[k].z1;
            state[k].z1 = -2 * b0 * v + 2 * c / a0 * y + state[k].z2;
            state[k].z2 = b0 * v - (1 - al) / a0 * y;
            v = y;
        }
        out[i] = static_cast<float> (v);
    }
    return out;
}

/** The pitch of a wave with one swing a turn, turn by turn: time and hertz. */
std::vector<std::pair<double, double>> turns (const Samples& x)
{
    std::vector<std::pair<double, double>> out;
    double last = -1;
    for (std::size_t i = 1; i < x.size(); ++i)
    {
        if (! (x[i - 1] < 0 && x[i] >= 0)) continue;
        const double t = (static_cast<double> (i - 1) + static_cast<double> (x[i - 1] / (x[i - 1] - x[i]))) / 48000;
        if (last >= 0) out.push_back ({ 0.5 * (t + last), 1 / (t - last) });
        last = t;
    }
    return out;
}

double pitchAt (const std::vector<std::pair<double, double>>& t, double seconds)
{
    const auto it = std::lower_bound (t.begin(), t.end(), std::pair { seconds, 0.0 });
    if (it == t.begin() || it == t.end()) return 0;
    const auto a = *(it - 1), b = *it;
    return a.second + (b.second - a.second) * (seconds - a.first) / (b.first - a.first);
}

/** Only what lies between two frequencies, without delay. */
Samples band (const Samples& x, double low, double high)
{
    const auto n = measure::nextPowerOfTwo (x.size());
    std::vector<std::complex<double>> f (n);
    std::copy (x.begin(), x.end(), f.begin());
    measure::fft (f);
    for (std::size_t k = 0; k < n; ++k)
    {
        const double hz = static_cast<double> (std::min (k, n - k)) * 48000 / static_cast<double> (n);
        if (hz < low || hz > high) f[k] = 0;
    }
    measure::fft (f, true);
    Samples out (x.size());
    for (std::size_t i = 0; i < out.size(); ++i) out[i] = static_cast<float> (f[i].real() / static_cast<double> (n));
    return out;
}

} // namespace

//============================================================================== pitch
TEST ("machine", "every note is in tune within a cent, on any string, fret, octave and rate")
{
    const DenormalGuard guard;
    auto tuning = Tuning::guitarStandard();
    tuning.cents[2] = 31;
    tuning.cents[7] = -18;
    double worst = 0;
    int notes = 0;
    for (const int rate : { 44100, 48000, 192000 })
        for (int string = 0; string < 9; ++string)
            for (const int fret : { 0, 1, 7, 13, 24 })
                for (const float octave : { 0.0f, 0.5f, 1.0f })
                    for (const auto source : { Sine, Saw })
                    {
                        if (rate != 48000 && (string % 4 != 0 || fret % 12 != 0)) continue;
                        const auto m = make (only (source, octave), rate, 1, tuning);
                        Samples x;
                        m->stroke (hit (string, fret));
                        run (*m, x, 0.8, rate);
                        double hz = tuning.frequency (string, fret) * std::exp2 (std::round (2 * static_cast<double> (octave)) - 1);
                        if (hz < 28) hz *= 2; // the sine moves up there, and a saw is measured on its second harmonic
                        worst = std::max (worst, std::abs (centsOff (x, hz, 0.1, std::max (0.1, 8 / hz), rate)));
                        ++notes;
                    }
    std::cout << "    " << notes << " notes\n";
    CHECK_NEAR ("worst, cents", worst, 0, 1);
}

TEST ("machine", "a bend and a slide arrive in tune, and move as the string moves")
{
    const DenormalGuard guard;
    const auto tuning = Tuning::guitarStandard();
    const double open = tuning.frequency (4, 0); // 110 Hz: enough turns to follow, and the string's first partial is easy to cut out

    struct Case { const char* what; Articulation art; int from, to; float stroke, later; Finger finger {}; };
    for (const auto& c : { Case { "slide up 7", Articulation::Slide, 2, 9, 0, 0 }, Case { "slide down 5", Articulation::Slide, 7, 2, 0, 0 },
                           Case { "hammer-on", Articulation::HammerOn, 2, 5, 0, 0 }, Case { "pull-off", Articulation::PullOff, 5, 2, 0, 0 },
                           Case { "bent by the stroke", Articulation::Open, 2, 2, 200, 0 }, Case { "bent later", Articulation::Open, 2, 2, 0, 300 },
                           Case { "bent slowly", Articulation::Open, 2, 2, 200, 0, { 0.45f, 0, 0, 0 } } })
    {
        const auto play = [&] (StringInstrument& i)
        {
            Samples x;
            auto s = hit (4, c.from);
            s.bendCents = c.stroke;
            s.finger = c.finger;
            i.stroke (s);
            run (i, x, 0.3);
            if (c.from != c.to) i.stroke (hit (4, c.to, 1, 0, c.art));
            if (c.later != 0)
                for (int k = 1; k <= 40; ++k) { i.bend (4, c.later * static_cast<float> (k) / 40); run (i, x, 0.005); }
            run (i, x, 1.2 - static_cast<double> (x.size()) / 48000);
            return x;
        };
        const auto machine = make (only (Sine));
        const auto guitar = makeGuitar (PickupKind::TightHumbucker);
        guitar->prepare (48000, 512);
        guitar->setTuning (tuning);
        guitar->reset (1);
        const auto sine = play (*machine);
        const auto string = band (play (*guitar), 0.6 * open, 1.95 * open);

        const double cents = static_cast<double> (c.stroke + c.later), end = tuning.frequency (4, c.to) * std::exp2 (cents / 1200);
        CHECK_NEAR (std::string (c.what) + ", cents off at the end", centsOff (sine, end, 0.85, 0.12), 0, 1);

        // Turn by turn beside the string, which is compared with where it ends: a stiff string is not where its fret is.
        const auto a = turns (sine), b = turns (string);
        const double still = measure::cents (pitchAt (b, 0.95), pitchAt (a, 0.95));
        // The string's first tenth of a second holds too much of the pick, and a hammer-on is over within one turn.
        const bool jumps = c.art == Articulation::HammerOn || c.art == Articulation::PullOff;
        // What the pick left behind makes single turns of the string jump by 10 cents, so both are read over three turns.
        const auto apart = [&] (double t)
        {
            double sum = 0;
            for (const double d : { -0.009, 0.0, 0.009 }) sum += measure::cents (pitchAt (b, t + d), pitchAt (a, t + d));
            return sum / 3;
        };
        double most = 0;
        for (double t = 0.11; t < 0.9; t += 0.005)
            if (! jumps || t < 0.28 || t > 0.33)
                most = std::max (most, std::abs (apart (t) - still));
        CHECK_NEAR (std::string (c.what) + ", furthest from the string on the way, cents", most, 0, 15);
    }

    // Told while the pick still lies on the string, the note never sounds at its fret's own pitch.
    const auto m = make (only (Sine));
    Samples x;
    m->stroke (hit (4, 5));
    m->bend (4, 200);
    run (*m, x, 0.5);
    CHECK_NEAR ("a note that starts 200 cents up, cents off", centsOff (x, tuning.frequency (4, 7), 0.004, 0.08), 0, 1);
}

TEST ("machine", "a harmonic sounds the partial that rests under the finger, and a vibrato goes up and comes back")
{
    const DenormalGuard guard;
    const auto tuning = Tuning::guitarStandard();
    for (const auto& [fret, partial] : { std::pair { 12, 2 }, std::pair { 7, 3 }, std::pair { 19, 3 }, std::pair { 5, 4 }, std::pair { 4, 5 }, std::pair { 9, 5 } })
    {
        const auto x = note (only (Sine), hit (3, fret, 1, 0, Articulation::NaturalHarmonic), 0.5);
        CHECK_NEAR ("harmonic at fret " + std::to_string (fret) + ", cents off", centsOff (x, partial * tuning.frequency (3, 0), 0.05, 0.1), 0, 1);
    }
    const auto t = turns (note (only (Sine), hit (4, 7, 1, 0, Articulation::Vibrato), 1.5));
    const double hz = tuning.frequency (4, 7);
    double low = 0, high = 0;
    for (double at = 0.05; at < 1.4; at += 0.002)
    {
        const double c = measure::cents (pitchAt (t, at), hz);
        if (at < 0.25) CHECK (std::abs (c) < 1);
        low = std::min (low, c);
        high = std::max (high, c);
    }
    CHECK_NEAR ("vibrato, lowest, cents", low, 0, 1);
    CHECK_NEAR ("vibrato, highest, cents", high, 38, 3);
}

//============================================================================== level
TEST ("machine", "at 0.5 it is as loud as the strings on Murtuma, for any mix and octave")
{
    const DenormalGuard guard;
    const auto riff = riffOf ("murtuma");
    double strings = 0;
    for (const std::uint64_t seed : { 1u, 2u, 3u, 4u, 5u })
    {
        const auto g = makeGuitar (PickupKind::TightHumbucker);
        g->prepare (48000, 128);
        g->setTuning (riff.tuning);
        g->reset (seed);
        strings += loudness (play (*g, riff)) / 5;
    }
    std::cout << "    the strings: " << strings << " LUFS\n";

    double low = 0, high = 0;
    int mixes = 0;
    for (const float octave : { 0.0f, 0.5f, 1.0f })
        for (const float sine : { 0.0f, 0.5f, 1.0f })
            for (const float saw : { 0.0f, 0.5f, 1.0f })
                for (const float noise : { 0.0f, 0.2f, 1.0f })
                {
                    if (sine + saw + noise == 0) continue;
                    const double d = loudness (play (*make ({ 0.5f, sine, saw, noise, octave, 0.5f, 0.5f }), riff)) - strings;
                    low = std::min (low, d);
                    high = std::max (high, d);
                    ++mixes;
                }
    std::cout << "    " << mixes << " mixes\n";
    CHECK_NEAR ("softest mix against the strings, dB", low, 0, 1.5);
    CHECK_NEAR ("loudest mix against the strings, dB", high, 0, 1.5);

    // The knob: 12 dB for each doubling. The other two riffs, and the knobs that only change the colour or the length.
    auto k = kDefaults;
    const double half = loudness (play (*make (k), riff));
    k[Level] = 1;
    CHECK_NEAR ("level 1 against 0.5, dB", loudness (play (*make (k), riff)) - half, 12, 0.2);
    k[Level] = 0.25f;
    CHECK_NEAR ("level 0.25 against 0.5, dB", loudness (play (*make (k), riff)) - half, -12, 0.2);
    for (const float tone : { 0.0f, 0.25f, 0.75f, 1.0f })
    {
        k = kDefaults;
        k[Tone] = tone;
        CHECK_NEAR ("tone " + std::to_string (tone) + " against 0.5, dB", loudness (play (*make (k), riff)) - half, 0, 3);
    }
    for (const float decay : { 0.0f, 0.25f, 0.75f, 1.0f })
    {
        k = kDefaults;
        k[Decay] = decay;
        CHECK_NEAR ("decay " + std::to_string (decay) + " against 0.5, dB", loudness (play (*make (k), riff)) - half, 0, 4);
    }
}

TEST ("machine", "a harder stroke is louder, and a higher string is not")
{
    const DenormalGuard guard;
    double before = -200;
    for (const float velocity : { 0.1f, 0.3f, 0.5f, 0.7f, 0.85f, 1.0f })
    {
        const double loud = measure::rmsDb (note (kDefaults, hit (0, 0, velocity), 0.3));
        std::cout << "    velocity " << velocity << ": " << loud << " dB\n";
        CHECK (loud > before + 0.8);
        before = loud;
    }
    for (const auto source : { Sine, Saw })
    {
        std::vector<double> loud;
        for (int string = 0; string < 9; ++string)
            for (const int fret : { 0, 12 }) loud.push_back (loudness (note (only (source), hit (string, fret), 0.45)));
        CHECK_NEAR (source == Sine ? "sine, loudest to softest note, dB" : "saw, loudest to softest note, dB",
                    *std::max_element (loud.begin(), loud.end()) - *std::min_element (loud.begin(), loud.end()), 0, 4);
    }
}

//============================================================================== the shape of a note
TEST ("machine", "a palm-muted stroke gives a short hit, and the knob goes from a click to the whole string")
{
    const DenormalGuard guard;
    // Seconds until the note has fallen by 20 dB from its loudest 30 ms, the length of one turn of the lowest string.
    const auto length = [] (const Samples& x)
    {
        double most = -200;
        for (double t = 0; t < 0.1; t += 0.005) most = std::max (most, measure::rmsDb (part (x, t, t + 0.0289)));
        double t = 0;
        while (t < 2.9 && measure::rmsDb (part (x, t, t + 0.0289)) > most - 20) t += 0.005;
        while (t < 2.9 && measure::rmsDb (part (x, t, t + 0.0289)) < most - 20) t -= 0.005;
        return t;
    };
    const auto of = [&] (float decay, float palm)
    {
        auto k = kDefaults;
        k[Octave] = 0.5f;
        k[Decay] = decay;
        return length (note (k, hit (0, 0, 0.8f, palm), 3));
    };
    const double open = of (0.5f, 0), chug = of (0.5f, 0.85f);
    std::cout << "    20 dB down, at decay 0.5: open after " << open << " s, palm 0.85 after " << chug << " s\n";
    CHECK (chug < 0.5 * open && chug < 0.15);
    double before = 0;
    for (const float decay : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        const double t = of (decay, 0);
        std::cout << "    decay " << decay << ": " << t << " s\n";
        CHECK (t > before || t >= 2.8);
        before = t;
    }
    CHECK (of (0, 0) < 0.05);

    // As long as the string: what a chug has lost at 0.1 and 0.3 s, beside the string's own 7 and 13 dB.
    const auto d = measure::decay (note (only (Sine), hit (0, 0, 0.8f, 0.7f), 0.6), 48000, Tuning::guitarStandard().frequency (0, 0));
    CHECK_NEAR ("decay 1, chug at 0.1 s, dB", d.at100ms.value_or (0), -7, 3);
    CHECK_NEAR ("decay 1, chug at 0.3 s, dB", d.at300ms.value_or (0), -13, 3);

    const double dead = measure::rmsDb (part (note (kDefaults, hit (0, 0, 0.8f, 0, Articulation::Dead), 0.5), 0.1, 0.2));
    const double loud = measure::rmsDb (part (note (kDefaults, hit (0, 0, 0.8f), 0.5), 0.0, 0.1));
    std::cout << "    a dead note after 0.1 s: " << dead - loud << " dB\n";
    CHECK (dead - loud < -30);
}

TEST ("machine", "the noise is a burst with the pick, and no hiss stays")
{
    const DenormalGuard guard;
    for (const float decay : { 0.0f, 0.5f, 1.0f })
        for (const float tone : { 0.0f, 0.5f, 1.0f })
        {
            const auto x = note (only (Noise, 0.5f, decay, tone), hit (0), 1.0);
            const double burst = measure::rmsDb (part (x, 0, 0.03)), later = measure::rmsDb (part (x, 0.2, 0.25)), stays = measure::rmsDb (part (x, 0.5, 1.0));
            std::cout << "    decay " << decay << ", tone " << tone << ": after 0.2 s " << later - burst << " dB, from 0.5 s on " << stays - burst << " dB\n";
            CHECK (later - burst < -15 && stays - burst < -50);
        }
}

TEST ("machine", "the filter opens with every stroke, and the knob sets how far")
{
    const DenormalGuard guard;
    double before = -200;
    for (const float tone : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        const auto m = make (only (Saw, 0.5f, 1, tone));
        Samples x;
        for (int i = 0; i < 2; ++i) { m->stroke (hit (1)); run (*m, x, 0.5); }
        const auto high = above (x, 2000);
        const auto bright = [&] (double from, double to) { return measure::rmsDb (part (high, from, to)) - measure::rmsDb (part (x, from, to)); };
        const double opens = bright (0, 0.022), closed = bright (0.4, 0.49), again = bright (0.5, 0.522);
        std::cout << "    tone " << tone << ", over 2 kHz: " << opens << " dB at the stroke, " << closed << " later, " << again << " at the next\n";
        CHECK (opens > before - 0.5 && std::abs (again - opens) < 2);
        if (tone < 0.9f) CHECK (opens > closed + 6);
        before = opens;
    }
}

TEST ("machine", "let go, it is silent: 60 dB down within 0.16 s, at any decay")
{
    const DenormalGuard guard;
    double worst = -200, sooner = -200;
    for (const float decay : { 0.5f, 0.75f, 1.0f })
        for (const float tone : { 0.0f, 0.5f, 1.0f })
            for (const float octave : { 0.0f, 0.5f, 1.0f })
                for (const int string : { 0, 4, 8 })
                {
                    const auto m = make ({ 0.5f, 1, 1, 1, octave, decay, tone });
                    Samples x;
                    m->stroke (hit (string));
                    run (*m, x, 0.15);
                    const double was = measure::rmsDb (part (x, 0.1, 0.15));
                    m->release (lift (string));
                    run (*m, x, 0.4);
                    worst = std::max (worst, measure::rmsDb (part (x, 0.15 + 0.13, 0.15 + 0.16)) - was);
                    sooner = std::max (sooner, measure::rmsDb (part (x, 0.15 + 0.05, 0.15 + 0.10)) - was);
                    CHECK (std::all_of (x.end() - 4800, x.end(), [] (float v) { return v == 0; }));
                }
    std::cout << "    worst, against the 50 ms before: " << sooner << " dB from 50 ms on, " << worst << " dB just before 0.16 s\n";
    CHECK (worst < -60 && sooner < -55);

    // Let go while the pick is still on the string: nothing comes.
    const auto m = make (kDefaults);
    Samples x;
    m->stroke (hit (0));
    run (*m, x, 0.0005);
    m->release (lift (0));
    run (*m, x, 0.5);
    CHECK (measure::samplePeakDb (x) < -120);
}

TEST ("machine", "chords stay clear: only the two lowest notes carry the sine")
{
    const DenormalGuard guard;
    const auto tuning = Tuning::guitarStandard();
    const int frets[] = { 0, 2, 2, 1, 0 }; // an open chord on strings 5 to 9 of nine
    for (const bool up : { false, true })
    {
        const auto m = make (only (Sine));
        Samples x;
        for (int i = 0; i < 5; ++i) { m->stroke (hit (up ? 4 - i : i, frets[up ? 4 - i : i])); run (*m, x, 0.01); }
        run (*m, x, 1);
        double level[5];
        for (int i = 0; i < 5; ++i)
        {
            level[i] = lineDb (x, tuning.frequency (i, frets[i]), 0.3, 0.9);
            std::cout << (i == 0 ? (up ? "    up:   " : "    down: ") : ", ") << level[i];
        }
        std::cout << " dB\n";
        CHECK (level[0] > level[1] && level[1] > level[0] - 14);
        for (int i = 2; i < 5; ++i) CHECK (level[i] < level[0] - 45);
    }
    // The lowest note lets go: what is left is the lowest now, and gets its weight back.
    const auto m = make (only (Sine));
    Samples x;
    for (const int s : { 0, 1, 2 }) m->stroke (hit (s));
    run (*m, x, 0.2);
    m->release (lift (0));
    run (*m, x, 0.5);
    const double hz = tuning.frequency (2, 0);
    std::cout << "    the third note, before and after the first lets go: " << lineDb (x, hz, 0, 0.2) << ", " << lineDb (x, hz, 0.4, 0.6) << " dB\n";
    CHECK (lineDb (x, hz, 0.4, 0.6) > lineDb (x, hz, 0, 0.2) + 10);
}

//============================================================================== clean
TEST ("machine", "the saw has no false tones: 60 dB down for every note up to E6")
{
    const DenormalGuard guard;
    for (const int rate : { 48000, 44100 })
        for (const float octave : { 0.5f, 1.0f })
        {
            double worst = -200, worstHz = 0;
            for (const int noteNumber : { 40, 52, 59, 64, 69, 73, 76, 79, 82, 85, 86, 87, 88 })
            {
                const double times = octave > 0.7f ? 2 : 1;
                const double hz = measure::aliasTestFrequency (440 * std::exp2 ((noteNumber - 69) / 12.0) * times, rate);
                auto tuning = Tuning::guitarStandard(); // the ninth string sounds the exact pitch that the measurement wants
                tuning.midi[8] = noteNumber - 24;
                tuning.cents[8] = static_cast<float> (measure::cents (hz / times, 440 * std::exp2 ((noteNumber - 69) / 12.0)));
                const auto m = make (only (Saw, octave, 1, 1), rate, 1, tuning);
                Samples x;
                m->stroke (hit (8, 24));
                run (*m, x, 0.8, rate); // until the filter has come to rest
                Samples y;
                run (*m, y, static_cast<double> (measure::kAliasLength + 1) / rate, rate);
                // A note that fades is not one line. Its fall is steady, so it can be taken out.
                const double fall = (measure::rmsDb (Signal (y).last (16384)) - measure::rmsDb (Signal (y).first (16384))) / static_cast<double> (y.size() - 16384);
                for (std::size_t i = 0; i < y.size(); ++i) y[i] *= static_cast<float> (std::pow (10.0, -fall * static_cast<double> (i) / 20));
                const auto a = measure::aliasing (y, rate, hz);
                if (a.worstDb > worst) { worst = a.worstDb; worstHz = hz; }
            }
            std::cout << "    " << rate << " Hz" << (octave > 0.7f ? ", an octave up" : "") << ": worst false tone " << worst << " dB, for a note of " << worstHz << " Hz\n";
            CHECK (worst < -60);
        }
}

TEST ("machine", "nothing clicks: not strokes in a hurry, not slides, not knobs")
{
    const DenormalGuard guard;
    // The sine alone leaves nothing over 10 kHz, so all that is found there is a click.
    const auto clickOf = [] (const Samples& x) { return measure::samplePeakDb (above (x, 10000)) - measure::samplePeakDb (x); };

    Rng rng (11);
    const auto anyStroke = [&] (int strings)
    {
        auto s = hit (static_cast<int> (rng.uniform() * static_cast<float> (strings)), static_cast<int> (rng.uniform() * 25), 0.3f + 0.7f * rng.uniform(), 0,
                      static_cast<Articulation> (static_cast<int> (rng.uniform() * 10)));
        s.palm = rng.uniform() < 0.5f ? 0.0f : rng.uniform();
        return s;
    };
    for (const auto& [name, longest] : { std::pair { "strokes and releases, up to 0.2 s apart", 0.2f }, std::pair { "the same within 4 ms", 0.004f } })
    {
        const auto m = make (only (Sine));
        Samples x;
        for (int i = 0; i < 1500; ++i)
        {
            const auto s = anyStroke (2);
            const float what = rng.uniform();
            if (what < 0.7f) m->stroke (s); else if (what < 0.9f) m->release (lift (s.string)); else m->bend (s.string, 1200 * rng.bipolar());
            run (*m, x, static_cast<double> (longest * rng.uniform()));
        }
        const double c = clickOf (x);
        std::cout << "    " << name << ": " << c << " dB under the peak\n";
        CHECK (c < -70);
    }
    {
        const auto m = make (only (Sine));
        Samples x;
        for (int i = 0; i < 400; ++i)
        {
            if (i % 8 == 0) m->stroke (hit (i / 8 % 3, i / 8 % 13, 1));
            const auto k = rng.next() % 7u;
            if (k != static_cast<unsigned> (Noise) && k != static_cast<unsigned> (Saw)) m->setParam (static_cast<int> (k), rng.uniform() < 0.3f ? 0.0f : rng.uniform());
            run (*m, x, 0.02);
        }
        const double c = clickOf (x);
        std::cout << "    knobs that jump: " << c << " dB under the peak\n";
        CHECK (c < -70);
    }
    {
        // With the saw and the noise too, a stroke is not sharper than the saw's own edges are.
        const Knobs k { 0.5f, 0.5f, 0.5f, 0, 0.5f, 1, 0.5f };
        const double edge = measure::samplePeakDb (above (note (k, hit (1), 0.03), 10000));
        const auto m = make (k);
        Samples x;
        for (int i = 0; i < 600; ++i) { m->stroke (hit (1, i % 5)); run (*m, x, 0.02 + 0.1 * static_cast<double> (rng.uniform())); }
        const double all = measure::samplePeakDb (above (x, 10000));
        std::cout << "    over 10 kHz: one stroke, edges and all " << edge << " dBFS, 600 strokes on it " << all << " dBFS\n";
        CHECK (all < edge + 3);
    }
}

TEST ("machine", "at level 0 it is exactly silent, and a note comes in when it is turned up")
{
    const DenormalGuard guard;
    auto k = kDefaults;
    k[Level] = 0;
    const auto m = make (k);
    Samples x;
    m->stroke (hit (0, 5));
    run (*m, x, 0.2);
    CHECK (std::all_of (x.begin(), x.end(), [] (float v) { return v == 0; }));

    const auto always = make (kDefaults);
    Samples y;
    always->stroke (hit (0, 5));
    run (*always, y, 0.2);
    m->setParam (Level, 0.5f);
    run (*m, x, 0.3);
    run (*always, y, 0.3);
    CHECK_NEAR ("turned up after 0.2 s, against a machine that was on, dB", measure::rmsDb (part (x, 0.25, 0.5)) - measure::rmsDb (part (y, 0.25, 0.5)), 0, 0.5);
    CHECK (measure::rmsDb (part (x, 0.25, 0.5)) > -60);
    CHECK_NEAR ("its pitch, cents off", centsOff (x, 2 * 0.5 * Tuning::guitarStandard().frequency (0, 5), 0.25, 0.15), 0, 2);

    m->setParam (Level, 0);
    run (*m, x, 0.4);
    CHECK (std::all_of (x.end() - 9600, x.end(), [] (float v) { return v == 0; }));

    // The same if all three sources are down, and with nothing played.
    const auto none = make ({ 1, 0, 0, 0, 0.5f, 0.5f, 0.5f }), idle = make (kDefaults);
    none->stroke (hit (0));
    Samples z;
    run (*none, z, 0.3);
    run (*idle, z, 0.3);
    CHECK (std::all_of (z.begin(), z.end(), [] (float v) { return v == 0; }));
}

//============================================================================== rules for core
namespace {
/** Random playing with knobs that move, in blocks of the given size, cut at every event as the Engine does. */
Samples perform (int rate, int block, double seconds)
{
    const auto m = make (kDefaults, rate, 7);
    Rng rng (99);
    const int total = static_cast<int> (seconds * rate);
    Samples x (static_cast<std::size_t> (total));
    int next = 0;
    for (int at = 0; at < total;)
    {
        while (at == next)
        {
            auto k = hit (static_cast<int> (rng.uniform() * 9), static_cast<int> (rng.uniform() * 25), rng.uniform(), 0, static_cast<Articulation> (static_cast<int> (rng.uniform() * 10)));
            const float what = rng.uniform();
            k.palm = rng.uniform() < 0.5f ? 0.0f : rng.uniform();
            k.up = rng.uniform() < 0.5f;
            k.bendCents = rng.uniform() < 0.2f ? 400 * rng.bipolar() : 0;
            if (what < 0.55f) m->stroke (k);
            else if (what < 0.65f) m->bend (k.string, 5000 * rng.bipolar());
            else if (what < 0.75f) m->release (lift (k.string));
            else m->setParam (static_cast<int> (rng.uniform() * 7), rng.uniform() < 0.3f ? 0.0f : rng.uniform());
            // Often within the few samples in which the pick still lies on the string.
            next = at + static_cast<int> ((rng.uniform() < 0.2f ? 0.001f : 0.1f) * rng.uniform() * static_cast<float> (rate));
        }
        const int n = std::min ({ block - at % block, next - at, total - at });
        m->process (x.data() + at, n);
        at += n;
    }
    return x;
}
}

TEST ("machine", "the block size does not change one bit")
{
    const DenormalGuard guard;
    for (const int rate : { 44100, 48000, 96000, 192000 })
    {
        const auto want = perform (rate, 2048, 8);
        CHECK (measure::rmsDb (want) > -60);
        for (const int block : { 1, 16, 37, 128, 1000 })
        {
            const auto got = perform (rate, block, 8);
            CHECK (std::memcmp (got.data(), want.data(), want.size() * sizeof (float)) == 0);
        }
    }
}

TEST ("machine", "it sounds the same at every rate")
{
    const DenormalGuard guard;
    const auto riff = riffOf ("murtuma");
    struct Heard { double loud = 0; std::vector<measure::Band> bands; };
    const auto hear = [&] (const Knobs& k, int rate) // noise is never the same twice, so it takes a few to compare
    {
        Heard h;
        const int times = k[Noise] > 0 ? 8 : 1;
        for (int i = 0; i < times; ++i)
        {
            const auto x = play (*make (k, rate, static_cast<std::uint64_t> (i + 1)), riff, rate);
            h.loud += loudness (x, rate) / times;
            const auto bands = measure::thirdOctaves (x, rate);
            if (i == 0) h.bands = bands;
            for (std::size_t b = 0; b < bands.size(); ++b)
                h.bands[b].db = (i == 0 ? 0 : h.bands[b].db) + std::pow (10.0, bands[b].db / 10) / times;
        }
        for (auto& b : h.bands) b.db = measure::powerToDb (b.db);
        return h;
    };
    for (const auto& [name, knobs, limit] : { std::tuple { "sine and saw", Knobs { 0.5f, 0.5f, 0.5f, 0, 0.5f, 0.5f, 0.5f }, 0.5 },
                                              std::tuple { "saw, open", Knobs { 0.5f, 0, 1, 0, 0, 0.5f, 1 }, 0.5 },
                                              std::tuple { "noise", only (Noise, 0.5f, 0.5f), 1.0 } })
    {
        const auto want = hear (knobs, 48000);
        double loudest = -200;
        for (const auto& b : want.bands) loudest = std::max (loudest, b.db);
        for (const int rate : { 44100, 88200, 96000, 192000 })
        {
            const auto got = hear (knobs, rate);
            double most = 0, at = 0;
            for (const auto& b : want.bands)
                for (const auto& g : got.bands)
                    if (std::abs (g.hz / b.hz - 1) < 0.01 && b.hz > 28 && b.hz < 9000 && b.db > loudest - 30 && std::abs (g.db - b.db) > most) { most = std::abs (g.db - b.db); at = b.hz; }
            std::cout << "    " << name << ", " << rate << " Hz against 48000: loudness " << got.loud - want.loud << " dB, worst third " << most << " dB at " << at << " Hz\n";
            CHECK (std::abs (got.loud - want.loud) < 0.2 && most < limit);
        }
    }
}

TEST ("machine", "random playing: no NaN, no runaway, no allocation")
{
    const DenormalGuard guard;
    for (const int rate : { 44100, 192000 })
    {
        const auto x = perform (rate, 512, 20);
        CHECK (std::all_of (x.begin(), x.end(), [] (float v) { return std::isfinite (v); }));
        std::cout << "    " << rate << " Hz: peak " << measure::samplePeakDb (x) << " dBFS\n";
        CHECK (measure::samplePeakDb (x) < 24); // nine strings at level 1
    }

    const auto m = make (kDefaults);
    Rng rng (3);
    Samples x (2048);
    int count = 0;
    bool fine = true;
    {
        const AllocationCounter counter;
        for (int k = 0; k < 3000; ++k)
        {
            auto s = hit (static_cast<int> (rng.uniform() * 12), static_cast<int> (rng.uniform() * 40), rng.uniform() * 2 - 0.5f, 0, static_cast<Articulation> (static_cast<int> (rng.uniform() * 10)));
            if (k % 50 == 0) s.velocity = s.palm = s.bendCents = std::nanf ("");
            m->stroke (s);
            if (k % 3 == 0) m->release (lift (static_cast<int> (rng.uniform() * 12)));
            if (k % 7 == 0) m->bend (static_cast<int> (rng.uniform() * 14) - 2, k % 21 == 0 ? std::nanf ("") : 1e6f * rng.bipolar());
            if (k % 5 == 0) m->setParam (static_cast<int> (rng.uniform() * 10) - 1, k % 25 == 0 ? std::nanf ("") : rng.uniform() * 3 - 1);
            if (k % 500 == 0) { m->reset (static_cast<std::uint64_t> (k)); m->setTuning (Tuning::guitarDrop()); }
            const int n = static_cast<int> (rng.uniform() * 2048);
            m->process (x.data(), n);
            for (int i = 0; i < n; ++i) fine = fine && std::isfinite (x[static_cast<std::size_t> (i)]);
        }
        count = counter.count();
    }
    CHECK (fine);
    CHECK_NEAR ("allocations", count, 0, 0);

    // The same seed plays the same, another one has its own noise.
    CHECK (note (kDefaults, hit (0), 0.2, 48000, 5) == note (kDefaults, hit (0), 0.2, 48000, 5));
    CHECK (note (kDefaults, hit (0), 0.2, 48000, 5) != note (kDefaults, hit (0), 0.2, 48000, 6));
}

TEST ("machine", "it costs little, and next to nothing when it is off")
{
    const DenormalGuard guard;
    const auto cost = [] (const Knobs& k, const Riff& riff) // the best of five: other programs run here too
    {
        double best = 1e9;
        for (int i = 0; i < 5; ++i)
        {
            const auto m = make (k);
            const auto start = std::chrono::steady_clock::now();
            const auto x = play (*m, riff);
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() / (static_cast<double> (x.size()) / 48000));
        }
        return 100 * best;
    };
    // Every eighth a six-string chord, all of it open: more than any riff asks for.
    auto chords = riffOf ("murtuma");
    chords.events.clear();
    for (int i = 0; i < 64; ++i)
        for (int s = 0; s < 6; ++s)
        {
            RiffEvent e;
            e.start = i * 0.5;
            e.length = 0.5;
            e.string = s;
            e.accent = 1;
            chords.events.push_back (e);
        }
    auto off = kDefaults, full = kDefaults;
    off[Level] = 0;
    full[Noise] = 1;
    full[Decay] = 1;
    // Silence is held against the sound's own cost, so that the limit means the same on a slow computer.
    for (const auto& name : { "murtuma", "kiskot", "routanousu" })
    {
        const auto riff = riffOf (name);
        const double on = cost (full, riff), silent = cost (off, riff);
        std::cout << "    " << name << ": " << on << " % of a core, off " << silent << " %\n";
        CHECK (on < 1.5 && silent < 0.1 * on);
    }
    const double on = cost (full, chords), silent = cost (off, chords);
    std::cout << "    six-string chords: " << on << " %, off " << silent << " %\n";
    CHECK (on < 1.5 && silent < 0.1 * on);
}
