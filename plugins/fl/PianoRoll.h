#pragma once
#include "Sdk.h"
#include <tkt/RiffMidi.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <vector>

namespace tkt::fl {

/** FL Studio's note colours, 0 to 15, choose how a note is played: the first is a plain note, and the next nine are the
    techniques in Articulation's own order. The last six are plain again, because a slide note of FL's moves only the
    notes of its own colour: with these one string of a chord can be bent alone.
    PERMANENT from the first public release: projects refer to them. */
inline constexpr std::array<const char*, 10> kTechniques { "Plain", "Palm mute", "Dead note", "Hammer-on", "Pull-off", "Slide", "Vibrato", "Harmonic", "Pinch harmonic", "Scrape" };
inline int techniqueOf (int colour) noexcept { return colour > 0 && colour < static_cast<int> (kTechniques.size()) ? colour : -1; }

/** How many ticks FL Studio counts to a quarter note: what came with the time signature (`told`, or 0), or what the
    length of a tick says, or its usual number. */
inline int ticksPerQuarter (int told, double bpm, double sampleRate, double samplesPerTick) noexcept
{
    if (told >= 24 && told <= 15360) return told;
    if (samplesPerTick > 0 && bpm > 0)
    {
        const double ticks = 60 * sampleRate / (bpm * samplesPerTick);
        for (const int base : { 24, 48, 72, 96, 120, 144, 168, 192, 384, 768, 960 })
            if (std::abs (ticks - base) < 0.02 * base) return base;
    }
    return 96;
}

/** A riff as FL's own message, for the start of the open pattern on this plugin's channel. It is added to what is there.
    Each note has its technique as a colour, and its palm as Mod X, the way Voices reads them. */
class PianoRoll
{
public:
    PianoRoll (const Riff& riff, int ticks)
    {
        const auto midi = riffToMidi (riff, RiffCarrier::Roll);
        const auto at = [ticks] (int tick) { return static_cast<int> (std::lround (static_cast<double> (tick) * ticks / kMidiTicks)); };
        const int end = at (midi.length); // a note that rings a tick past the last bar line makes FL's pattern a bar longer
        std::vector<TNoteParams> notes;
        for (auto on = midi.events.begin(); on != midi.events.end(); ++on)
        {
            if (on->what != MidiEvent::What::NoteOn) continue;
            const auto off = std::find_if (std::next (on), midi.events.end(), [&] (const MidiEvent& e) { return e.what == MidiEvent::What::NoteOff && e.key == on->key; });
            TNoteParams n {};
            n.Position = std::min (at (on->tick), end - 1);
            n.Length = std::max (1, std::min (off != midi.events.end() ? at (off->tick) : end, end) - n.Position);
            n.Note = static_cast<short> (on->key);
            n.Color = static_cast<short> (on->technique);
            n.FCut = on->palm;
            // The header calls it a whole number out of 128, but FL reads a float from 0 to 1 in its place. Whole numbers
            // arrive as silence. Voices::velocityOf counts in the same steps, of which FL has 128.
            const float velocity = static_cast<float> (on->value) / 128.0f;
            static_assert (sizeof n.Vol == sizeof velocity);
            std::memcpy (&n.Vol, &velocity, sizeof velocity);
            notes.push_back (n);
        }

        // The SDK's structure ends in an array that has room for one.
        constexpr auto head = offsetof (TNotesParams, NoteParams);
        bytes_.resize (std::max (sizeof (TNotesParams), head + notes.size() * sizeof (TNoteParams)));
        TNotesParams all {};
        all.Target = 1;
        all.PatNum = all.ChanNum = -1;
        all.Count = static_cast<int> (notes.size());
        std::memcpy (bytes_.data(), &all, head);
        if (! notes.empty()) std::memcpy (bytes_.data() + head, notes.data(), notes.size() * sizeof (TNoteParams));
    }

    void* message() noexcept { return bytes_.data(); }

private:
    std::vector<char> bytes_; // new[] aligns it for any number
};

} // namespace tkt::fl
