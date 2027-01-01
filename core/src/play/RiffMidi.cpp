#include <tkt/Hand.h>
#include <tkt/RiffMidi.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <string>
#include <string_view>
#include <vector>

namespace tkt {

namespace {

/** How long before a note its wheels and articulation key come. A host may play events of one moment in any order, and
    some count only 96 ticks to a quarter note: this is two of theirs. */
constexpr int kLead = 20;
constexpr int kRest = 8192;
constexpr float kWheelCents = 200;

/** What Hand reads from a key's velocity while the palm knob is at its default, and the way back. */
float palmOf (float velocity) noexcept { return std::clamp ((0.85f - velocity) / 0.45f, 0.0f, 1.0f); }
int velocityFor (float palm) noexcept { return static_cast<int> (std::ceil (127 * (0.85f - 0.45f * palm) - 0.001f)); }
int inSteps (float amount) noexcept { return std::clamp (static_cast<int> (std::lround (amount * 127)), 0, 127); }

struct Note
{
    int string, start, end, key, velocity;
    Articulation art;
    float palm, bend;
};
bool isPlain (const Note& n) noexcept { return n.art == Articulation::Open; }

bool legato (Articulation a) noexcept { return a == Articulation::HammerOn || a == Articulation::PullOff || a == Articulation::Slide; }
int places (const Tuning& t, int key) noexcept
{
    return static_cast<int> (std::count_if (t.midi.begin(), t.midi.begin() + t.strings, [key] (int open) { return key >= open && key <= open + kMaxFret; }));
}

/** How much higher than the open string it sounds when a finger touches it at a fret, in semitones: the nearest of the
    first eight partials, the stronger one if two are alike. */
int harmonicAt (int fret)
{
    int partial = 2;
    double best = 1000;
    for (int n = 2; n <= 8 && fret > 0; ++n)
        for (int m = 1; m < n; ++m)
            if (const double away = std::abs (fret + 12 * std::log2 (1 - static_cast<double> (m) / n)) + 0.08 * n; std::gcd (m, n) == 1 && away < best)
            {
                best = away;
                partial = n;
            }
    return static_cast<int> (std::lround (12 * std::log2 (static_cast<double> (partial))));
}

/** A note as it goes out by itself. */
Note noteOf (const Riff& riff, const RiffEvent& e)
{
    const double ticks = kMidiTicks * 4.0 / riff.beatUnit;
    const int open = riff.tuning.midi[static_cast<std::size_t> (e.string)];
    Note n { e.string, static_cast<int> (std::lround (e.start * ticks)), static_cast<int> (std::lround ((e.start + e.length) * ticks)), open + e.fret,
             std::clamp (inSteps (e.accent), 1, 127), e.art, std::clamp (e.palm, 0.0f, 1.0f), e.bendCents };
    if (n.art == Articulation::PalmMute) n.art = Articulation::Open; // the palm says it
    if (n.art == Articulation::NaturalHarmonic && places (riff.tuning, n.key) > 1)
    {
        n.art = Articulation::Open;
        n.palm = 0;
        n.key = open + harmonicAt (e.fret);
        while (places (riff.tuning, n.key) == 0) n.key -= 12;
    }
    return n;
}

/** Bends by whole semitones beyond what the wheel is to say: it starts higher then, and ends where it should. */
void bendBy (const Riff& riff, Note& n, float wheel)
{
    const int key = n.key + static_cast<int> (std::lround ((n.bend - wheel) / 100));
    if (places (riff.tuning, key) > 0) n.key = key;
    n.bend = wheel;
}

/** The next note after `n` begins of which this is true. */
template <typename Is>
auto after (const std::vector<Note>& notes, std::vector<Note>::const_iterator n, Is is)
{
    return std::find_if (n, notes.end(), [&] (const Note& o) { return o.start > n->start && is (o); });
}

/** The riff's notes as keys. On their strings no two overlap, and here no two of the same key may either. */
std::vector<Note> notesOf (const Riff& riff, bool roll)
{
    std::vector<Note> notes;
    for (const auto& e : riff.events) notes.push_back (noteOf (riff, e));

    // There is one pitch wheel and one articulation key for all that is struck at once, and for a bass there is neither.
    const float reach = riff.type == "bass" || roll ? 0 : kWheelCents;
    for (auto from = notes.begin(); from != notes.end();)
    {
        const auto to = std::find_if (from, notes.end(), [&] (const Note& o) { return o.start != from->start; });
        const bool together = std::all_of (from, to, [&] (const Note& o) { return ! (o.bend < from->bend || o.bend > from->bend); });
        const bool alike = std::all_of (from, to, [&] (const Note& o) { return o.art == from->art; });
        const float wheel = together ? std::clamp (from->bend, -reach, reach) : 0;
        for (; from != to; ++from)
        {
            bendBy (riff, *from, wheel);
            if (! alike && ! roll) from->art = Articulation::Open;
        }
    }

    std::vector<Note> out;
    for (auto n = notes.cbegin(); n != notes.cend(); ++n)
    {
        if (std::any_of (notes.cbegin(), n, [&] (const Note& o) { return o.start == n->start && o.key == n->key; })) continue;
        auto made = *n;
        if (const auto next = after (notes, n, [&] (const Note& o) { return o.string == n->string; }); next != notes.end() && next->start <= n->end)
        {
            // A string is slid or hammered on only while it rings, so its key has to be down still. But Hand takes any
            // other string rather than one that is held, so that is of use only if there is no other, or if the note
            // itself says how it is played.
            const bool rings = legato (next->art) && (roll || places (riff.tuning, next->key) == 1);
            made.end = next->start + (rings ? kLead : 0);
        }
        if (const auto again = after (notes, n, [&] (const Note& o) { return o.key == n->key; }); again != notes.end())
            made.end = std::min (made.end, again->start);
        if (made.end > made.start) out.push_back (made);
    }
    return out;
}

/** What a File needs beyond the notes that are struck at once: how far the mod wheel is up, and if the key for open
    notes is held. It may raise their velocities.

    The palm is never looser than the wheel, nor than the velocity says. So the wheel goes no further up than the loosest
    of them allows, and a note that is struck too softly for its palm is struck as hard as it takes. */
struct Press { int wheel = 0; bool open = false; };
Press pressFor (std::vector<Note>::iterator from, std::vector<Note>::iterator to)
{
    float loosest = 1, press = 0;
    for (auto n = from; n != to; ++n) loosest = std::min (loosest, n->palm);
    if (std::all_of (from, to, [] (const Note& n) { return n.palm <= 0; }))
        return { 0, std::any_of (from, to, [] (const Note& n) { return palmOf (static_cast<float> (n.velocity) / 127) > 0; }) };
    for (auto n = from; n != to; ++n)
    {
        n->velocity = std::max (n->velocity, velocityFor (n->palm));
        const float base = palmOf (static_cast<float> (n->velocity) / 127);
        if (base < 1) press = std::max (press, (n->palm - base) / (1 - base));
    }
    const int wheel = inSteps (std::min (press, loosest));
    const float share = static_cast<float> (wheel) / 127;
    for (auto n = from; n != to && share < 1; ++n)
    {
        const float wanted = std::clamp ((n->palm - share) / (1 - share), 0.0f, 1.0f);
        if (palmOf (static_cast<float> (n->velocity) / 127) > wanted + 0.01f) // more than one step of a velocity
            n->velocity = std::max (n->velocity, static_cast<int> (std::lround (127 * (0.85f - 0.45f * wanted))));
    }
    return { wheel, false };
}

/** NoteTouch::palm for a palm on a key that is struck with this velocity. */
float touchFor (const Note& n) noexcept
{
    const float base = palmOf (static_cast<float> (n.velocity) / 127);
    return n.palm < base ? n.palm / base - 1 : base < 1 ? (n.palm - base) / (1 - base) : 0;
}

} // namespace

RiffMidi riffToMidi (const Riff& riff, RiffCarrier carrier)
{
    using What = MidiEvent::What;
    RiffMidi midi;
    midi.name = riff.name;
    midi.bpm = riff.bpm;
    midi.beatsPerBar = riff.beatsPerBar;
    midi.beatUnit = riff.beatUnit;
    midi.length = riff.bars * riff.beatsPerBar * kMidiTicks * 4 / riff.beatUnit;

    const bool roll = carrier == RiffCarrier::Roll;
    auto notes = notesOf (riff, roll);
    auto& events = midi.events;
    if (riff.type == "bass")
        for (const auto& n : notes)
            events.push_back ({ What::NoteOn, n.start, n.key, 64 + n.velocity / 2 });

    const bool guitar = riff.type != "bass", bends = guitar && ! roll && std::any_of (notes.begin(), notes.end(), [] (const Note& n) { return n.bend < 0 || n.bend > 0; });
    int palmWheel = -1, pitchWheel = -1, held = -1; // nobody knows where a host's wheels stand at the start
    int before = -1;
    for (auto from = notes.begin(); guitar && from != notes.end();)
    {
        const int start = from->start, early = std::max (before + 1, start - kLead);
        const auto to = std::find_if (from, notes.end(), [&] (const Note& o) { return o.start != start; });
        const bool plain = isPlain (*from);
        const auto press = plain && carrier == RiffCarrier::File ? pressFor (from, to) : Press();
        const int key = roll ? -1 : ! plain ? Hand::kFirstSwitch + static_cast<int> (from->art) : press.open ? Hand::kFirstSwitch : -1;

        if (! roll && press.wheel != palmWheel) events.push_back ({ What::ModWheel, early, 0, palmWheel = press.wheel });
        if (const int w = std::clamp (static_cast<int> (std::lround (kRest + kRest * from->bend / kWheelCents)), 0, 2 * kRest - 1); bends && w != pitchWheel)
            events.push_back ({ What::PitchWheel, early, 0, pitchWheel = w });
        if (key != held)
        {
            if (held >= 0) events.push_back ({ What::NoteOff, early, held });
            if (key >= 0) events.push_back ({ What::NoteOn, early, key, 100 });
            held = key;
        }
        for (; from != to; ++from)
            events.push_back ({ What::NoteOn, start, from->key, from->velocity, isPlain (*from) && carrier != RiffCarrier::File ? touchFor (*from) : 0, roll ? static_cast<int> (from->art) : 0 });
        before = start;
    }

    // Everything back to rest, for whoever plays next.
    const int last = before + kLead < midi.length ? before + kLead : midi.length;
    if (held >= 0) events.push_back ({ What::NoteOff, last, held });
    if (palmWheel > 0) events.push_back ({ What::ModWheel, last, 0, 0 });
    if (bends && pitchWheel != kRest) events.push_back ({ What::PitchWheel, last, 0, kRest });

    if (guitar)
        for (const auto& k : riff.kills)
        {
            const double ticks = kMidiTicks * 4.0 / riff.beatUnit;
            events.push_back ({ What::NoteOn, static_cast<int> (std::lround (k.start * ticks)), Hand::kKill, 100 });
            events.push_back ({ What::NoteOff, static_cast<int> (std::lround ((k.start + k.length) * ticks)), Hand::kKill });
        }

    // At the same time releases come first.
    for (const auto& n : notes) events.push_back ({ What::NoteOff, n.end, n.key });
    std::stable_sort (events.begin(), events.end(), [] (const MidiEvent& a, const MidiEvent& b)
    {
        return a.tick != b.tick ? a.tick < b.tick : a.what == What::NoteOff && b.what != What::NoteOff;
    });
    return midi;
}

//============================================================================== the file
namespace {

using Bytes = std::vector<std::uint8_t>;

void number (Bytes& to, std::uint32_t value, int bytes)
{
    for (int i = bytes - 1; i >= 0; --i) to.push_back (static_cast<std::uint8_t> (value >> (8 * i)));
}

/** Seven bits to a byte, and all but the last have the eighth one set. */
void length (Bytes& to, int value)
{
    for (int shift = 21; shift > 0; shift -= 7)
        if (value >> shift) to.push_back (static_cast<std::uint8_t> (0x80 | ((value >> shift) & 0x7f)));
    to.push_back (static_cast<std::uint8_t> (value & 0x7f));
}

void meta (Bytes& to, int type, std::string_view data)
{
    length (to, 0);
    to.push_back (0xff);
    to.push_back (static_cast<std::uint8_t> (type));
    length (to, static_cast<int> (data.size()));
    to.insert (to.end(), data.begin(), data.end());
}

} // namespace

std::vector<std::uint8_t> writeMidiFile (const RiffMidi& midi)
{
    Bytes track;
    meta (track, 0x03, std::string_view (midi.name).substr (0, 100));
    const auto tempo = static_cast<std::uint32_t> (std::lround (60.0e6 / std::max (4.0, midi.bpm))); // microseconds to a quarter note
    meta (track, 0x51, std::string { static_cast<char> (tempo >> 16), static_cast<char> (tempo >> 8), static_cast<char> (tempo) });
    int power = 0;
    while ((1 << (power + 1)) <= midi.beatUnit) ++power;
    meta (track, 0x58, std::string { static_cast<char> (midi.beatsPerBar), static_cast<char> (power), static_cast<char> (96 / midi.beatUnit), 8 });

    int now = 0;
    for (const auto& e : midi.events)
    {
        length (track, e.tick - now);
        now = e.tick;
        const auto put = [&track] (int kind, int a, int b) { for (const int byte : { kind, a, b }) track.push_back (static_cast<std::uint8_t> (byte)); };
        switch (e.what)
        {
            case MidiEvent::What::NoteOn:     put (0x90, e.key, e.value); break;
            case MidiEvent::What::NoteOff:    put (0x80, e.key, 64); break;
            case MidiEvent::What::ModWheel:   put (0xb0, 1, e.value); break;
            case MidiEvent::What::PitchWheel: put (0xe0, e.value & 0x7f, e.value >> 7); break;
        }
    }
    length (track, std::max (0, midi.length - now));
    for (const int byte : { 0xff, 0x2f, 0x00 }) track.push_back (static_cast<std::uint8_t> (byte));

    Bytes file { 'M', 'T', 'h', 'd' };
    number (file, 6, 4);
    number (file, 0, 2); // everything in one track
    number (file, 1, 2);
    number (file, static_cast<std::uint32_t> (kMidiTicks), 2);
    for (const char c : { 'M', 'T', 'r', 'k' }) file.push_back (static_cast<std::uint8_t> (c));
    number (file, static_cast<std::uint32_t> (track.size()), 4);
    file.insert (file.end(), track.begin(), track.end());
    return file;
}

} // namespace tkt
