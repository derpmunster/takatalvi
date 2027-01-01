#include <tkt/RiffPlayer.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <span>
#include <vector>

namespace tkt {

static constexpr int kKeys = 128;

//============================================================================== the program
/** A riff and its bass line as one list of strokes and releases, timed in quarter notes, with the fret of every
    stroke worked out for every key. */
class RiffPlayer::Program
{
public:
    struct Event
    {
        double at = 0;          ///< quarter notes from the riff's first beat
        bool isRelease = false, isBass = false;
        enum : std::uint8_t { Plays, Kills, Revives } kind = Plays; ///< the last two move the kill switch and have no string
        float accent = 0;
        Stroke stroke;          ///< its string counts for a release too
    };

    std::vector<Event> events;  ///< by time, at the same time releases first, then in the riff's order
    std::vector<std::uint8_t> frets; ///< of every event, key after key
    double length = 0;          ///< quarter notes
    double beatsPerQuarter = 1; ///< of the riff's metre
    std::uint64_t id = 0;       ///< another program may come to lie at the same address

    int fret (int key, std::size_t event) const noexcept { return frets[static_cast<std::size_t> (key) * events.size() + event]; }
};

namespace {

/** One note of a part, on the string that will play it. */
struct Note
{
    double start = 0, end = 0;  ///< quarter notes
    int string = 0;
    int fret = 0;               ///< at the riff's own root; may lie off the board if the instrument is tuned otherwise
    bool open = false;          ///< an open string in the riff, which any hand position can hold
    const RiffEvent* event = nullptr;
};

/** Which string of the instrument plays the riff's lowest one. Not 0 only if the two have different numbers of strings. */
int stringOffset (const Tuning& riff, const Tuning& instrument)
{
    if (riff.strings == instrument.strings) return 0;
    int best = 0;
    double least = 1e9;
    for (int offset = -riff.strings + 1; offset < instrument.strings; ++offset)
    {
        double apart = 0;
        for (int s = 0; s < riff.strings; ++s)
        {
            const int on = s + offset;
            apart += on < 0 || on >= instrument.strings ? 100 : std::abs (riff.midi[static_cast<std::size_t> (s)] - instrument.midi[static_cast<std::size_t> (on)]);
        }
        if (apart < least) { least = apart; best = offset; }
    }
    return best;
}

/** Without the last digits: a note that ends where another starts has to end at the very same number, or the order of the two
    hangs on a rounding error. */
double moment (double quarter) noexcept { return std::round (quarter * 1e9) / 1e9; }

/** The part's notes in the riff's order, played as often as it takes to fill `length` quarter notes. */
std::vector<Note> notesOf (const Riff& riff, const Tuning& instrument, double length)
{
    std::vector<Note> notes;
    const double quarters = 4.0 / riff.beatUnit, round = riff.bars * riff.beatsPerBar * quarters;
    const int offset = stringOffset (riff.tuning, instrument);
    for (int i = 0; round > 0 && i * round < length - 1e-9; ++i)
        for (const auto& e : riff.events)
        {
            Note n;
            n.start = moment (i * round + e.start * quarters);
            n.end = moment (std::min (n.start + e.length * quarters, length));
            n.string = e.string + offset;
            if (n.start >= length - 1e-9 || n.string < 0 || n.string >= instrument.strings) continue;
            n.fret = e.fret + riff.tuning.midi[static_cast<std::size_t> (e.string)] - instrument.midi[static_cast<std::size_t> (n.string)];
            n.open = e.fret == 0;
            n.event = &e;
            notes.push_back (n);
        }
    return notes;
}

bool onBoard (int fret) noexcept { return fret >= 0 && fret <= kMaxFret; }

/** The octave nearest `wanted` in which the fewest of these notes lie off the board; the lower one of two. An open
    string that falls off counts little: it can go to another octave by itself without tearing a chord apart. */
int octaveFor (std::span<const Note> notes, int shift, int wanted)
{
    int best = wanted;
    double least = 1e18;
    for (int away = 0; away <= 12; ++away)
        for (const int octave : { wanted - away, wanted + away })
        {
            double off = 0;
            for (const auto& n : notes)
                if (! onBoard (n.fret + shift + 12 * octave)) off += n.open ? 0.001 : 1;
            if (off < least) { least = off; best = octave; }
        }
    return best;
}

/** Moves every note by `shift` frets, and by octaves where the board ends: the whole riff together if it fits,
    or else those notes together that sound together. Gives the octave of the riff. */
int transpose (const std::vector<Note>& notes, int shift, int wantedOctave, std::vector<int>& frets)
{
    const int octave = octaveFor (notes, shift, wantedOctave);
    frets.assign (notes.size(), 0);
    for (std::size_t from = 0; from < notes.size();)
    {
        double end = notes[from].end;
        std::size_t to = from + 1;
        for (; to < notes.size() && notes[to].start < end - 1e-9; ++to)
            end = std::max (end, notes[to].end);
        const int here = octaveFor (std::span (notes).subspan (from, to - from), shift, octave);
        for (std::size_t i = from; i < to; ++i)
        {
            int fret = notes[i].fret + shift + 12 * here;
            while (fret < 0) fret += 12;
            while (fret > kMaxFret) fret -= 12;
            frets[i] = fret;
        }
        from = to;
    }

    // An open string can sound with any hand position. Fretted now, it may be out of the hand's reach: then it
    // goes to the octave that the hand can hold.
    double longest = 0;
    for (const auto& n : notes) longest = std::max (longest, n.end - n.start);
    for (std::size_t i = 0; i < notes.size(); ++i)
    {
        if (! notes[i].open || frets[i] == 0) continue;
        int low = kMaxFret + 1, high = 0;
        auto j = i;
        while (j > 0 && notes[j - 1].start > notes[i].start - longest) --j;
        for (; j < notes.size() && notes[j].start < notes[i].end - 1e-9; ++j)
        {
            if (notes[j].open || frets[j] == 0 || notes[j].string == notes[i].string) continue;
            if (notes[j].end <= notes[i].start + 1e-9) continue;
            low = std::min (low, frets[j]);
            high = std::max (high, frets[j]);
        }
        const auto held = [&] (int fret) { return fret > 0 && fret <= kMaxFret && high - fret <= kMaxStretch && fret - low <= kMaxStretch; };
        if (high == 0 || held (frets[i])) continue;
        for (const int other : { frets[i] + 12, frets[i] - 12 })
            if (held (other)) { frets[i] = other; break; }
    }
    return octave;
}

} // namespace

void RiffPlayer::ProgramDeleter::operator() (const Program* p) const noexcept { delete p; }

RiffPlayer::ProgramPtr RiffPlayer::compile (const Riff& guitar, const Riff* bass, const Tuning& guitarTuning, const Tuning& bassTuning)
{
    static std::atomic<std::uint64_t> count { 0 };
    auto owned = std::make_unique<Program>();
    auto& p = *owned;
    p.id = ++count;
    p.beatsPerQuarter = guitar.beatUnit / 4.0;
    p.length = guitar.bars * guitar.beatsPerBar / p.beatsPerQuarter;

    struct Made { Program::Event event; std::size_t note = 0; };
    std::vector<Made> made;
    const std::vector<Note> parts[] = { notesOf (guitar, guitarTuning, p.length), bass != nullptr ? notesOf (*bass, bassTuning, p.length) : std::vector<Note>() };
    for (const bool isBass : { false, true })
    {
        const auto& notes = parts[isBass ? 1 : 0];
        for (std::size_t i = 0; i < notes.size(); ++i)
        {
            const auto& n = notes[i];
            const auto& e = *n.event;
            Made m;
            m.note = i;
            m.event.at = n.start;
            m.event.isBass = isBass;
            m.event.accent = e.accent;
            m.event.stroke.string = static_cast<std::uint8_t> (n.string);
            m.event.stroke.art = e.art;
            m.event.stroke.palm = e.palm;
            m.event.stroke.up = e.up;
            m.event.stroke.bendCents = e.bendCents;
            m.event.stroke.finger = e.finger (1 / p.beatsPerQuarter); // in quarter notes until it is played
            made.push_back (m);

            // A note that runs into the next one on its string gets no release: the new stroke takes the string
            // over. After the last one comes the first one of the next time round.
            const auto same = [&] (const Note& other) { return other.string == n.string; };
            const auto next = std::find_if (notes.begin() + static_cast<std::ptrdiff_t> (i) + 1, notes.end(), same);
            const double taken = next != notes.end() ? next->start : p.length + std::find_if (notes.begin(), notes.end(), same)->start;
            if (taken <= n.end + 1e-9) continue;
            m.event.at = n.end;
            m.event.isRelease = true;
            made.push_back (m);
        }
    }
    for (const auto& k : guitar.kills)
        for (const bool down : { true, false })
        {
            Made m;
            m.event.at = moment (std::min ((k.start + (down ? 0 : k.length)) / p.beatsPerQuarter, p.length));
            m.event.isRelease = ! down; // at one moment it comes up before it goes down again
            m.event.kind = down ? Program::Event::Kills : Program::Event::Revives;
            if (! down && m.event.at >= p.length && guitar.kills.front().start <= 0) continue; // it goes on into the next round
            made.push_back (m);
        }
    std::stable_sort (made.begin(), made.end(), [] (const Made& a, const Made& b)
    {
        return a.event.at != b.event.at ? a.event.at < b.event.at : a.event.isRelease && ! b.event.isRelease;
    });
    for (const auto& m : made) p.events.push_back (m.event);

    p.frets.reserve (kKeys * made.size());
    std::vector<int> frets[2];
    for (int key = 0; key < kKeys; ++key)
    {
        // The bass goes with the guitar, in the same octave if its own board allows.
        const int octave = transpose (parts[0], key - guitar.root, 0, frets[0]);
        transpose (parts[1], key - guitar.root, octave, frets[1]);
        for (const auto& m : made)
            p.frets.push_back (m.event.kind != Program::Event::Plays ? std::uint8_t { 0 } : static_cast<std::uint8_t> (frets[m.event.isBass ? 1 : 0][m.note]));
    }
    return ProgramPtr (owned.release());
}

//============================================================================== the player
/** Time is a clock in quarter notes: the song's while it plays, and one of its own, which goes on from there at the
    song's tempo, while it does not. The riff's first beat has a place on that clock, and every event of a block is
    worked out from it, never from the event before. So nothing adds up, and blocks may be cut anywhere. */
struct RiffPlayer::State
{
    struct Key { int note = 0; float velocity = 1; };
    struct KeyEvent { int offset = 0; enum { Down, Up, AllUp } what = Down; Key key; };
    static constexpr int kQueue = 512, kKept = 192; // room that only keys going up may use, so that none hangs
    static constexpr double kSlack = 0.001;         // samples: a time right between two samples always goes the same way

    double rate = 48000;
    const Program* program = nullptr;
    std::uint64_t programId = 0;
    bool changed = false;

    std::array<KeyEvent, kQueue> queue;
    int queued = 0;
    std::array<Key, kKeys> held;                    ///< the last one counts
    int holds = 0;

    bool running = false;
    Key key;                                        ///< the one that plays
    double anchor = 0;                              ///< where on the clock the riff began
    double origin = 0;                              ///< and where this time round began
    std::size_t next = 0;                           ///< the event to come
    std::uint32_t sounding[2] {};                   ///< strings of the guitar and of the bass, a bit each
    bool killed = false;                            ///< it holds the kill switch down

    double bpm = 120, step = 0;                     ///< and quarter notes a sample
    double clock = 0;                               ///< at the first sample of this block
    double expected = 0;                            ///< where the clock should be at the first sample of the next
    double free = 0;                                ///< the clock without the song counts samples from here,
    std::int64_t count = 0;                         ///< so many by now
    bool withSong = false;
    int lastBlock = 0;

    int now = 0;                                    ///< the sample of this block that has been reached
    float place = 0.2f;
    PerformanceSink* sinks[2] {};

    std::atomic<bool> playing { false };            // the window reads these two from its own thread
    std::atomic<double> position { -1 };

    bool canPlay() const noexcept { return program != nullptr && ! program->events.empty() && program->length > 0; }

    void ask (KeyEvent e) noexcept
    {
        const bool up = e.what != KeyEvent::Down;
        if (queued >= (up ? kQueue : kQueue - kKept))
        {
            if (! up) return;
            e.what = KeyEvent::AllUp; // more than anyone can play: let go of everything at the end rather than lose one
            e.offset = std::max (e.offset, at (--queued).offset);
        }
        e.offset = std::max (0, e.offset);
        int i = queued++;
        for (; i > 0 && at (i - 1).offset > e.offset; --i) at (i) = at (i - 1);
        at (i) = e;
    }
    KeyEvent& at (int i) noexcept { return queue[static_cast<std::size_t> (i)]; }

    void letGo (int offset) noexcept
    {
        for (int part = 0; part < 2; ++part)
        {
            for (int s = 0; s < kMaxStrings; ++s)
                if (sounding[part] & (1u << s)) sinks[part]->release ({ offset, static_cast<std::uint8_t> (s) });
            sounding[part] = 0;
        }
        kill (offset, false);
    }

    void kill (int offset, bool down) noexcept
    {
        if (down == killed) return;
        killed = down;
        sinks[0]->kill ({ offset, down });
    }

    void start (int offset, Key k) noexcept
    {
        key = k;
        running = canPlay();
        anchor = origin = clock + offset * step;
        next = 0;
    }

    void handle (const KeyEvent& e) noexcept
    {
        if (e.what == KeyEvent::AllUp) holds = 0;
        else
        {
            const auto end = held.begin() + holds;
            holds = static_cast<int> (std::remove_if (held.begin(), end, [&] (const Key& k) { return k.note == e.key.note; }) - held.begin());
        }

        if (e.what == KeyEvent::Down)
        {
            held[static_cast<std::size_t> (holds++)] = e.key;
            const bool again = running;
            if (again) letGo (e.offset);
            start (e.offset + (again ? 1 : 0), e.key);
        }
        else if (running && holds == 0)
        {
            letGo (e.offset);
            running = false;
        }
        else if (running && held[static_cast<std::size_t> (holds - 1)].note != key.note)
        {
            // An older key is still held. The riff keeps its place and goes on there.
            letGo (e.offset);
            key = held[static_cast<std::size_t> (holds - 1)];
        }
    }

    /** Everything that falls before sample `end`. What should have come already comes at once. */
    void playUntil (int end) noexcept
    {
        while (running)
        {
            if (next == program->events.size())
            {
                next = 0;
                origin += program->length;
            }
            const auto& e = program->events[next];
            const double due = std::floor ((origin + e.at - clock) / step + 0.5 + kSlack);
            if (due >= end) break;
            now = std::max (now, static_cast<int> (std::max (due, 0.0)));

            if (e.kind != Program::Event::Plays)
            {
                kill (now, e.kind == Program::Event::Kills);
                ++next;
                continue;
            }
            const int part = e.isBass ? 1 : 0;
            const auto bit = 1u << e.stroke.string;
            if (! e.isRelease)
            {
                auto s = e.stroke;
                s.sampleOffset = now;
                s.fret = static_cast<std::uint8_t> (program->fret (key.note, next));
                s.velocity = 0.5f + 0.5f * e.accent * (1.0f - 0.3f * (1.0f - key.velocity));
                s.position = place;
                s.finger.bendSeconds *= static_cast<float> (60 / bpm);
                s.finger.backSeconds *= static_cast<float> (60 / bpm);
                s.finger.waitSeconds *= static_cast<float> (60 / bpm);
                sounding[part] |= bit;
                sinks[part]->stroke (s);
            }
            else if (sounding[part] & bit)
            {
                sounding[part] &= ~bit;
                sinks[part]->release ({ now, e.stroke.string });
            }
            ++next;
        }
        now = std::max (now, end);
    }

    /** Sets the clock for a block, and finds the riff's place again if the song has jumped. */
    void tell (double tempo, double beat, bool songPlays) noexcept
    {
        if (tempo >= 1 && tempo <= 10000) // never true for what is not a number
        {
            if (tempo != bpm) { free = expected; count = 0; }
            bpm = tempo;
        }
        const double before = step;
        step = bpm / (60 * rate);

        if (! songPlays || ! std::isfinite (beat))
        {
            if (withSong) { free = expected; count = 0; }
            withSong = false;
            clock = free + static_cast<double> (count) * step;
            return;
        }

        const double moved = beat - expected;
        const bool was = withSong;
        withSong = true;
        clock = beat;
        if (! running) return;
        if (! was) // the song starts: the riff goes on where it is, and is counted in the song's beats from now on
        {
            anchor += moved;
            origin += moved;
            return;
        }

        // A loop as long as the riff, or several times as long, does not disturb it. A tempo that changed within the
        // last block, or a host that counts coarsely, moves the clock a little: the riff follows, and nothing is
        // struck again. Anything else is a jump.
        const double length = program->length, rounds = std::round (moved / length) * length;
        const double little = std::min (std::max (0.05, lastBlock * std::max (before, step)), length / 4);
        if (std::abs (moved - rounds) <= little) { origin += rounds; return; }

        letGo (0);
        origin = anchor + std::floor ((clock - anchor) / length + 1e-9) * length;
        const double reached = clock - origin - (0.5 + kSlack) * step;
        next = static_cast<std::size_t> (std::partition_point (program->events.begin(), program->events.end(), [&] (const auto& e) { return e.at < reached; }) - program->events.begin());
    }
};

RiffPlayer::RiffPlayer() : state_ (std::make_unique<State>()) {}
RiffPlayer::~RiffPlayer() = default;

void RiffPlayer::prepare (double sampleRate) noexcept
{
    state_->rate = sampleRate;
    reset();
}

void RiffPlayer::reset() noexcept
{
    auto& s = *state_;
    s.queued = s.holds = 0;
    s.running = s.changed = s.withSong = s.killed = false;
    s.sounding[0] = s.sounding[1] = 0;
    s.expected = s.free = 0;
    s.count = 0;
    s.lastBlock = 0;
    s.playing = false;
    s.position = -1;
}

void RiffPlayer::use (const Program* p) noexcept
{
    auto& s = *state_;
    const auto id = p != nullptr ? p->id : 0;
    if (p == s.program && id == s.programId) return;
    s.program = p;
    s.programId = id;
    s.running = false; // nothing of the last one is read again
    s.changed = true;
}

void RiffPlayer::keyDown (int offset, int note, float velocity) noexcept
{
    if (note >= 0 && note < kKeys)
        state_->ask ({ offset, State::KeyEvent::Down, { note, std::isfinite (velocity) ? std::clamp (velocity, 0.0f, 1.0f) : 1.0f } });
}

void RiffPlayer::keyUp (int offset, int note) noexcept { state_->ask ({ offset, State::KeyEvent::Up, { note, 0 } }); }
void RiffPlayer::allKeysUp (int offset) noexcept { state_->ask ({ offset, State::KeyEvent::AllUp, {} }); }
bool RiffPlayer::isPlaying() const noexcept { return state_->playing.load (std::memory_order_relaxed); }
double RiffPlayer::position() const noexcept { return state_->position.load (std::memory_order_relaxed); }

void RiffPlayer::process (int n, double bpm, double beat, bool playing, float pickPosition, PerformanceSink& guitar, PerformanceSink& bass) noexcept
{
    if (n <= 0) return;
    auto& s = *state_;
    s.sinks[0] = &guitar;
    s.sinks[1] = &bass;
    s.place = pickPosition;
    s.now = 0;
    s.tell (bpm, beat, playing);

    if (s.changed)
    {
        s.changed = false;
        s.letGo (0);
        if (s.holds > 0) s.start (0, s.held[static_cast<std::size_t> (s.holds - 1)]);
    }

    int done = 0;
    for (; done < s.queued && s.at (done).offset < n; ++done)
    {
        s.playUntil (s.at (done).offset);
        s.handle (s.at (done));
    }
    s.playUntil (n);

    s.queued -= done; // what lies beyond this block waits
    for (int i = 0; i < s.queued; ++i)
    {
        s.at (i) = s.at (i + done);
        s.at (i).offset -= n;
    }

    s.count += n;
    s.lastBlock = n;
    s.expected = s.withSong ? s.clock + n * s.step : s.free + static_cast<double> (s.count) * s.step;

    double place = -1;
    if (s.running)
    {
        place = std::max (0.0, s.expected - s.origin);
        if (place >= s.program->length) place -= s.program->length;
        place *= s.program->beatsPerQuarter;
    }
    s.position.store (place, std::memory_order_relaxed);
    s.playing.store (s.running, std::memory_order_relaxed);
}

} // namespace tkt
