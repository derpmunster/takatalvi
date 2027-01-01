#pragma once
#include "Performance.h"
#include "Tuning.h"
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tkt {

// Reads the riff text format of docs/CONTRACTS.md. Not for the audio thread.

struct TextError
{
    int line = 0; ///< from 1, or 0 for the file as a whole
    std::string message;
};

/** "file:line: message", which editors and terminals turn into a link. */
std::string describe (const TextError&, std::string_view fileName);

struct RiffEvent
{
    int line = 0;          ///< where it is in the file
    double start = 0;      ///< in beats of the metre, from 0
    double length = 0;     ///< in beats of the metre
    int string = 0;        ///< 0 is the lowest, as in Stroke. The file counts the other way.
    int fret = 0;
    bool up = false;
    float palm = 0, accent = 0, bendCents = 0;
    Articulation art = Articulation::Open;
    double over = 0, back = 0, wait = 0;       ///< of the bend, in beats: how long it takes, when it goes back, and how long the note stands first; 0 is the usual, never, and not at all
    float shakeCents = 0, fallCents = 0;       ///< as in Finger

    Finger finger (double secondsPerBeat) const noexcept { return { static_cast<float> (over * secondsPerBeat), static_cast<float> (back * secondsPerBeat), shakeCents, fallCents, static_cast<float> (wait * secondsPerBeat) }; }
};

/** The kill switch is held down for a while. */
struct RiffKill
{
    int line = 0;
    double start = 0, length = 0;              ///< in beats of the metre
};

struct Riff
{
    std::string name, type;
    double bpm = 120;      ///< quarter notes per minute, whatever the metre
    int beatsPerBar = 4, beatUnit = 4, bars = 1;
    Tuning tuning;
    int root = 0;          ///< MIDI note
    std::vector<RiffEvent> events; ///< by start time, then in file order
    std::vector<RiffKill> kills;   ///< by start time, never two at once

    double secondsPerBeat() const noexcept { return 60.0 / bpm * 4.0 / beatUnit; }
    double seconds() const noexcept { return bars * beatsPerBar * secondsPerBeat(); }
};

/** Collects every error it can find, not only the first. No riff if there is any. */
std::optional<Riff> parseRiff (std::string_view text, std::vector<TextError>& errors);

struct TimedEvent
{
    std::int64_t time = 0; ///< in samples
    bool isRelease = false;
    int event = 0;         ///< index into Riff::events
    Stroke stroke;         ///< sampleOffset is 0; the player sets it
    Release release;
};

/** Strokes and releases by time, releases first. A note that runs into the next one on the same
    string gets no release, because the new stroke takes the string over. */
std::vector<TimedEvent> scheduleRiff (const Riff&, double sampleRate, float pickPosition);

struct TimedKill { std::int64_t time = 0; bool down = false; }; ///< in samples
/** When the kill switch goes down and comes up, by time. */
std::vector<TimedKill> scheduleKills (const Riff&, double sampleRate);

} // namespace tkt
