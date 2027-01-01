#include <tkt/TextUtil.h>
#include <tkt/RiffText.h>
#include <algorithm>
#include <cmath>
#include <map>

namespace tkt {

static constexpr int kTicks = 960;
static constexpr std::size_t kColumns = 13;

std::string describe (const TextError& e, std::string_view fileName)
{
    return std::string (fileName) + ":" + (e.line > 0 ? std::to_string (e.line) + ":" : "") + " " + e.message;
}

namespace {

struct ArtName { std::string_view name; Articulation art; };
constexpr ArtName artNames[] = {
    { "open", Articulation::Open },       { "mute", Articulation::PalmMute },
    { "dead", Articulation::Dead },       { "hammer", Articulation::HammerOn },
    { "pull", Articulation::PullOff },    { "slide", Articulation::Slide },
    { "vibrato", Articulation::Vibrato }, { "harmonic", Articulation::NaturalHarmonic },
    { "pinch", Articulation::PinchHarmonic }, { "scrape", Articulation::Scrape },
};

std::string quoted (std::string_view s) { return "'" + std::string (s) + "'"; }

class Parser
{
public:
    Parser (std::string_view text, std::vector<TextError>& errors) : lines_ (text::lines (text)), errors_ (errors) {}

    std::optional<Riff> run()
    {
        const auto before = errors_.size();
        readHeader();
        if (errors_.size() != before)
            return {}; // events cannot be judged without the metre and the tuning
        for (; at_ < lines_.size(); ++at_)
            readEvent();
        if (errors_.size() == before && riff_.events.empty())
            error (0, "there are no notes after the header; a blank line must stand between the two");
        std::stable_sort (riff_.events.begin(), riff_.events.end(),
                          [] (const auto& a, const auto& b) { return a.start < b.start; });
        std::stable_sort (riff_.kills.begin(), riff_.kills.end(), [] (const auto& a, const auto& b) { return a.start < b.start; });
        if (errors_.size() == before)
            checkPlayable();
        if (errors_.size() != before)
            return {};
        return riff_;
    }

private:
    struct Value { int line; std::string_view text; };

    void error (int line, std::string message) { errors_.push_back ({ line, std::move (message) }); }

    void readHeader()
    {
        constexpr std::string_view keys[] = { "format", "name", "type", "bpm", "meter", "bars", "tuning", "root" };
        std::map<std::string_view, Value> values;
        bool started = false;

        for (; at_ < lines_.size(); ++at_)
        {
            const int line = static_cast<int> (at_) + 1;
            const auto raw = text::trim (lines_[at_]);
            if (raw.empty())
            {
                if (started) break;
                continue;
            }
            const auto s = text::trim (text::withoutComment (raw));
            if (s.empty()) continue; // a comment does not end the header
            started = true;

            const auto colon = s.find (':');
            if (colon == std::string_view::npos)
            {
                error (line, "expected 'key: value' in the header, found " + quoted (s) + "; a blank line must end the header");
                continue;
            }
            const auto key = text::trim (s.substr (0, colon));
            if (std::find (std::begin (keys), std::end (keys), key) == std::end (keys))
                error (line, "unknown header key " + quoted (key) + "; known keys are format, name, type, bpm, meter, bars, tuning, root");
            else if (! values.emplace (key, Value { line, text::trim (s.substr (colon + 1)) }).second)
                error (line, quoted (key) + " is given twice, first on line " + std::to_string (values[key].line));
        }

        for (const auto key : keys)
            if (values.find (key) == values.end())
                error (0, "the header has no " + quoted (key));

        const auto with = [&] (std::string_view key, auto&& use)
        {
            const auto it = values.find (key);
            if (it != values.end()) use (it->second);
        };

        with ("format", [&] (Value v) { if (v.text != "1") error (v.line, "format " + quoted (v.text) + " is not supported; this version reads format 1"); });
        with ("name", [&] (Value v) { if (v.text.empty()) error (v.line, "the name is empty"); riff_.name = v.text; });
        with ("type", [&] (Value v)
        {
            if (v.text != "riff" && v.text != "bass" && v.text != "solo")
                error (v.line, "type must be riff, bass or solo, not " + quoted (v.text));
            riff_.type = v.text;
        });
        with ("bpm", [&] (Value v)
        {
            const auto n = text::number (v.text);
            if (! n || *n < 20 || *n > 400) error (v.line, "bpm must be a number from 20 to 400, not " + quoted (v.text));
            else riff_.bpm = *n;
        });
        with ("meter", [&] (Value v)
        {
            const auto slash = v.text.find ('/');
            const auto top = text::integer (v.text.substr (0, slash));
            const auto bottom = slash == std::string_view::npos ? std::nullopt : text::integer (v.text.substr (slash + 1));
            if (! top || ! bottom || *top < 1 || *top > 32 || (*bottom != 2 && *bottom != 4 && *bottom != 8 && *bottom != 16))
                error (v.line, "meter must look like 4/4 or 7/8, not " + quoted (v.text));
            else { riff_.beatsPerBar = *top; riff_.beatUnit = *bottom; }
        });
        with ("bars", [&] (Value v)
        {
            const auto n = text::integer (v.text);
            if (! n || *n < 1 || *n > 256) error (v.line, "bars must be a whole number from 1 to 256, not " + quoted (v.text));
            else riff_.bars = *n;
        });
        with ("root", [&] (Value v)
        {
            const auto n = text::note (v.text);
            if (! n) error (v.line, "root must be a note such as C#1, not " + quoted (v.text));
            else riff_.root = *n;
        });
        with ("tuning", [&] (Value v) { readTuning (v); });
    }

    void readTuning (Value v)
    {
        const bool bass = riff_.type == "bass";
        if (v.text == "standard") { riff_.tuning = bass ? Tuning::bassStandard() : Tuning::guitarStandard(); return; }
        if (v.text == "drop" && ! bass) { riff_.tuning = Tuning::guitarDrop(); return; }

        const auto names = text::words (v.text);
        const std::string help = bass ? "standard, or the notes of every string from low to high, such as B0 E1 A1 D2 G2"
                                      : "standard, drop, or the notes of every string from low to high, such as C#1 F#1 B1 E2 A2 D3 G3 B3 E4";
        if (names.size() < 4 || names.size() > kMaxStrings)
        {
            error (v.line, "tuning must be " + help + "; found " + quoted (v.text));
            return;
        }
        for (const auto name : names)
        {
            const auto n = text::note (name);
            if (! n) { error (v.line, quoted (name) + " is not a note; tuning must be " + help); return; }
            const auto s = static_cast<std::size_t> (riff_.tuning.strings++);
            riff_.tuning.midi[s] = *n;
            if (s > 0 && *n <= riff_.tuning.midi[s - 1])
            {
                error (v.line, "tuning must go from the lowest string to the highest, but " + quoted (name) + " is not above the one before it");
                return;
            }
        }
    }

    void readEvent()
    {
        const int line = static_cast<int> (at_) + 1;
        const auto w = text::words (text::withoutComment (lines_[at_]));
        if (w.empty()) return;
        if (w.size() > 1 && w[1] == "kill") { readKill (line, w); return; }
        if (w.size() < 7 || w.size() > kColumns)
        {
            error (line, "expected 7 or 8 columns (bar.beat.tick string fret stroke palm length accent [articulation]), and what the finger does after them, found " + std::to_string (w.size()));
            return;
        }

        const auto before = errors_.size();
        RiffEvent e;
        e.line = line;

        e.start = position (line, w[0]);

        const auto string = text::integer (w[1]);
        if (! string || *string < 1 || *string > riff_.tuning.strings)
            error (line, "string must be 1 (highest) to " + std::to_string (riff_.tuning.strings) + " (lowest), not " + quoted (w[1]));
        else
            e.string = riff_.tuning.strings - *string;

        const auto fret = text::integer (w[2]);
        if (! fret || *fret > kMaxFret) error (line, "fret must be 0 to 24, not " + quoted (w[2]));
        else e.fret = *fret;

        if (w[3] != "d" && w[3] != "u") error (line, "stroke must be d (down) or u (up), not " + quoted (w[3]));
        e.up = w[3] == "u";

        const auto unit = [&] (std::string_view s, const char* what)
        {
            const auto n = text::number (s);
            if (! n || *n < 0 || *n > 1) { error (line, std::string (what) + " must be 0 to 1, not " + quoted (s)); return 0.0f; }
            return static_cast<float> (*n);
        };
        e.palm = unit (w[4], "palm");
        e.accent = unit (w[6], "accent");

        const auto length = text::number (w[5]);
        if (! length || *length <= 0) error (line, "length must be a number of beats above 0, not " + quoted (w[5]));
        else e.length = *length;

        e.art = e.palm > 0 ? Articulation::PalmMute : Articulation::Open;
        for (std::size_t i = 7; i < w.size(); ++i)
            readFinger (line, w[i], i == 7, e);
        if (errors_.size() == before && e.bendCents == 0 && (e.over > 0 || e.back > 0 || e.wait > 0))
            error (line, "over=, wait= and back= belong to a bend, such as bend=200 over=0.5 back=2");
        if (errors_.size() == before && e.back > 0 && (e.back < e.over + e.wait || e.back >= e.length))
            error (line, "a bend goes back after it has arrived and before the note ends");

        const double end = riff_.bars * riff_.beatsPerBar;
        if (errors_.size() == before && e.start + e.length > end + 1e-6)
            error (line, "the note runs past the end of the riff");
        if (errors_.size() == before)
            riff_.events.push_back (e);
    }

    /** bar.beat.tick, in beats from the riff's first. */
    double position (int line, std::string_view s)
    {
        const auto dot1 = s.find ('.');
        const auto dot2 = dot1 == std::string_view::npos ? dot1 : s.find ('.', dot1 + 1);
        const auto bar = text::integer (s.substr (0, dot1));
        const auto beat = dot2 == std::string_view::npos ? std::nullopt : text::integer (s.substr (dot1 + 1, dot2 - dot1 - 1));
        const auto tick = dot2 == std::string_view::npos ? std::nullopt : text::integer (s.substr (dot2 + 1));
        if (! bar || ! beat || ! tick)
        {
            error (line, "position must be bar.beat.tick such as 1.1.0, not " + quoted (s));
            return 0;
        }
        if (*bar < 1 || *bar > riff_.bars)
            error (line, "bar " + std::to_string (*bar) + " is outside the riff, which has bars 1 to " + std::to_string (riff_.bars));
        if (*beat < 1 || *beat > riff_.beatsPerBar)
            error (line, "beat " + std::to_string (*beat) + " is outside the bar, which has beats 1 to " + std::to_string (riff_.beatsPerBar));
        if (*tick >= kTicks)
            error (line, "tick " + std::to_string (*tick) + " is outside the beat, which has ticks 0 to 959");
        return (*bar - 1) * riff_.beatsPerBar + (*beat - 1) + static_cast<double> (*tick) / kTicks;
    }

    /** bar.beat.tick kill length */
    void readKill (int line, const std::vector<std::string_view>& w)
    {
        const auto before = errors_.size();
        RiffKill k { line, position (line, w[0]), 0 };
        const auto length = w.size() == 3 ? text::number (w[2]) : std::nullopt;
        if (! length || *length <= 0) error (line, "the kill switch needs how long it is down, in beats, such as 1.3.0 kill 0.25");
        else k.length = *length;
        if (riff_.type == "bass") error (line, "only a guitar has a kill switch");
        if (errors_.size() == before && k.start + k.length > riff_.bars * riff_.beatsPerBar + 1e-6) error (line, "the kill switch is held past the end of the riff");
        for (const auto& other : riff_.kills)
            if (errors_.size() == before && k.start < other.start + other.length - 1e-6 && other.start < k.start + k.length - 1e-6)
                error (line, "the kill switch is already down, since line " + std::to_string (other.line));
        if (errors_.size() == before) riff_.kills.push_back (k);
    }

    /** What the finger does beside or after the articulation: bend, over, back, vibrato=<cents> and fall. */
    void readFinger (int line, std::string_view s, bool first, RiffEvent& e)
    {
        const auto part = [&] (std::string_view key, double least, double most, const char* help) -> std::optional<double>
        {
            const auto n = text::number (s.substr (key.size()));
            if (n && *n >= least && *n <= most) return n;
            error (line, std::string (help) + ", not " + quoted (s));
            return {};
        };
        const auto starts = [&] (std::string_view key) { return s.substr (0, key.size()) == key; };
        if (starts ("vibrato="))
        {
            if (const auto n = part ("vibrato=", 5, 200, "a vibrato is 5 to 200 cents wide, such as vibrato=60")) e.shakeCents = static_cast<float> (*n);
            if (e.art == Articulation::Open) e.art = Articulation::Vibrato;
        }
        else if (starts ("over=")) { if (const auto n = part ("over=", 0.01, 64, "over is how long a bend takes in beats, such as over=0.5")) e.over = *n; }
        else if (starts ("wait=")) { if (const auto n = part ("wait=", 0.01, 64, "wait is how long a note stands before its bend starts, in beats, such as wait=0.25")) e.wait = *n; }
        else if (starts ("back=")) { if (const auto n = part ("back=", 0.01, 64, "back is when a bend goes back, in beats after the stroke, such as back=2")) e.back = *n; }
        else if (starts ("fall=")) { if (const auto n = part ("fall=", 20, 1200, "a fall is 20 to 1200 cents, such as fall=300")) e.fallCents = static_cast<float> (*n); }
        else if (first || starts ("bend=") || (s == "vibrato" && e.bendCents != 0 && e.art == Articulation::Open)) readArticulation (line, s, e);
        else error (line, quoted (s) + " cannot follow another articulation; what can is bend=, over=, wait=, back=, vibrato= and fall=");
    }

    void readArticulation (int line, std::string_view s, RiffEvent& e)
    {
        if (s.substr (0, 5) == "bend=")
        {
            const auto cents = text::number (s.substr (5));
            if (! cents || std::abs (*cents) > 400) error (line, "a bend must be -400 to 400 cents, such as bend=200, not " + quoted (s));
            else e.bendCents = static_cast<float> (*cents);
            return;
        }
        std::string known;
        for (const auto& a : artNames)
        {
            if (a.name == s) { e.art = a.art; return; }
            known += std::string (a.name) + ", ";
        }
        error (line, "unknown articulation " + quoted (s) + "; known ones are " + known + "bend=<cents>");
    }

    /** One hand: one note per string, and a stretch it can reach. */
    void checkPlayable()
    {
        std::vector<const RiffEvent*> held (static_cast<std::size_t> (riff_.tuning.strings), nullptr);
        const auto& events = riff_.events;
        for (std::size_t i = 0; i < events.size(); ++i)
        {
            const auto& e = events[i];
            auto& mine = held[static_cast<std::size_t> (e.string)];
            if (mine != nullptr && mine->start == e.start)
                error (e.line, "string " + std::to_string (riff_.tuning.strings - e.string) + " is already struck at this moment on line " + std::to_string (mine->line));
            mine = &e;

            // Judge a chord once, when its last note is in place.
            if (i + 1 < events.size() && events[i + 1].start == e.start)
                continue;
            const RiffEvent *low = nullptr, *high = nullptr;
            for (const auto* h : held)
            {
                if (h == nullptr || h->fret == 0 || h->start + h->length <= e.start + 1e-9) continue;
                if (low == nullptr || h->fret < low->fret) low = h;
                if (high == nullptr || h->fret > high->fret) high = h;
            }
            if (low != nullptr && high->fret - low->fret > kMaxStretch)
                error (e.line, "one hand cannot hold fret " + std::to_string (low->fret) + " (line " + std::to_string (low->line)
                                   + ") and fret " + std::to_string (high->fret) + " (line " + std::to_string (high->line)
                                   + "); the widest stretch is " + std::to_string (kMaxStretch) + " frets");
        }
    }

    std::vector<std::string_view> lines_;
    std::vector<TextError>& errors_;
    std::size_t at_ = 0;
    Riff riff_;
};

} // namespace

std::optional<Riff> parseRiff (std::string_view text, std::vector<TextError>& errors)
{
    return Parser (text, errors).run();
}

std::vector<TimedEvent> scheduleRiff (const Riff& riff, double sampleRate, float pickPosition)
{
    std::vector<TimedEvent> out;
    const double samplesPerBeat = riff.secondsPerBeat() * sampleRate;
    // Without the last digits of the beats: a note that ends where the next one starts has to end on the very same sample.
    const auto toSamples = [&] (double beats) { return static_cast<std::int64_t> (std::llround (std::round (beats * 1e9) / 1e9 * samplesPerBeat)); };

    for (std::size_t i = 0; i < riff.events.size(); ++i)
    {
        const auto& e = riff.events[i];
        TimedEvent t;
        t.event = static_cast<int> (i);
        t.time = toSamples (e.start);
        t.stroke.string = static_cast<std::uint8_t> (e.string);
        t.stroke.fret = static_cast<std::uint8_t> (e.fret);
        t.stroke.velocity = 0.5f + 0.5f * e.accent; // accent 0 is a normal stroke, not a silent one
        t.stroke.art = e.art;
        t.stroke.palm = e.palm;
        t.stroke.up = e.up;
        t.stroke.position = pickPosition;
        t.stroke.bendCents = e.bendCents;
        t.stroke.finger = e.finger (riff.secondsPerBeat());
        out.push_back (t);

        const auto end = toSamples (e.start + e.length);
        const auto next = std::find_if (riff.events.begin() + static_cast<std::ptrdiff_t> (i) + 1, riff.events.end(),
                                        [&] (const auto& other) { return other.string == e.string; });
        if (next != riff.events.end() && toSamples (next->start) <= end)
            continue;

        TimedEvent r;
        r.event = t.event;
        r.time = end;
        r.isRelease = true;
        r.release.string = t.stroke.string;
        out.push_back (r);
    }

    std::stable_sort (out.begin(), out.end(), [] (const auto& a, const auto& b)
    {
        return a.time != b.time ? a.time < b.time : a.isRelease && ! b.isRelease;
    });
    return out;
}

std::vector<TimedKill> scheduleKills (const Riff& riff, double sampleRate)
{
    std::vector<TimedKill> out;
    const auto toSamples = [&] (double beats) { return static_cast<std::int64_t> (std::llround (std::round (beats * 1e9) / 1e9 * riff.secondsPerBeat() * sampleRate)); };
    for (const auto& k : riff.kills)
    {
        const auto down = toSamples (k.start), up = toSamples (k.start + k.length);
        if (! out.empty() && out.back().time >= down) out.pop_back(); // it stays down
        else out.push_back ({ down, true });
        out.push_back ({ up, false });
    }
    return out;
}

} // namespace tkt
