#pragma once
// The real strings, the real amp and one pedal in between: shared by tools/pedals_a/bench.cpp and tests/pedals_a_tests.cpp.
#include <tkt/DenormalGuard.h>
#include <tkt/Models.h>
#include <tkt/Pedals.h>
#include <tkt/RiffText.h>
#include <tkt/Rng.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace tkt::bench {

using Buffer = std::vector<float>;
using Knobs = std::vector<std::pair<int, float>>; ///< index and value; the mode is the index after the last knob

struct Sound { Buffer l, r; };

inline std::size_t at (double seconds, double rate) { return static_cast<std::size_t> (std::lround (seconds * rate)); }

inline Riff readRiff (const std::string& path)
{
    std::ifstream f (path);
    std::stringstream text;
    text << f.rdbuf();
    std::vector<TextError> errors;
    const auto riff = parseRiff (text.str(), errors);
    if (! riff) throw std::runtime_error (path + ": " + (errors.empty() ? "cannot be read" : describe (errors.front(), path)));
    return *riff;
}

/** What the pickup gives when the modelled guitar plays: exactly on time, with half a second after the end. */
inline Buffer strings (const std::vector<TimedEvent>& events, double seconds, int rate, const Tuning& tuning, std::uint64_t seed = 1)
{
    const DenormalGuard guard;
    const auto s = makeGuitar (PickupKind::TightHumbucker);
    s->prepare (rate, 1024);
    s->setTuning (tuning);
    s->reset (seed);
    Buffer x (at (seconds, rate), 0.0f);
    std::size_t next = 0;
    for (std::size_t i = 0; i < x.size();)
    {
        for (; next < events.size() && events[next].time <= static_cast<std::int64_t> (i); ++next)
        {
            auto e = events[next];
            if (e.isRelease) s->release (e.release);
            else s->stroke (e.stroke);
        }
        auto n = std::min<std::size_t> (1024, x.size() - i);
        if (next < events.size()) n = std::min (n, static_cast<std::size_t> (events[next].time) - i);
        s->process (x.data() + i, static_cast<int> (n));
        i += n;
    }
    return x;
}
inline Buffer strings (const Riff& riff, int rate, std::uint64_t seed = 1)
{
    return strings (scheduleRiff (riff, rate, 0.2f), riff.seconds() + 0.5, rate, riff.tuning, seed);
}
/** Single strokes: when, which string and fret, how hard the palm lies on it, and when it is let go (0: never). */
struct Note { double start; int string, fret; float palm, velocity; double end = 0; };
inline Buffer strings (const std::vector<Note>& notes, double seconds, int rate, std::uint64_t seed = 1)
{
    std::vector<TimedEvent> events;
    for (const auto& n : notes)
    {
        TimedEvent e;
        e.time = std::llround (n.start * rate);
        e.stroke.string = static_cast<std::uint8_t> (n.string);
        e.stroke.fret = static_cast<std::uint8_t> (n.fret);
        e.stroke.palm = n.palm;
        e.stroke.velocity = n.velocity;
        e.stroke.art = n.palm > 0 ? Articulation::PalmMute : Articulation::Open;
        events.push_back (e);
        if (n.end <= 0) continue;
        TimedEvent r;
        r.time = std::llround (n.end * rate);
        r.isRelease = true;
        r.release.string = e.stroke.string;
        events.push_back (r);
    }
    std::stable_sort (events.begin(), events.end(), [] (const auto& a, const auto& b) { return a.time != b.time ? a.time < b.time : a.isRelease && ! b.isRelease; });
    return strings (events, seconds, rate, Tuning::guitarStandard(), seed);
}

/** Eight palm-muted C#1 strokes, a quarter of a second apart and with partials up to `top` Hz. Sums of sines that start
    and end softly, so it is the same sound at every sample rate, which a pick's noise is not. */
inline Buffer drawnRiff (int rate, double level = 1, double top = 9000)
{
    Buffer x (at (2.0, rate), 0.0f);
    for (int s = 0; s < 8; ++s)
    {
        const auto from = at (0.25 * s, rate), n = std::min (at (0.24, rate), x.size() - from);
        for (std::size_t i = 0; i < n; ++i)
        {
            const double t = static_cast<double> (i) / rate, end = std::min ({ 1.0, (0.24 - t) / 0.004, t / 0.001 }), soft = end * end * (3 - 2 * end);
            double y = 0;
            for (int k = 1; k <= 200; ++k)
            {
                const double hz = 34.65 * k * std::sqrt (1 + 2.7e-4 * k * k);
                if (hz > top) break;
                y += std::sin (2 * 3.14159265358979323846 * hz * t) / (1 + 0.02 * k * k) * std::exp (-t * std::min (150.0, 6 + 0.35 * k * k));
            }
            x[from + i] += static_cast<float> (0.09 * level * soft * y);
        }
    }
    return x;
}

inline void addNoise (Buffer& x, double db, std::uint64_t seed = 5)
{
    Rng rng (seed);
    const auto g = static_cast<float> (std::pow (10.0, db / 20));
    for (auto& v : x) v += g * rng.gaussian();
}

/** Runs one processor over a sound. `cut` gives the length of each block, and `before` is called ahead of each. */
template <typename Cut, typename Before>
void through (Processor& p, Sound& s, const Buffer& clean, double rate, Cut&& cut, Before&& before)
{
    const DenormalGuard guard;
    Context c;
    c.sampleRate = rate;
    c.playing = true;
    for (std::size_t i = 0; i < s.l.size();)
    {
        const auto n = std::min (s.l.size() - i, static_cast<std::size_t> (cut()));
        c.clean = clean.data() + i;
        c.beat = static_cast<double> (i) / rate * c.bpm / 60;
        before (i);
        p.process (s.l.data() + i, s.r.data() + i, static_cast<int> (n), c);
        i += n;
    }
}
inline void through (Processor& p, Sound& s, const Buffer& clean, double rate, int block = 128)
{
    through (p, s, clean, rate, [&] { return block; }, [] (std::size_t) {});
}
inline std::unique_ptr<Processor> ready (PedalType type, const Knobs& knobs, double rate, int maxBlock = 2048)
{
    auto p = makePedal (type);
    p->prepare (rate, maxBlock);
    for (const auto& [i, v] : knobs) p->setParam (i, v);
    p->reset();
    return p;
}
inline Sound pedal (PedalType type, const Knobs& knobs, const Sound& in, const Buffer& clean, double rate, int block = 128)
{
    auto p = ready (type, knobs, rate);
    auto s = in;
    through (*p, s, clean, rate, block);
    return s;
}
/** The amp and the cabinet at their defaults, with the gate in front, as the engine has them. The latency is taken off. */
inline Sound rig (const Sound& in, const Buffer& clean, double rate, bool cabinet = true)
{
    auto s = in;
    auto key = clean;
    std::vector<std::unique_ptr<Processor>> chain;
    chain.push_back (makeGate());
    chain.push_back (makeIndustrialAmp());
    if (cabinet) chain.push_back (makeGuitarCabinet());
    int latency = 0;
    for (auto& p : chain) { p->prepare (rate, 2048); p->reset(); latency += p->latencySamples(); }
    const auto late = static_cast<std::size_t> (latency);
    s.l.resize (in.l.size() + late, 0.0f);
    s.r.resize (in.r.size() + late, 0.0f);
    key.resize (clean.size() + late, 0.0f);
    for (auto& p : chain) through (*p, s, key, rate);
    s.l.erase (s.l.begin(), s.l.begin() + latency);
    s.r.erase (s.r.begin(), s.r.begin() + latency);
    return s;
}

} // namespace tkt::bench
