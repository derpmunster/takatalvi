#pragma once
#include "measure/Wav.h"
#include <tkt/RiffText.h>

// A drum kit made of sines and noise, to judge a riff against. A tool only: it never ships in the plugin.

namespace tkt {

enum class Drum { Kick, Snare, Hat, Crash };

struct DrumHit
{
    int line = 0;
    double start = 0;      ///< in beats of the metre, from 0
    Drum drum = Drum::Kick;
    float velocity = 1;
};

struct DrumPattern
{
    std::string name;
    int beatsPerBar = 4, beatUnit = 4, bars = 1;
    std::vector<DrumHit> hits;
};

/** Reads a pattern file, in the spirit of the riff files. Header: format, name, type (drums), meter, bars.
    Then, after a blank line, `bar.beat.tick drum velocity`, with drum kick, snare, hat or crash, and velocity 0 to 1.
    The tempo comes from the riff. */
std::optional<DrumPattern> parseDrums (std::string_view text, std::vector<TextError>& errors);

/** Kick and snare on alternate quarter notes and a hat on every eighth, for any metre. */
DrumPattern simpleBeat (int beatsPerBar, int beatUnit);

/** Plays the pattern `times` times in stereo. The same seed gives the same samples. */
Audio playDrums (const DrumPattern&, double secondsPerBeat, int times, int rate, std::size_t length, std::uint64_t seed);

} // namespace tkt
