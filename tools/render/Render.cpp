#include "Render.h"
#include "measure/Json.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <numbers>
#include <stdexcept>

namespace tkt {

static constexpr std::size_t indexOf (Part p) noexcept { return static_cast<std::size_t> (p); }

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

static std::optional<double> median (std::vector<double> v)
{
    if (v.empty()) return {};
    std::sort (v.begin(), v.end());
    const auto m = v.size() / 2;
    return v.size() % 2 ? v[m] : 0.5 * (v[m - 1] + v[m]);
}

namespace {
/** Every knob where the preset or a hand has put it, and what the macros add, as the plugin does it. */
class Knobs
{
public:
    explicit Knobs (const Preset& p) : values_ (p.values), pedals_ (p.pedals), macros_ (p.macros), more_ (values_.size()), morePedals_ (pedals_.size()) {}
    void set (ParamId id, float v) { values_[static_cast<std::size_t> (id)] = v; }
    void turn (const Turn& t)
    {
        if (t.param != nullptr) set (t.param->param, t.value);
        else                    pedals_[static_cast<std::size_t> (t.pedal)] = t.value;
    }
    void pass (Engine& engine)
    {
        MacroTable::Places places;
        for (int i = 0; i < kNumMacros; ++i) places[static_cast<std::size_t> (i)] = values_[static_cast<std::size_t> (macroParam (i))];
        macros_.add (places, more_.data(), morePedals_.data());
        for (const auto& info : paramTable()) engine.setParam (info.param, now (info.param));
        for (std::size_t i = 0; i < pedals_.size(); ++i)
            engine.setPedalParam (static_cast<int> (i), std::clamp (pedals_[i] + morePedals_[i], 0.0f, pedalParams()[i].max()));
    }
    float now (ParamId id) const { return values_[static_cast<std::size_t> (id)] + more_[static_cast<std::size_t> (id)]; }

private:
    std::array<float, kNumParams> values_;
    std::vector<float> pedals_;
    MacroTable macros_;
    std::vector<float> more_, morePedals_;
};
}

static Knobs applyPreset (Engine& engine, const Preset& preset)
{
    Knobs knobs (preset);
    knobs.pass (engine);
    engine.setBoard (BoardKind::Guitar, preset.board);
    engine.setBoard (BoardKind::Bass, preset.bassBoard);
    return knobs;
}

static std::vector<float> monoOf (const Audio& a)
{
    std::vector<float> m (a.channels[0].size());
    for (std::size_t i = 0; i < m.size(); ++i) m[i] = 0.5f * (a.channels[0][i] + a.channels[1][i]);
    return m;
}

static std::optional<double> loudnessOf (const Audio& a)
{
    const std::vector<measure::Signal> channels (a.channels.begin(), a.channels.end());
    return measure::loudness (channels, a.sampleRate);
}

static double truePeakOf (const Audio& a)
{
    double peak = measure::kFloorDb;
    for (const auto& c : a.channels) peak = std::max (peak, measure::truePeakDb (c));
    return peak;
}

void applyGain (Audio& a, double db)
{
    const auto g = static_cast<float> (std::pow (10.0, db / 20));
    for (auto& c : a.channels)
        for (auto& v : c) v *= g;
}

//==============================================================================
Riff repeated (const Riff& riff, int times)
{
    auto out = riff;
    out.bars = riff.bars * times;
    out.events.clear();
    out.kills.clear();
    for (int i = 0; i < times; ++i)
    {
        for (auto k : riff.kills)
        {
            k.start += i * riff.bars * riff.beatsPerBar;
            out.kills.push_back (k);
        }
        for (auto e : riff.events)
        {
            e.start += i * riff.bars * riff.beatsPerBar;
            out.events.push_back (e);
        }
    }
    return out;
}

Session makeSession (const Riff& riff, const std::optional<Riff>& bass, const std::optional<DrumPattern>& drums, int loops)
{
    Session s;
    const auto whole = repeated (riff, loops);
    const auto meter = [] (const auto& x) { return std::to_string (x.beatsPerBar) + "/" + std::to_string (x.beatUnit); };
    const auto check = [&] (const auto& other, const std::string& what)
    {
        if (meter (other) != meter (riff))
            throw std::runtime_error ("the " + what + " is in " + meter (other) + ", but the riff is in " + meter (riff));
        if (whole.bars % other.bars != 0)
            throw std::runtime_error ("the " + what + " has " + std::to_string (other.bars) + " bars, which does not go into the riff's " + std::to_string (whole.bars));
    };

    if (bass)
    {
        if (riff.type == "bass") throw std::runtime_error ("--riff is a bass line already, so --bass cannot be added");
        if (bass->type != "bass") throw std::runtime_error ("the file for --bass has the type " + bass->type + ", not bass");
        if (bass->bpm != riff.bpm) throw std::runtime_error ("the bass and the riff have different tempos");
        check (*bass, "bass");
        s.bass = repeated (*bass, whole.bars / bass->bars);
    }
    if (drums)
    {
        check (*drums, "drum pattern");
        s.drums = drums;
    }
    (riff.type == "bass" ? s.bass : s.guitar) = whole;
    return s;
}

//==============================================================================
namespace {
struct Recorder final : PerformanceObserver
{
    explicit Recorder (Rendered& r) : out (r) {}
    void played (Part p, std::int64_t time, const Stroke& s) noexcept override { out.played[indexOf (p)].push_back ({ time, false, s }); }
    void released (Part p, std::int64_t time, const Release& r) noexcept override
    {
        Stroke s;
        s.string = r.string;
        out.played[indexOf (p)].push_back ({ time, true, s });
    }
    Rendered& out;
};
}

Rendered render (Engine& engine, const Session& session, const Preset& preset, const RenderSettings& s)
{
    auto knobs = applyPreset (engine, preset);
    if (s.cabinet) engine.setOwnCabinet (*s.cabinet);
    if (session.bass) knobs.set (ParamId::BassLock, 0);
    knobs.pass (engine);
    if (session.guitar) engine.setTuning (session.guitar->tuning);
    if (session.bass) engine.setBassTuning (session.bass->tuning);
    engine.prepare (s.rate, s.block);
    engine.reset (s.seed);

    const float place = std::clamp (knobs.now (ParamId::PickPosition), 0.0f, 1.0f);
    const auto guitar = session.guitar ? scheduleRiff (*session.guitar, s.rate, place) : std::vector<TimedEvent> {};
    const auto kills = session.guitar ? scheduleKills (*session.guitar, s.rate) : std::vector<TimedKill> {};
    const auto bass = session.bass ? scheduleRiff (*session.bass, s.rate, place) : std::vector<TimedEvent> {};

    const auto length = static_cast<std::size_t> (std::llround ((session.lead().seconds() + s.tail) * s.rate));
    const auto latency = static_cast<std::size_t> (engine.latencySamples()), partLatency = static_cast<std::size_t> (engine.partLatencySamples());
    const auto total = length + latency;
    const auto block = static_cast<std::size_t> (s.block);

    Rendered out;
    Recorder recorder (out);
    engine.setObserver (&recorder);
    out.latency = engine.latencySamples();
    const auto stereo = [&] { return Audio { s.rate, { std::vector<float> (total, 0.0f), std::vector<float> (total, 0.0f) } }; };
    out.band = stereo();
    for (auto& p : out.parts) p = stereo();
    for (auto& p : out.strings) p.assign (total, 0.0f);

    std::size_t nextGuitar = 0, nextBass = 0, nextKill = 0;
    const auto feed = [&knobs] (const std::vector<TimedEvent>& events, std::size_t& next, std::size_t at, std::size_t n, auto&& perform)
    {
        for (; next < events.size() && events[next].time < static_cast<std::int64_t> (at + n); ++next)
        {
            const int offset = static_cast<int> (events[next].time - static_cast<std::int64_t> (at));
            if (events[next].isRelease)
            {
                auto r = events[next].release;
                r.sampleOffset = offset;
                perform (r);
            }
            else
            {
                auto k = lessMuted (events[next].stroke, std::clamp (knobs.now (ParamId::PalmDepth), 0.0f, 1.0f));
                k.sampleOffset = offset;
                k.position = std::clamp (knobs.now (ParamId::PickPosition), 0.0f, 1.0f); // both as in the plugin: where the knob is now
                perform (k);
            }
        }
    };

    double busy = 0, worst = 0;
    const double bpm = session.lead().bpm;
    auto reorder = s.reorders.begin();
    auto turn = s.turns.begin();
    const auto due = [&] (double seconds) { return static_cast<std::size_t> (std::llround (seconds * s.rate)); };
    for (std::size_t at = 0; at < total;)
    {
        for (; reorder != s.reorders.end() && due (reorder->seconds) <= at; ++reorder)
            engine.setBoard (reorder->board, reorder->order);
        for (; turn != s.turns.end() && due (turn->seconds) <= at; ++turn)
        {
            knobs.turn (*turn);
            knobs.pass (engine);
        }
        auto n = std::min (total - at, block); // the moves come at the same sample whatever the block size
        if (reorder != s.reorders.end()) n = std::min (n, due (reorder->seconds) - at);
        if (turn != s.turns.end()) n = std::min (n, due (turn->seconds) - at);
        feed (guitar, nextGuitar, at, n, [&] (const auto& e) { engine.perform (e); });
        feed (bass, nextBass, at, n, [&] (const auto& e) { engine.performBass (e); });

        for (; nextKill < kills.size() && kills[nextKill].time < static_cast<std::int64_t> (at + n); ++nextKill)
            engine.kill ({ static_cast<int> (kills[nextKill].time - static_cast<std::int64_t> (at)), kills[nextKill].down });

        const Engine::Transport transport { bpm, static_cast<double> (at) / s.rate * bpm / 60.0, true };
        const double before = cpuSeconds();
        engine.process (out.band.channels[0].data() + at, out.band.channels[1].data() + at, static_cast<int> (n), transport);
        const double took = cpuSeconds() - before;
        busy += took;
        worst = std::max (worst, took / (static_cast<double> (n) / s.rate));

        for (int p = 0; p < kNumParts; ++p)
        {
            const auto signal = engine.partSignal (static_cast<Part> (p));
            const auto i = static_cast<std::size_t> (p);
            std::copy_n (signal.strings, n, out.strings[i].data() + at);
            std::copy_n (signal.l, n, out.parts[i].channels[0].data() + at);
            std::copy_n (signal.r, n, out.parts[i].channels[1].data() + at);
        }
        at += n;
    }
    engine.setObserver (nullptr);
    out.droppedEvents = engine.droppedEvents();
    out.cpuPercent = 100 * busy / (static_cast<double> (total) / s.rate);
    out.worstBlockPercent = 100 * worst;

    // Take the latency out, so that every signal starts on the first beat.
    const auto trim = [&] (std::vector<float>& x, std::size_t late)
    {
        x.erase (x.begin(), x.begin() + static_cast<std::ptrdiff_t> (late));
        x.resize (length);
    };
    for (auto& c : out.band.channels) trim (c, latency);
    for (auto& p : out.parts) for (auto& c : p.channels) trim (c, partLatency);
    for (auto& p : out.strings) trim (p, 0);

    out.output = out.band;
    if (session.drums)
    {
        const auto& d = *session.drums;
        out.drums = playDrums (d, session.lead().secondsPerBeat(), session.lead().bars / d.bars, s.rate, length, s.seed);
        const auto own = loudnessOf (out.drums), band = loudnessOf (out.band);
        if (own && band) applyGain (out.drums, *band + s.drumLevel - *own);
        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t i = 0; i < length; ++i)
                out.output.channels[c][i] += out.drums.channels[c][i];
    }
    return out;
}

//==============================================================================
Report analyse (const Rendered& a, const Session& session, const RenderSettings& s)
{
    const auto& riff = session.lead();
    const auto lead = session.guitar ? Part::GuitarLeft : Part::Bass;
    const auto& strings = a.strings[indexOf (lead)];
    const auto length = strings.size();

    Report r;
    r.loudness = loudnessOf (a.output);
    r.truePeak = truePeakOf (a.output);
    r.samplePeak = std::max (measure::samplePeakDb (a.output.channels[0]), measure::samplePeakDb (a.output.channels[1]));
    r.spectrum = measure::thirdOctaves (monoOf (a.output), s.rate);
    r.outputClicks = measure::clicks (monoOf (a.band), s.rate);
    r.stringClicks = measure::clicks (strings, s.rate);

    // When the lead's take really struck each written note, and when it ended. A take plays the strokes of
    // a string in the order they are written, so the k-th on a string is the k-th there.
    struct Span { std::size_t from, to; };
    std::array<std::vector<Span>, kMaxStrings> byString;
    for (const auto& e : a.played[indexOf (lead)])
    {
        const auto time = std::min (static_cast<std::size_t> (e.time), length);
        auto& mine = byString[e.stroke.string];
        if (! mine.empty()) mine.back().to = std::min (mine.back().to, time);
        if (! e.isRelease) mine.push_back ({ time, length });
    }
    std::array<std::size_t, kMaxStrings> taken {};
    std::vector<Span> spans;
    for (const auto& e : riff.events)
    {
        const auto string = static_cast<std::size_t> (e.string);
        if (taken[string] >= byString[string].size()) throw std::runtime_error ("a stroke of the riff was never played");
        spans.push_back (byString[string][taken[string]++]);
    }

    const auto slice = [] (measure::Signal x, std::size_t from, std::size_t to)
    {
        to = std::min (to, x.size());
        return from < to ? x.subspan (from, to - from) : measure::Signal {};
    };
    const auto after = monoOf (a.parts[indexOf (lead)]);

    // Notes that only brush each other, because a player lets go a little late, still count as apart.
    const auto brush = static_cast<std::size_t> (0.02 * s.rate);
    for (std::size_t i = 0; i < spans.size(); ++i)
    {
        const auto& e = riff.events[i];
        NoteResult n;
        n.event = &e;
        n.seconds = static_cast<double> (spans[i].from) / s.rate;
        n.expectedHz = riff.tuning.frequency (e.string, e.fret) * std::exp2 (e.bendCents / 1200.0);

        bool alone = true;
        auto from = spans[i].from, to = spans[i].to;
        for (std::size_t k = 0; k < spans.size(); ++k)
        {
            if (k == i || spans[k].from >= spans[i].to || spans[k].to <= spans[i].from) continue;
            if (spans[k].to <= spans[i].from + brush && spans[k].from < spans[i].from) from = std::max (from, spans[k].to);
            else if (spans[k].from + brush >= spans[i].to && spans[k].from > spans[i].from) to = std::min (to, spans[k].from);
            else alone = false;
        }

        n.outputDb = measure::decay (slice (after, from, to), s.rate, n.expectedHz).peakDb;
        if (alone) // two notes at once cannot be measured apart
        {
            n.decay = measure::decay (slice (strings, from, to), s.rate, n.expectedHz);
            const auto settled = from + static_cast<std::size_t> (0.04 * s.rate); // past the pick
            const auto end = std::min (to, settled + static_cast<std::size_t> (0.6 * s.rate));
            const bool pitched = e.art != Articulation::Dead && e.art != Articulation::Scrape && e.art != Articulation::Slide
                              && e.art != Articulation::NaturalHarmonic && e.art != Articulation::PinchHarmonic;
            if (pitched) n.pitchHz = measure::pitch (slice (strings, settled, end), s.rate);
            if (n.pitchHz) n.cents = measure::cents (*n.pitchHz, n.expectedHz);
        }
        r.notes.push_back (n);
    }

    // How evenly it is played: each stroke against the one before, where both were written alike.
    std::vector<double> steps;
    for (std::size_t i = 1; i < r.notes.size(); ++i)
    {
        const auto &p = r.notes[i - 1], &q = r.notes[i];
        const auto &x = *p.event, &y = *q.event;
        if (x.string == y.string && x.fret == y.fret && x.art == y.art && x.palm == y.palm && x.accent == y.accent && x.length == y.length
            && p.outputDb > measure::kFloorDb && q.outputDb > measure::kFloorDb)
            steps.push_back (std::abs (p.outputDb - q.outputDb));
    }
    r.strokeSpreadDb = median (steps);

    if (session.guitar)
    {
        const auto left = indexOf (Part::GuitarLeft), right = indexOf (Part::GuitarRight);
        const auto strokes = [&] (std::size_t p)
        {
            std::vector<PlayedEvent> out;
            for (const auto& e : a.played[p]) if (! e.isRelease) out.push_back (e);
            // Two takes may strike the strings of a chord in a different order. Put them in the order written.
            std::stable_sort (out.begin(), out.end(), [] (const auto& x, const auto& y) { return x.stroke.string < y.stroke.string; });
            return out;
        };
        const auto l = strokes (left), q = strokes (right);
        std::vector<std::size_t> written;
        for (int string = 0; string < kMaxStrings; ++string)
            for (const auto& e : riff.events)
                if (e.string == string) written.push_back (static_cast<std::size_t> (std::llround (e.start * riff.secondsPerBeat() * s.rate)));

        Takes t;
        double sum = 0, squares = 0;
        const auto count = std::min (l.size(), q.size());
        for (std::size_t i = 0; i < count; ++i)
        {
            const double ms = 1000.0 / s.rate, apart = static_cast<double> (l[i].time - q[i].time) * ms;
            sum += apart;
            squares += apart * apart;
            t.widestMs = std::max (t.widestMs, std::abs (apart));
            t.latestMs = std::max (t.latestMs, (static_cast<double> (std::max (l[i].time, q[i].time)) - static_cast<double> (written[i])) * ms);
        }
        if (count > 1) t.spreadMs = std::sqrt (std::max (0.0, squares / static_cast<double> (count) - sum * sum / static_cast<double> (count * count)));
        t.correlation = measure::correlation (a.strings[left], a.strings[right]);
        t.bestCorrelation = measure::bestCorrelation (a.strings[left], a.strings[right], static_cast<int> (0.015 * s.rate));
        r.takes = t;

        auto guitars = a.parts[left];
        for (const auto p : { Part::GuitarRight, Part::GuitarInnerLeft, Part::GuitarInnerRight })
            for (std::size_t c = 0; c < 2 && a.plays (p); ++c)
                for (std::size_t i = 0; i < length; ++i) guitars.channels[c][i] += a.parts[indexOf (p)].channels[c][i];
        r.guitarLowDb = measure::levelBelow (monoOf (guitars), s.rate, 100);
    }
    if (session.bass || a.plays (Part::Bass))
        r.bassLowDb = measure::levelBelow (monoOf (a.parts[indexOf (Part::Bass)]), s.rate, 100);

    // Stretches with sound in them, of every part together, and the gaps between.
    std::vector<Span> all, sounding;
    for (const auto& part : a.played)
    {
        std::array<std::size_t, kMaxStrings> since;
        since.fill (length);
        const auto close = [&] (std::size_t string, std::size_t time)
        {
            if (since[string] < time) all.push_back ({ since[string], time });
            since[string] = length;
        };
        for (const auto& e : part)
        {
            const auto time = std::min (static_cast<std::size_t> (e.time), length);
            close (e.stroke.string, time);
            if (! e.isRelease) since[e.stroke.string] = time;
        }
        for (std::size_t string = 0; string < since.size(); ++string) close (string, length);
    }
    std::sort (all.begin(), all.end(), [] (auto x, auto y) { return x.from < y.from; });
    for (const auto& span : all)
    {
        if (! sounding.empty() && span.from <= sounding.back().to) sounding.back().to = std::max (sounding.back().to, span.to);
        else sounding.push_back (span);
    }

    const auto band = monoOf (a.band);
    double sum = 0;
    std::size_t count = 0;
    for (const auto& span : sounding)
        for (const double v : slice (band, span.from, span.to)) { sum += v * v; ++count; }
    r.riffDb = count > 0 ? measure::powerToDb (sum / static_cast<double> (count)) : measure::kFloorDb;

    const auto fifty = static_cast<std::size_t> (std::lround (0.05 * s.rate));
    for (std::size_t i = 0; i < sounding.size(); ++i)
    {
        const auto stop = sounding[i].to;
        const auto end = i + 1 < sounding.size() ? sounding[i + 1].from : length;
        const auto window = slice (band, stop + fifty, std::min (stop + 2 * fifty, end));
        if (window.size() * 5 < fifty) continue; // under 10 ms left to listen to
        r.gaps.push_back ({ static_cast<double> (stop) / s.rate, std::max (measure::kFloorDb, measure::rmsDb (window) - r.riffDb) });
    }
    return r;
}

//==============================================================================
std::string reportJson (const Report& r, const Rendered& a, const Session& session, const Preset& preset, const RenderSettings& s)
{
    const auto& riff = session.lead();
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
    if (session.guitar && session.bass) j.value ("bass", session.bass->name);
    if (session.drums) j.value ("drums", session.drums->name);
    j.integer ("rate", s.rate).integer ("block", s.block).integer ("seed", static_cast<long long> (s.seed));
    j.value ("seconds", static_cast<double> (a.output.channels[0].size()) / s.rate);
    j.integer ("latency_samples", a.latency).integer ("dropped_events", a.droppedEvents);
    j.value ("integrated_lufs", r.loudness, 2).value ("true_peak_dbtp", r.truePeak, 2).value ("sample_peak_dbfs", r.samplePeak, 2);
    j.value ("riff_rms_dbfs", r.riffDb, 2);

    j.object ("decay").value ("median_db_at_100ms", median (at100), 2).value ("median_db_at_300ms", median (at300), 2).end();
    j.object ("pitch").value ("median_cents", median (off), 2).value ("worst_cents", worstCents, 2)
        .integer ("notes_measured", static_cast<long long> (off.size())).end();
    j.value ("stroke_spread_db", r.strokeSpreadDb, 2);

    if (r.takes)
        j.object ("takes").value ("correlation", r.takes->correlation).value ("best_correlation_within_15ms", r.takes->bestCorrelation)
            .value ("timing_spread_ms", r.takes->spreadMs, 2).value ("widest_ms", r.takes->widestMs, 2).value ("latest_ms", r.takes->latestMs, 2).end();

    j.object ("under_100_hz").value ("guitar_db", r.guitarLowDb, 2).value ("bass_db", r.bassLowDb, 2);
    if (r.guitarLowDb && r.bassLowDb) j.value ("bass_over_guitar_db", *r.bassLowDb - *r.guitarLowDb, 2);
    j.end();

    const auto list = [&] (const char* name, const std::vector<measure::Click>& found)
    {
        j.array (name);
        for (const auto& c : found) j.object().value ("time_s", c.seconds, 4).value ("step_dbfs", c.stepDb, 1).value ("sharpness_db", c.sharpness, 1).end();
        j.end();
    };
    j.object ("clicks");
    list ("strings", r.stringClicks);
    list ("output", r.outputClicks);
    j.end();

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

//==============================================================================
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

Matching matchLoudness (const std::vector<Audio>& pieces, double target, double ceiling)
{
    Matching m;
    m.lufs = target;
    std::vector<double> loud;
    for (const auto& a : pieces)
    {
        const auto l = loudnessOf (a);
        if (! l) throw std::runtime_error ("a piece is silent or shorter than 0.4 s, so its loudness cannot be matched");
        loud.push_back (*l);
        m.lufs = std::min (m.lufs, ceiling - truePeakOf (a) + *l); // the loudest this piece can be
    }
    for (const double l : loud) m.gainsDb.push_back (m.lufs - l);
    return m;
}

} // namespace tkt
