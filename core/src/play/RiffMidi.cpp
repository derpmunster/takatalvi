#include <tkt/Hand.h>
#include <tkt/RiffMidi.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace tkt {

namespace {

/** How long before a note its wheels and articulation key come. A host may play events of one moment in any order, and
    some count only 96 ticks to a quarter note: this is two of theirs. */
constexpr int kLead = 20;
constexpr int kRest = 8192;

/** What Hand reads from a key's velocity while the palm knob is at its default. */
float palmOf (float velocity) noexcept { return std::clamp ((0.85f - velocity) / 0.45f, 0.0f, 1.0f); }
int inSteps (float amount) noexcept { return std::clamp (static_cast<int> (std::lround (amount * 127)), 0, 127); }

struct Note { const RiffEvent* event; int start, end, key; };

/** On their strings no two notes overlap, and here no two of the same key may either. */
std::vector<Note> notesOf (const Riff& riff)
{
    const double ticks = kMidiTicks * 4.0 / riff.beatUnit;
    std::vector<Note> notes;
    for (const auto& e : riff.events)
        notes.push_back ({ &e, static_cast<int> (std::lround (e.start * ticks)), static_cast<int> (std::lround ((e.start + e.length) * ticks)),
                           riff.tuning.midi[static_cast<std::size_t> (e.string)] + e.fret });
    std::vector<Note> out;
    for (std::size_t i = 0; i < notes.size(); ++i)
    {
        auto n = notes[i];
        bool doubled = false;
        for (std::size_t k = 0; k < i; ++k) doubled = doubled || (notes[k].start == n.start && notes[k].key == n.key);
        for (std::size_t k = i + 1; k < notes.size(); ++k)
            if (notes[k].start > n.start && (notes[k].event->string == n.event->string || notes[k].key == n.key)) n.end = std::min (n.end, notes[k].start);
        if (! doubled && n.end > n.start) out.push_back (n);
    }
    return out;
}

/** Collects what is played, and puts it in order. */
class Player
{
public:
    void letGo (int tick, int key) { add (tick, 0, { MidiEvent::What::NoteOff, tick, key, 0 }); }
    void now (int tick, MidiEvent::What what, int key, int value, float palm = 0)
    {
        last_ = std::max (last_, tick);
        add (last_, 1, { what, last_, key, value, palm });
    }
    std::vector<MidiEvent> inOrder()
    {
        std::stable_sort (all_.begin(), all_.end(), [] (const Item& a, const Item& b) { return a.tick != b.tick ? a.tick < b.tick : a.order < b.order; });
        std::vector<MidiEvent> events;
        for (const auto& i : all_) events.push_back (i.event);
        return events;
    }

private:
    struct Item { int tick, order; MidiEvent event; }; // at the same time releases come first
    void add (int tick, int order, const MidiEvent& e) { all_.push_back ({ tick, order, e }); }
    std::vector<Item> all_;
    int last_ = 0;
};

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

    const auto notes = notesOf (riff);
    Player player;
    if (riff.type == "bass")
    {
        for (const auto& n : notes)
        {
            player.now (n.start, What::NoteOn, n.key, std::clamp (64 + static_cast<int> (std::lround (63 * n.event->accent)), 1, 127));
            player.letGo (n.end, n.key);
        }
        midi.events = player.inOrder();
        return midi;
    }

    const bool bends = std::any_of (notes.begin(), notes.end(), [] (const Note& n) { return n.event->bendCents != 0; });
    int palmWheel = -1, pitchWheel = -1, held = -1; // nobody knows where a host's wheels stand at the start
    const auto release = [&] (int tick)
    {
        if (held >= 0) player.now (tick, What::NoteOff, held, 0);
        held = -1;
    };
    for (std::size_t i = 0; i < notes.size(); ++i)
    {
        const auto& n = notes[i];
        const auto& e = *n.event;
        const bool plain = e.art == Articulation::Open || e.art == Articulation::PalmMute;

        int velocity = std::clamp (inSteps (e.accent), 1, 127);
        int key = plain ? -1 : Hand::kFirstSwitch + static_cast<int> (e.art); // the articulation key that it needs
        float touch = 0, press = 0;
        if (plain)
        {
            const float palm = std::clamp (e.palm, 0.0f, 1.0f);
            if (carrier == RiffCarrier::File && palm > 0) // no softer than it takes for a palm that lies so lightly
                velocity = std::max (velocity, static_cast<int> (std::ceil (127 * (0.85f - 0.45f * palm) - 0.001f)));
            const float base = palmOf (static_cast<float> (velocity) / 127), more = base < 1 ? std::clamp ((palm - base) / (1 - base), 0.0f, 1.0f) : 0.0f;
            if (carrier == RiffCarrier::Touch) touch = palm >= base ? more : palm / base - 1;
            else if (palm <= 0 && base > 0) key = Hand::kFirstSwitch; // held for an open note
            else press = more;
        }

        const int early = std::max (0, n.start - kLead);
        if (const int w = inSteps (press); w != palmWheel)
        {
            player.now (early, What::ModWheel, 0, w);
            palmWheel = w;
        }
        if (const int w = std::clamp (static_cast<int> (std::lround (kRest + kRest * e.bendCents / 200)), 0, 2 * kRest - 1); bends && w != pitchWheel)
        {
            player.now (early, What::PitchWheel, 0, w);
            pitchWheel = w;
        }
        if (key != held)
        {
            release (early);
            if (key >= 0) player.now (early, What::NoteOn, key, 100);
            held = key;
        }
        player.now (n.start, What::NoteOn, n.key, velocity, touch);
        player.letGo (n.end, n.key);
        const bool last = i + 1 == notes.size();
        if (last || notes[i + 1].start > n.start) release (last ? n.start + kLead : std::min (n.start + kLead, notes[i + 1].start));
    }

    // The wheels go back to rest, for whoever plays next.
    const int after = notes.empty() ? 0 : std::min (notes.back().start + kLead, std::max (notes.back().start, midi.length - 1));
    if (palmWheel > 0) player.now (after, What::ModWheel, 0, 0);
    if (bends && pitchWheel != kRest) player.now (after, What::PitchWheel, 0, kRest);
    midi.events = player.inOrder();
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
