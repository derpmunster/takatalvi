#include "Drums.h"
#include <tkt/Rng.h>
#include <tkt/TextUtil.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>

namespace tkt {

std::optional<DrumPattern> parseDrums (std::string_view all, std::vector<TextError>& errors)
{
    const auto before = errors.size();
    const auto lines = text::lines (all);
    const auto error = [&] (std::size_t at, std::string m) { errors.push_back ({ static_cast<int> (at) + 1, std::move (m) }); };
    DrumPattern p;
    std::map<std::string, std::pair<std::size_t, std::string>> header;
    std::size_t at = 0;

    for (; at < lines.size(); ++at)
    {
        const auto raw = text::trim (lines[at]);
        if (raw.empty()) { if (header.empty()) continue; else break; }
        const auto s = text::trim (text::withoutComment (raw));
        if (s.empty()) continue;
        const auto colon = s.find (':');
        if (colon == std::string_view::npos) { error (at, "expected 'key: value' in the header, found '" + std::string (s) + "'"); continue; }
        const std::string key (text::trim (s.substr (0, colon)));
        if (key != "format" && key != "name" && key != "type" && key != "meter" && key != "bars")
            error (at, "unknown header key '" + key + "'; known keys are format, name, type, meter, bars");
        else if (! header.emplace (key, std::pair { at, std::string (text::trim (s.substr (colon + 1))) }).second)
            error (at, "'" + key + "' is given twice");
    }

    for (const auto* key : { "format", "name", "type", "meter", "bars" })
        if (header.find (key) == header.end())
            errors.push_back ({ 0, "the header has no '" + std::string (key) + "'" });
    if (errors.size() != before) return {};

    p.name = header["name"].second;
    if (header["format"].second != "1") error (header["format"].first, "this version reads format 1");
    if (header["type"].second != "drums") error (header["type"].first, "type must be drums, not '" + header["type"].second + "'");
    const auto& meter = header["meter"].second;
    const auto slash = std::min (meter.find ('/'), meter.size());
    const auto top = text::integer (meter.substr (0, slash));
    const auto bottom = text::integer (std::string_view (meter).substr (std::min (slash + 1, meter.size())));
    if (! top || ! bottom || *top < 1 || *top > 32 || (*bottom != 2 && *bottom != 4 && *bottom != 8 && *bottom != 16))
        error (header["meter"].first, "meter must look like 4/4 or 7/8, not '" + meter + "'");
    const auto bars = text::integer (header["bars"].second);
    if (! bars || *bars < 1 || *bars > 256) error (header["bars"].first, "bars must be a whole number from 1 to 256");
    if (errors.size() != before) return {};
    p.beatsPerBar = *top;
    p.beatUnit = *bottom;
    p.bars = *bars;

    for (; at < lines.size(); ++at)
    {
        const auto w = text::words (text::withoutComment (lines[at]));
        if (w.empty()) continue;
        if (w.size() != 3) { error (at, "expected 3 columns (bar.beat.tick drum velocity), found " + std::to_string (w.size())); continue; }

        DrumHit h;
        h.line = static_cast<int> (at) + 1;
        const auto dot1 = std::min (w[0].find ('.'), w[0].size());
        const auto dot2 = std::min (w[0].find ('.', dot1 + 1), w[0].size());
        const auto part = [&] (std::size_t from, std::size_t to)
        {
            return from < to && to <= w[0].size() ? text::integer (w[0].substr (from, to - from)).value_or (-1) : -1;
        };
        const int bar = part (0, dot1), beat = part (dot1 + 1, dot2), tick = part (dot2 + 1, w[0].size());
        if (bar < 1 || bar > p.bars || beat < 1 || beat > p.beatsPerBar || tick < 0 || tick > 959)
            error (at, "position must be bar.beat.tick inside " + std::to_string (p.bars) + " bars of " + std::to_string (p.beatsPerBar) + " beats, not '" + std::string (w[0]) + "'");
        else
            h.start = (bar - 1) * p.beatsPerBar + (beat - 1) + tick / 960.0;

        if (w[1] == "kick") h.drum = Drum::Kick;
        else if (w[1] == "snare") h.drum = Drum::Snare;
        else if (w[1] == "hat") h.drum = Drum::Hat;
        else if (w[1] == "crash") h.drum = Drum::Crash;
        else error (at, "drum must be kick, snare, hat or crash, not '" + std::string (w[1]) + "'");

        const auto velocity = text::number (w[2]);
        if (! velocity || *velocity < 0 || *velocity > 1) error (at, "velocity must be 0 to 1, not '" + std::string (w[2]) + "'");
        else h.velocity = static_cast<float> (*velocity);
        p.hits.push_back (h);
    }
    if (errors.size() == before && p.hits.empty()) errors.push_back ({ 0, "there are no hits after the header" });
    if (errors.size() != before) return {};
    std::stable_sort (p.hits.begin(), p.hits.end(), [] (const auto& a, const auto& b) { return a.start < b.start; });
    return p;
}

DrumPattern simpleBeat (int beatsPerBar, int beatUnit)
{
    DrumPattern p;
    p.name = "simple beat";
    p.beatsPerBar = beatsPerBar;
    p.beatUnit = beatUnit;
    const double eighth = beatUnit / 8.0;
    int i = 0;
    for (double at = 0; at < beatsPerBar - 1e-9; at += eighth, ++i)
    {
        if (i % 2 == 0) p.hits.push_back ({ 0, at, i % 4 == 0 ? Drum::Kick : Drum::Snare, i == 0 ? 1.0f : 0.9f });
        p.hits.push_back ({ 0, at, Drum::Hat, i % 2 == 0 ? 0.8f : 0.5f });
    }
    return p;
}

//==============================================================================
namespace {

using std::numbers::pi;

/** Two-pole filter: low, band and high at once (state variable, trapezoidal). */
struct Filter
{
    Filter (double hz, double q, double rate)
    {
        const double g = std::tan (pi * std::min (hz, 0.45 * rate) / rate);
        k = 1 / q; a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void step (double x)
    {
        const double v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
        low = v2; band = v1 * k; high = x - k * v1 - v2;
    }
    double k, a1, a2, a3, s1 = 0, s2 = 0, low = 0, band = 0, high = 0;
};

/** One hit as a mono sound. `t` is in seconds everywhere, so every sample rate sounds alike. */
std::vector<float> hit (Drum drum, double v, int rate, Rng& rng)
{
    const double seconds = drum == Drum::Kick ? 0.5 : drum == Drum::Snare ? 0.4 : drum == Drum::Hat ? 0.15 : 1.8;
    std::vector<float> out (static_cast<std::size_t> (seconds * rate));
    const double tune = 1 + 0.006 * static_cast<double> (rng.gaussian());
    const auto fade = [&] (double t) { return std::min (1.0, (seconds - t) / 0.02); }; // ends at nothing

    if (drum == Drum::Kick)
    {
        // A sine that falls from 210 to 50 Hz, driven, with the slap of the beater on top.
        Filter slap (3800, 0.8, rate);
        double phase = 0;
        for (std::size_t i = 0; i < out.size(); ++i)
        {
            const double t = static_cast<double> (i) / rate;
            phase += 2 * pi * tune * (50 + 160 * std::exp (-t / 0.012)) / rate;
            slap.step (static_cast<double> (rng.bipolar()));
            const double body = std::sin (phase) * std::exp (-t / 0.13);
            out[i] = static_cast<float> (0.85 * v * fade (t) * (std::tanh (1.8 * body) + 1.1 * slap.band * std::exp (-t / 0.004) * std::min (1.0, t / 0.0004)));
        }
    }
    else if (drum == Drum::Snare)
    {
        // Two tones of the skin, and the wires as noise in a crack and a tail.
        Filter wires (1800, 0.6, rate), crack (4200, 0.7, rate);
        double p1 = 0, p2 = 0;
        for (std::size_t i = 0; i < out.size(); ++i)
        {
            const double t = static_cast<double> (i) / rate, noise = static_cast<double> (rng.bipolar());
            const double bend = 1 + 0.35 * std::exp (-t / 0.01);
            p1 += 2 * pi * tune * 192 * bend / rate;
            p2 += 2 * pi * tune * 331 * bend / rate;
            wires.step (noise);
            crack.step (noise);
            const double skin = (std::sin (p1) + 0.6 * std::sin (p2)) * std::exp (-t / 0.055);
            const double rattle = 0.75 * wires.high * std::exp (-t / 0.085) + 1.2 * crack.band * std::exp (-t / 0.012);
            out[i] = static_cast<float> (0.75 * v * fade (t) * std::tanh (1.4 * (0.7 * skin + rattle * std::min (1.0, t / 0.0003))));
        }
    }
    else
    {
        // Six tones that share no key, as a cymbal has, and noise, with everything low taken away.
        // A crash is lower, blooms for a few milliseconds and rings.
        const bool crash = drum == Drum::Crash;
        const double size = crash ? 0.62 : 1.0, corner = crash ? 2600 : 7000;
        const double ring = crash ? 0.45 : 0.02 + 0.02 * v, bloom = crash ? 0.003 : 0.0005;
        constexpr double tones[] = { 3170, 4430, 5390, 6740, 8210, 9870 };
        Filter first (corner, 0.7, rate), second (corner, 0.7, rate);
        for (std::size_t i = 0; i < out.size(); ++i)
        {
            const double t = static_cast<double> (i) / rate;
            double metal = 0;
            for (const double hz : tones)
                if (hz < 0.45 * rate) metal += std::sin (2 * pi * std::fmod (tune * size * hz * t, 1.0) + 2.3 * std::sin (2 * pi * std::fmod (tune * size * hz * 1.47 * t, 1.0)));
            first.step (0.12 * metal + 0.7 * static_cast<double> (rng.bipolar()));
            second.step (first.high);
            out[i] = static_cast<float> (0.35 * v * fade (t) * second.high * std::exp (-t / ring) * std::min (1.0, t / bloom));
        }
    }
    // Real drums, through a microphone, lose the top that raw noise has.
    Filter top (drum == Drum::Hat || drum == Drum::Crash ? 11000 : 8500, 0.6, rate);
    for (auto& sample : out)
    {
        top.step (static_cast<double> (sample));
        sample = static_cast<float> (top.low);
    }
    return out;
}

} // namespace

Audio playDrums (const DrumPattern& p, double secondsPerBeat, int times, int rate, std::size_t length, std::uint64_t seed)
{
    Audio a;
    a.sampleRate = rate;
    a.channels.assign (2, std::vector<float> (length, 0.0f));
    Rng player (seed, 900), noise (seed, 901);

    for (int time = 0; time < times; ++time)
        for (const auto& h : p.hits)
        {
            // A drummer, not a clock: up to about 3 ms late and a little uneven.
            const double late = std::clamp (0.0015 + 0.0008 * static_cast<double> (player.gaussian()), 0.0, 0.004);
            const double v = std::clamp (static_cast<double> (h.velocity) * (1 + 0.05 * static_cast<double> (player.gaussian())), 0.0, 1.0);
            const auto at = static_cast<std::size_t> (std::llround (((h.start + time * p.bars * p.beatsPerBar) * secondsPerBeat + late) * rate));
            const auto sound = hit (h.drum, v, rate, noise);
            const float left = h.drum == Drum::Hat ? 0.75f : 1.0f; // the hat stands a little to the right
            for (std::size_t i = 0; i < sound.size() && at + i < length; ++i)
            {
                a.channels[0][at + i] += left * sound[i];
                a.channels[1][at + i] += sound[i];
            }
        }
    return a;
}

} // namespace tkt
