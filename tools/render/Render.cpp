#include "Render.h"
#include "measure/Json.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <numbers>

namespace tkt {

/** Processor time of this thread where the system has it, so that other programs do not count. */
static double cpuSeconds()
{
   #if defined(CLOCK_THREAD_CPUTIME_ID)
    timespec t {};
    clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t);
    return static_cast<double> (t.tv_sec) + static_cast<double> (t.tv_nsec) * 1e-9;
   #else
    return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count();
   #endif
}

static void applyPreset (Engine& engine, const Preset& preset)
{
    for (const auto& info : paramTable())
        engine.setParam (info.param, preset.values[static_cast<std::size_t> (info.param)]);
}

Rendered render (Engine& engine, const Riff& riff, const Preset& preset, const RenderSettings& s)
{
    applyPreset (engine, preset);
    engine.setTuning (riff.tuning);
    engine.prepare (s.rate, s.block);
    engine.reset (s.seed);

    const auto events = scheduleRiff (riff, s.rate, preset.values[static_cast<std::size_t> (ParamId::PickPosition)]);
    const auto length = static_cast<std::size_t> (std::llround ((riff.seconds() + s.tail) * s.rate)) + static_cast<std::size_t> (engine.latencySamples());

    Rendered out;
    out.latency = engine.latencySamples();
    out.output.sampleRate = s.rate;
    out.output.channels.assign (2, std::vector<float> (length, 0.0f));
    out.strings.assign (length, 0.0f);

    double busy = 0, worst = 0;
    std::size_t next = 0;
    for (std::size_t at = 0; at < length;)
    {
        const auto n = std::min (length - at, static_cast<std::size_t> (s.block));
        for (; next < events.size() && events[next].time < static_cast<std::int64_t> (at + n); ++next)
        {
            const int offset = static_cast<int> (events[next].time - static_cast<std::int64_t> (at));
            if (events[next].isRelease)
            {
                auto r = events[next].release;
                r.sampleOffset = offset;
                engine.perform (r);
            }
            else
            {
                auto k = events[next].stroke;
                k.sampleOffset = offset;
                engine.perform (k);
            }
        }

        const Engine::Transport transport { riff.bpm, static_cast<double> (at) / s.rate * riff.bpm / 60.0, true };
        const double before = cpuSeconds();
        engine.process (out.output.channels[0].data() + at, out.output.channels[1].data() + at, static_cast<int> (n), transport);
        const double took = cpuSeconds() - before;
        busy += took;
        worst = std::max (worst, took / (static_cast<double> (n) / s.rate));

        std::copy_n (engine.cleanSignal(), n, out.strings.begin() + static_cast<std::ptrdiff_t> (at));
        at += n;
    }

    out.droppedEvents = engine.droppedEvents();
    out.cpuPercent = 100 * busy / (static_cast<double> (length) / s.rate);
    out.worstBlockPercent = 100 * worst;
    return out;
}

Report analyse (const Rendered& a, const Riff& riff, const RenderSettings& s)
{
    Report r;
    const measure::Signal left = a.output.channels[0], right = a.output.channels[1];
    const measure::Signal both[] = { left, right };
    r.loudness = measure::loudness (both, s.rate);
    r.truePeak = std::max (measure::truePeakDb (left), measure::truePeakDb (right));
    r.samplePeak = std::max (measure::samplePeakDb (left), measure::samplePeakDb (right));

    std::vector<float> mono (left.size());
    for (std::size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (left[i] + right[i]);
    r.spectrum = measure::thirdOctaves (mono, s.rate);

    // When each note starts and ends, in samples.
    struct Span { std::size_t from, to; };
    std::vector<Span> spans (riff.events.size());
    const double samplesPerBeat = riff.secondsPerBeat() * s.rate;
    const auto toSample = [&] (double beats) { return std::min (static_cast<std::size_t> (std::llround (beats * samplesPerBeat)), a.strings.size()); };
    for (std::size_t i = 0; i < spans.size(); ++i)
    {
        const auto& e = riff.events[i];
        double end = e.start + e.length;
        for (std::size_t k = i + 1; k < riff.events.size(); ++k)
            if (riff.events[k].string == e.string) { end = std::min (end, riff.events[k].start); break; }
        spans[i] = { toSample (e.start), toSample (end) };
    }

    const auto slice = [] (measure::Signal x, std::size_t from, std::size_t to)
    {
        to = std::min (to, x.size());
        return from < to ? x.subspan (from, to - from) : measure::Signal {};
    };
    const auto latency = static_cast<std::size_t> (a.latency);

    for (std::size_t i = 0; i < spans.size(); ++i)
    {
        const auto& e = riff.events[i];
        NoteResult n;
        n.event = &e;
        n.seconds = static_cast<double> (spans[i].from) / s.rate;
        n.expectedHz = riff.tuning.frequency (e.string, e.fret) * std::exp2 (e.bendCents / 1200.0);
        n.outputDb = measure::decay (slice (mono, spans[i].from + latency, spans[i].to + latency), s.rate, n.expectedHz).peakDb;

        // Two notes at once cannot be measured apart, so decay and pitch are for notes that ring alone.
        bool alone = true;
        for (std::size_t k = 0; k < spans.size(); ++k)
            if (k != i && spans[k].from < spans[i].to && spans[k].to > spans[i].from) alone = false;
        if (alone)
        {
            n.decay = measure::decay (slice (a.strings, spans[i].from, spans[i].to), s.rate, n.expectedHz);
            const auto settled = spans[i].from + static_cast<std::size_t> (0.04 * s.rate); // past the pick
            const auto end = std::min (spans[i].to, settled + static_cast<std::size_t> (0.6 * s.rate));
            const bool pitched = e.art != Articulation::Dead && e.art != Articulation::Scrape && e.art != Articulation::Slide
                              && e.art != Articulation::NaturalHarmonic && e.art != Articulation::PinchHarmonic;
            if (pitched) n.pitchHz = measure::pitch (slice (a.strings, settled, end), s.rate);
            if (n.pitchHz) n.cents = measure::cents (*n.pitchHz, n.expectedHz);
        }
        r.notes.push_back (n);
    }

    // Stretches with sound in them, and the gaps between.
    std::sort (spans.begin(), spans.end(), [] (auto x, auto y) { return x.from < y.from; });
    std::vector<Span> sounding;
    for (const auto& span : spans)
    {
        if (! sounding.empty() && span.from <= sounding.back().to) sounding.back().to = std::max (sounding.back().to, span.to);
        else sounding.push_back (span);
    }

    double sum = 0;
    std::size_t count = 0;
    for (const auto& span : sounding)
        for (const double v : slice (mono, span.from + latency, span.to + latency)) { sum += v * v; ++count; }
    r.riffDb = count > 0 ? measure::powerToDb (sum / static_cast<double> (count)) : measure::kFloorDb;

    const auto fifty = static_cast<std::size_t> (std::lround (0.05 * s.rate));
    for (std::size_t i = 0; i < sounding.size(); ++i)
    {
        const auto stop = sounding[i].to;
        const auto end = i + 1 < sounding.size() ? sounding[i + 1].from : a.strings.size() - latency;
        const auto window = slice (mono, stop + fifty + latency, std::min (stop + 2 * fifty, end) + latency);
        if (window.size() * 5 < fifty) continue; // under 10 ms left to listen to
        r.gaps.push_back ({ static_cast<double> (stop) / s.rate, std::max (measure::kFloorDb, measure::rmsDb (window) - r.riffDb) });
    }
    return r;
}

static std::optional<double> median (std::vector<double> v)
{
    if (v.empty()) return {};
    std::sort (v.begin(), v.end());
    const auto m = v.size() / 2;
    return v.size() % 2 ? v[m] : 0.5 * (v[m - 1] + v[m]);
}

std::string reportJson (const Report& r, const Rendered& a, const Riff& riff, const Preset& preset, const RenderSettings& s)
{
    std::vector<double> at100, at300, off;
    for (const auto& n : r.notes)
    {
        if (n.decay.at100ms) at100.push_back (*n.decay.at100ms);
        if (n.decay.at300ms) at300.push_back (*n.decay.at300ms);
        if (n.cents) off.push_back (*n.cents);
    }
    std::optional<double> worstCents, worstGap;
    for (const double c : off) if (! worstCents || std::abs (c) > std::abs (*worstCents)) worstCents = c;
    for (const auto& g : r.gaps) worstGap = std::max (worstGap.value_or (measure::kFloorDb), g.db);

    Json j;
    j.object();
    j.integer ("format", 1);
    j.value ("riff", riff.name).value ("preset", preset.name);
    j.integer ("rate", s.rate).integer ("block", s.block).integer ("seed", static_cast<long long> (s.seed));
    j.value ("seconds", static_cast<double> (a.strings.size()) / s.rate);
    j.integer ("latency_samples", a.latency).integer ("dropped_events", a.droppedEvents);
    j.value ("integrated_lufs", r.loudness, 2).value ("true_peak_dbtp", r.truePeak, 2).value ("sample_peak_dbfs", r.samplePeak, 2);
    j.value ("riff_rms_dbfs", r.riffDb, 2);

    j.object ("decay").value ("median_db_at_100ms", median (at100), 2).value ("median_db_at_300ms", median (at300), 2).end();
    j.object ("pitch").value ("median_cents", median (off), 2).value ("worst_cents", worstCents, 2)
        .integer ("notes_measured", static_cast<long long> (off.size())).end();
    j.object ("gap_noise").value ("worst_db", worstGap, 2).array ("gaps");
    for (const auto& g : r.gaps) j.object().value ("stop_s", g.seconds).value ("db", g.db, 2).end();
    j.end().end();

    j.array ("third_octaves");
    for (const auto& b : r.spectrum) j.object().value ("hz", b.hz, 1).value ("db", b.db, 2).end();
    j.end();

    // A note too short to measure, or one of a chord, has no level of its own.
    const auto known = [] (double db) { return db > measure::kFloorDb ? std::optional (db) : std::nullopt; };
    j.array ("notes");
    for (const auto& n : r.notes)
        j.object().integer ("line", n.event->line).value ("time_s", n.seconds, 4)
            .integer ("string", riff.tuning.strings - n.event->string).integer ("fret", n.event->fret)
            .value ("string_peak_db", known (n.decay.peakDb), 2)
            .value ("db_at_100ms", n.decay.at100ms, 2).value ("db_at_300ms", n.decay.at300ms, 2)
            .value ("output_peak_db", known (n.outputDb), 2)
            .value ("expected_hz", n.expectedHz).value ("pitch_hz", n.pitchHz).value ("cents", n.cents, 2).end();
    j.end();

    // Last, because it is the only part that differs from run to run.
    j.object ("cpu").value ("percent", a.cpuPercent).value ("worst_block_percent", a.worstBlockPercent).end();
    return j.end().text();
}

measure::Aliasing aliasTest (Engine& engine, const Preset& preset, int rate, int block)
{
    applyPreset (engine, preset);
    engine.setParam (ParamId::AmpDrive, paramInfo (ParamId::AmpDrive).max);
    engine.prepare (rate, block);

    const double hz = measure::aliasTestFrequency (5000.0, rate);
    const auto settle = static_cast<std::size_t> (rate);
    const auto length = settle + measure::kAliasLength;
    std::vector<float> l (length), r;
    for (std::size_t i = 0; i < length; ++i)
        l[i] = static_cast<float> (0.25 * std::sin (2 * std::numbers::pi * std::fmod (hz * static_cast<double> (i) / rate, 1.0)));
    r = l;

    for (std::size_t at = 0; at < length; at += static_cast<std::size_t> (block))
        engine.process (l.data() + at, r.data() + at, static_cast<int> (std::min (length - at, static_cast<std::size_t> (block))), {});

    return measure::aliasing (measure::Signal (l).subspan (settle), rate, hz);
}

} // namespace tkt
