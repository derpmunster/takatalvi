#pragma once
// What the tests and the bench of the seven pedals of movement and space share: a riff on the real strings,
// before and after the real amp, and a song position to play it at.
#include "measure/Fft.h"
#include "measure/Measure.h"
#include <tkt/DenormalGuard.h>
#include <tkt/Models.h>
#include <tkt/Pedals.h>
#include <tkt/RiffText.h>
#include <tkt/Rng.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <map>
#include <numbers>
#include <sstream>
#include <stdexcept>

namespace tkt::lab {

using Buffer = std::vector<float>;
struct Sound
{
    int rate = 48000;
    Buffer l, r, clean;
    std::size_t size() const { return l.size(); }
};
inline std::size_t at (double seconds, double rate) { return static_cast<std::size_t> (std::llround (seconds * rate)); }
inline double db (double x) { return 20 * std::log10 (std::max (x, 1e-12)); }
inline double fromDb (double x) { return std::pow (10.0, x / 20); }

//==============================================================================
struct Turn { std::size_t at; int index; float value; };
struct Run
{
    double bpm = 108;
    bool playing = true;
    int block = 128;
    std::function<int()> cut {};                       ///< if set, the length of each block
    std::function<void (Context&, std::size_t)> song {}; ///< if set, fills in the song position at a sample
    std::vector<Turn> turns {};                        ///< knobs that move, by time. A block starts at each.
};

/** Plays a sound through a pedal that has been prepared and reset. */
inline Sound through (Processor& pedal, const Sound& in, const Run& run = {})
{
    const DenormalGuard guard;
    Sound out = in;
    std::size_t turn = 0;
    for (std::size_t a = 0; a < in.size();)
    {
        for (; turn < run.turns.size() && run.turns[turn].at <= a; ++turn) pedal.setParam (run.turns[turn].index, run.turns[turn].value);
        auto n = std::min (in.size() - a, static_cast<std::size_t> (run.cut ? run.cut() : run.block));
        if (turn < run.turns.size()) n = std::min (n, run.turns[turn].at - a);
        Context c;
        c.sampleRate = in.rate;
        c.clean = in.clean.data() + a;
        c.bpm = run.bpm;
        c.playing = run.playing;
        c.beat = run.playing ? static_cast<double> (a) / in.rate * run.bpm / 60 : 0;
        if (run.song) run.song (c, a);
        pedal.process (out.l.data() + a, out.r.data() + a, static_cast<int> (n), c);
        a += n;
    }
    return out;
}

struct Knob { int index; double value; };
inline std::unique_ptr<Processor> pedal (PedalType type, int rate, const std::vector<Knob>& knobs = {}, int mode = 0, int maxBlock = 2048)
{
    auto p = makePedal (type);
    p->prepare (rate, maxBlock);
    for (const auto& k : knobs) p->setParam (k.index, static_cast<float> (k.value));
    const auto& info = pedalInfo (type);
    if (info.numModes > 1) p->setParam (info.numKnobs, static_cast<float> (mode) / static_cast<float> (info.numModes - 1));
    p->reset();
    return p;
}

//==============================================================================
/** The first bars of the riff on the modelled strings, 108 bpm. */
inline Buffer playStrings (const std::string& riffFile, int rate, int bars, std::uint64_t seed, double tail)
{
    std::ifstream file (riffFile);
    std::stringstream text;
    text << file.rdbuf();
    std::vector<TextError> errors;
    const auto riff = parseRiff (text.str(), errors);
    if (! riff) throw std::runtime_error ("cannot read " + riffFile);
    const auto strings = makeGuitar (PickupKind::TightHumbucker);
    strings->prepare (rate, 4096);
    strings->setTuning (riff->tuning);
    strings->reset (seed);
    const double seconds = bars * riff->beatsPerBar * riff->secondsPerBeat();
    Buffer x (at (seconds + tail, rate), 0.0f);
    std::size_t done = 0;
    const auto until = [&] (std::size_t end)
    {
        for (; done < end;)
        {
            const auto n = std::min<std::size_t> (4096, end - done);
            strings->process (x.data() + done, static_cast<int> (n));
            done += n;
        }
    };
    for (const auto& e : scheduleRiff (*riff, rate, 0.3f))
    {
        const auto when = static_cast<std::size_t> (e.time);
        if (when >= at (seconds, rate)) break;
        until (when);
        if (e.isRelease) strings->release (e.release); else strings->stroke (e.stroke);
    }
    until (at (seconds, rate));
    for (int s = 0; s < 9; ++s) { Release r; r.string = static_cast<std::uint8_t> (s); strings->release (r); }
    until (x.size());
    return x;
}
inline Buffer amped (const Buffer& clean, int rate)
{
    const DenormalGuard guard;
    std::vector<std::unique_ptr<Processor>> chain;
    chain.push_back (makeGate());
    chain.push_back (makeIndustrialAmp());
    chain.push_back (makeGuitarCabinet());
    int late = 0;
    for (auto& p : chain) { p->prepare (rate, 512); p->reset(); late += p->latencySamples(); }
    Buffer l = clean;
    l.resize (clean.size() + static_cast<std::size_t> (late), 0.0f);
    Buffer r = l, key = l;
    for (std::size_t a = 0; a < l.size(); a += 512)
    {
        Context c;
        c.sampleRate = rate;
        c.clean = key.data() + a;
        for (auto& p : chain) p->process (l.data() + a, r.data() + a, static_cast<int> (std::min<std::size_t> (512, l.size() - a)), c);
    }
    l.erase (l.begin(), l.begin() + late);
    return l;
}

/** The two places on a board. Before the amp: one take, the same on both sides. After it: two takes, left and right. */
struct Places { Sound before, after; };
inline const Places& places (const std::string& riffFile, int rate, int bars = 4, double tail = 1.0)
{
    static std::map<std::pair<int, int>, Places> kept;
    auto& p = kept[{ rate, bars * 100 + static_cast<int> (tail * 10) }];
    if (p.before.size() > 0) return p;
    const auto one = playStrings (riffFile, rate, bars, 7, tail), two = playStrings (riffFile, rate, bars, 8, tail);
    p.before = { rate, one, one, one };
    p.after = { rate, amped (one, rate), amped (two, rate), one };
    for (std::size_t i = 0; i < one.size(); ++i) p.after.clean[i] = 0.5f * (one[i] + two[i]);
    return p;
}
inline Sound sine (double hz, double level, double seconds, int rate)
{
    Sound s;
    s.rate = rate;
    s.l.resize (at (seconds, rate));
    for (std::size_t i = 0; i < s.l.size(); ++i) s.l[i] = static_cast<float> (level * std::sin (2 * std::numbers::pi * hz * static_cast<double> (i) / rate));
    s.r = s.clean = s.l;
    return s;
}
inline Sound silence (double seconds, int rate)
{
    Sound s;
    s.rate = rate;
    s.l.assign (at (seconds, rate), 0.0f);
    s.r = s.clean = s.l;
    return s;
}
/** A picked low string written as a formula, so that it is the same sound at every sample rate, which a rendered
    string is not quite: 250 partials of 34.65 Hz, struck again every `every` seconds. Left and right are two takes. */
inline Sound formula (double seconds, int rate, double every = 0.25)
{
    Sound s = silence (seconds, rate);
    std::vector<double> l (s.size()), r (s.size());
    Rng rng (11);
    for (int k = 1; k <= 250; ++k)
    {
        const double hz = 34.65 * k * std::sqrt (1 + 2e-5 * k * k), size = 0.12 / std::pow (k, 0.7), fall = 2.0 + 0.05 * k;
        if (hz > 11000) break;
        const auto turn = std::polar (1.0, 2 * std::numbers::pi * hz / rate);
        auto a = std::polar (1.0, 2 * std::numbers::pi * rng.uniform()), b = std::polar (1.0, 2 * std::numbers::pi * rng.uniform());
        for (std::size_t i = 0; i < s.size(); ++i)
        {
            const double t = std::fmod (static_cast<double> (i) / rate, every);
            // Rises in about 2 ms and is back at nothing when the next one starts.
            const double shape = size * std::exp (-fall * t) * (1 - std::exp (-t / 0.001)) * (1 - std::exp ((t - every) / 0.004));
            l[i] += shape * a.imag();
            r[i] += shape * b.imag();
            a *= turn;
            b *= turn;
        }
    }
    for (std::size_t i = 0; i < s.size(); ++i) { s.l[i] = static_cast<float> (l[i]); s.r[i] = static_cast<float> (r[i]); s.clean[i] = 0.5f * (s.l[i] + s.r[i]); }
    return s;
}
inline Sound noise (double level, double seconds, int rate, std::uint64_t seed = 3)
{
    Sound s = silence (seconds, rate);
    Rng rng (seed);
    for (std::size_t i = 0; i < s.size(); ++i) { s.l[i] = static_cast<float> (level) * rng.gaussian(); s.r[i] = static_cast<float> (level) * rng.gaussian(); s.clean[i] = 0.5f * (s.l[i] + s.r[i]); }
    return s;
}

//==============================================================================
inline double power (const Buffer& x, std::size_t from, std::size_t to)
{
    double sum = 0;
    to = std::min (to, x.size());
    for (std::size_t i = from; i < to; ++i) sum += static_cast<double> (x[i]) * x[i];
    return to > from ? sum / static_cast<double> (to - from) : 0;
}
/** Level of both sides together, in dBFS. */
inline double level (const Sound& s, double from = 0, double to = 1e9)
{
    const auto a = at (from, s.rate), b = std::min (at (std::min (to, 1e6), s.rate), s.size());
    return 10 * std::log10 (std::max (1e-20, 0.5 * (power (s.l, a, b) + power (s.r, a, b))));
}
inline double levelChange (const Sound& in, const Sound& out) { return level (out) - level (in); }
inline double likeness (const Sound& s) { return measure::correlation (s.l, s.r); }
inline Sound difference (const Sound& a, const Sound& b)
{
    Sound d = a;
    for (std::size_t i = 0; i < d.size(); ++i) { d.l[i] -= b.l[i]; d.r[i] -= b.r[i]; }
    return d;
}
inline Buffer middle (const Sound& s)
{
    Buffer m (s.size());
    for (std::size_t i = 0; i < m.size(); ++i) m[i] = 0.5f * (s.l[i] + s.r[i]);
    return m;
}
/** Level between two frequencies, dBFS, both sides together. */
inline double band (const Sound& s, double low, double high)
{
    double sum = 0;
    for (const auto* x : { &s.l, &s.r })
    {
        std::vector<std::complex<double>> f (measure::nextPowerOfTwo (x->size()));
        for (std::size_t i = 0; i < x->size(); ++i) f[i] = (*x)[i];
        measure::fft (f);
        const double bin = s.rate / static_cast<double> (f.size());
        for (std::size_t k = static_cast<std::size_t> (low / bin) + 1; k < f.size() / 2 && static_cast<double> (k) * bin < high; ++k)
            sum += 2 * std::norm (f[k]) / (static_cast<double> (f.size()) * static_cast<double> (x->size()));
    }
    return 10 * std::log10 (std::max (1e-20, 0.5 * sum));
}
/** Level of each third octave, both sides together. */
inline std::vector<measure::Band> thirds (const Sound& s)
{
    auto x = measure::thirdOctaves (s.l, s.rate);
    const auto y = measure::thirdOctaves (s.r, s.rate);
    for (std::size_t i = 0; i < x.size(); ++i) x[i].db = 10 * std::log10 (0.5 * (std::pow (10, x[i].db / 10) + std::pow (10, y[i].db / 10)));
    return x;
}
struct Worst { double db = 0, hz = 0; };
/** Likeness of left and right between two frequencies: 1 is mono, 0 as wide as two guitars that never met. */
inline double likeness (const Sound& s, double low, double high)
{
    std::vector<std::complex<double>> f (measure::nextPowerOfTwo (s.size())), g (f.size());
    for (std::size_t i = 0; i < s.size(); ++i) { f[i] = s.l[i]; g[i] = s.r[i]; }
    measure::fft (f);
    measure::fft (g);
    double both = 0, left = 0, right = 0;
    for (std::size_t k = 1; k < f.size() / 2; ++k)
        if (const double hz = static_cast<double> (k) * s.rate / static_cast<double> (f.size()); hz > low && hz < high)
        {
            both += std::real (f[k] * std::conj (g[k]));
            left += std::norm (f[k]);
            right += std::norm (g[k]);
        }
    return both / std::sqrt (left * right + 1e-30);
}
/** What a pedal does to each third octave, against what it does at another rate: the largest difference from
    40 Hz to 9 kHz, in the bands that hold more than `floor` dB of the whole. The strings themselves differ a
    little from rate to rate where they are quiet, so either the change or the result has to agree. */
inline Worst apart (const Sound& inA, const Sound& outA, const Sound& inB, const Sound& outB, double floor = -50, double top = 9000)
{
    const auto a = thirds (inA), b = thirds (outA), c = thirds (inB), d = thirds (outB);
    double most = -200;
    for (const auto& t : b) most = std::max (most, t.db);
    Worst w;
    for (std::size_t i = 0; i < std::min (a.size(), c.size()); ++i)
        if (a[i].hz > 40 && a[i].hz < top && b[i].db > most + floor)
        {
            const double result = d[i].db - b[i].db, change = result - (c[i].db - a[i].db), e = std::abs (result) < std::abs (change) ? result : change;
            if (std::abs (e) > std::abs (w.db)) w = { e, a[i].hz };
        }
    return w;
}
/** The clicks in either side that were not there before, not within 8 ms of one that was. */
inline int newClicks (const Sound& in, const Sound& out, double* worstDb = nullptr)
{
    int count = 0;
    for (int side = 0; side < 2; ++side)
    {
        const auto old = measure::clicks (side ? in.r : in.l, in.rate), now = measure::clicks (side ? out.r : out.l, out.rate);
        for (const auto& c : now)
        {
            const bool known = std::any_of (old.begin(), old.end(), [&] (const auto& o) { return std::abs (o.seconds - c.seconds) < 0.008; });
            if (known) continue;
            ++count;
            if (worstDb) *worstDb = std::max (*worstDb, c.stepDb);
        }
    }
    return count;
}

//==============================================================================
/** One low string struck once and left to ring (palm 0) or muted. */
inline Sound chug (int rate, float palm, double seconds)
{
    const auto strings = makeGuitar (PickupKind::TightHumbucker);
    strings->prepare (rate, 4096);
    strings->setTuning (Tuning::guitarStandard());
    strings->reset (5);
    Stroke k;
    k.velocity = 0.9f;
    k.palm = palm;
    k.art = palm > 0 ? Articulation::PalmMute : Articulation::Open;
    k.position = 0.3f;
    strings->stroke (k);
    Sound s = silence (seconds, rate);
    for (std::size_t a = 0; a < s.size(); a += 4096) strings->process (s.l.data() + a, static_cast<int> (std::min<std::size_t> (4096, s.size() - a)));
    s.r = s.clean = s.l;
    return s;
}
/** How far the partials of a note stand over what lies between them, dB, from `low` to `high` Hz. A note
    gives a large figure, noise gives 0. */
inline double tonality (const Buffer& x, int rate, double hz, double from, double seconds, double low, double high)
{
    const auto first = at (from, rate), n = at (seconds, rate);
    std::vector<std::complex<double>> f (4 * measure::nextPowerOfTwo (n));
    for (std::size_t i = 0; i < n; ++i)
        f[i] = x[first + i] * (0.42 - 0.5 * std::cos (2 * std::numbers::pi * static_cast<double> (i) / static_cast<double> (n)) + 0.08 * std::cos (4 * std::numbers::pi * static_cast<double> (i) / static_cast<double> (n)));
    measure::fft (f);
    double on = 0, off = 0;
    int ons = 0, offs = 0;
    for (std::size_t k = 1; k < f.size() / 2; ++k)
    {
        const double at = static_cast<double> (k) * rate / static_cast<double> (f.size());
        if (at < low || at > high) continue;
        const double place = at / hz - std::round (at / hz);
        if (std::abs (place) < 0.15) { on += std::norm (f[k]); ++ons; }
        else if (std::abs (place) > 0.35) { off += std::norm (f[k]); ++offs; }
    }
    return 10 * std::log10 ((on / ons + 1e-30) / (off / offs + 1e-30));
}

/** The part of `y` that no filter could have made from `x`, relative to `y`, dB. */
inline double foreign (const Buffer& x, const Buffer& y)
{
    constexpr std::size_t n = 2048;
    std::vector<double> xx (n / 2), yy (n / 2);
    std::vector<std::complex<double>> xy (n / 2), f (n), g (n);
    for (std::size_t a = 0; a + n <= x.size(); a += n / 2)
    {
        for (std::size_t i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * static_cast<double> (i) / n);
            f[i] = w * x[a + i];
            g[i] = w * y[a + i];
        }
        measure::fft (f);
        measure::fft (g);
        for (std::size_t k = 0; k < n / 2; ++k) { xx[k] += std::norm (f[k]); yy[k] += std::norm (g[k]); xy[k] += std::conj (f[k]) * g[k]; }
    }
    double all = 0, own = 0;
    for (std::size_t k = 1; k < n / 2; ++k) { all += yy[k]; own += std::norm (xy[k]) / (xx[k] + 1e-20); }
    return 10 * std::log10 (std::max (1e-12, (all - own) / all));
}

//==============================================================================
/** What a room makes of one click: only its answer, on one side. */
inline Buffer answer (Processor& room, int rate, double seconds)
{
    auto s = silence (seconds, rate);
    s.l[0] = s.r[0] = s.clean[0] = 1.0f;
    return through (room, s).l;
}
/** Seconds that a sound takes to fall by 60 dB, from its fall between -5 and -35 dB, in one band. */
inline double fallTime (const Buffer& x, int rate, double low, double high)
{
    const auto size = measure::nextPowerOfTwo (2 * x.size());
    std::vector<std::complex<double>> f (size);
    for (std::size_t i = 0; i < x.size(); ++i) f[i] = x[i];
    measure::fft (f);
    for (std::size_t k = 0; k < size; ++k)
    {
        const double hz = static_cast<double> (std::min (k, size - k)) * rate / static_cast<double> (size);
        if (hz < low || hz > high) f[k] = 0;
    }
    measure::fft (f, true);
    std::vector<double> left (x.size() + 1, 0.0); // the energy still to come
    for (std::size_t i = x.size(); i-- > 0;) left[i] = left[i + 1] + std::norm (f[i]);
    std::size_t a = 0, b = 0;
    while (a < x.size() && left[a] > left[0] * std::pow (10, -0.5)) ++a;
    while (b < x.size() && left[b] > left[0] * std::pow (10, -3.5)) ++b;
    return 2.0 * static_cast<double> (b - a) / rate;
}
/** Seconds until the answer is as dense as noise: the first time that the share of samples that stand out of a
    20 ms window is nine tenths of what it is in noise. */
inline double denseAfter (const Buffer& x, int rate)
{
    const auto n = at (0.020, rate);
    for (std::size_t a = 0; a + n < x.size(); a += n / 10)
    {
        double power = 0;
        for (std::size_t i = a; i < a + n; ++i) power += static_cast<double> (x[i]) * x[i] / static_cast<double> (n);
        if (power < 1e-16) continue;
        std::size_t out = 0;
        for (std::size_t i = a; i < a + n; ++i) out += static_cast<double> (x[i]) * x[i] > power;
        if (static_cast<double> (out) / static_cast<double> (n) > 0.9 * 0.3173) return (static_cast<double> (a) + static_cast<double> (n) / 2) / rate;
    }
    return 1e9;
}
/** How far the strongest tone of a stretch stands over the tones around it, dB, 200 Hz to 4 kHz. Noise that dies at
    the same pace gives 9 to 12. */
inline double ringing (const Buffer& x, int rate, double from, double seconds)
{
    const auto start = at (from, rate), n = at (seconds, rate);
    std::vector<std::complex<double>> f (2 * measure::nextPowerOfTwo (n));
    for (std::size_t i = 0; i < n && start + i < x.size(); ++i) f[i] = x[start + i] * (0.5 - 0.5 * std::cos (2 * std::numbers::pi * static_cast<double> (i) / static_cast<double> (n)));
    measure::fft (f);
    const double bin = rate / static_cast<double> (f.size());
    std::vector<double> sum (f.size() / 2 + 1, 0.0);
    for (std::size_t k = 0; k < f.size() / 2; ++k) sum[k + 1] = sum[k] + std::norm (f[k]);
    const auto reach = static_cast<std::size_t> (100 / bin);
    double most = 0;
    for (auto k = static_cast<std::size_t> (200 / bin); k < static_cast<std::size_t> (4000 / bin); ++k)
        if (const double around = (sum[k + reach + 1] - sum[k - reach]) / static_cast<double> (2 * reach + 1); around > 1e-9 * sum.back() / static_cast<double> (sum.size())) // the rest has died away
            most = std::max (most, std::norm (f[k]) / around);
    return 10 * std::log10 (most);
}

} // namespace tkt::lab
