#pragma once
#include "measure/Measure.h"
#include "measure/Wav.h"
#include <tkt/Engine.h>
#include <tkt/PresetText.h>
#include <tkt/RiffText.h>
#include <string>

namespace tkt {

struct RenderSettings
{
    int rate = 48000, block = 128;
    std::uint64_t seed = 1;
    double tail = 2.0;
};

struct Rendered
{
    Audio output;                ///< stereo
    std::vector<float> strings;  ///< mono, before the amp
    int latency = 0, droppedEvents = 0;
    double cpuPercent = 0;       ///< processor time against real time, one core
    double worstBlockPercent = 0;
};

/** Plays the riff through a fresh engine. Same arguments, same samples, at any block size. */
Rendered render (Engine&, const Riff&, const Preset&, const RenderSettings&);

struct NoteResult
{
    const RiffEvent* event = nullptr;
    double seconds = 0, expectedHz = 0;
    measure::Decay decay;                    ///< on the string signal
    std::optional<double> pitchHz, cents;    ///< on the string signal
    double outputDb = measure::kFloorDb;     ///< loudest RMS level after the amp
};

struct GapResult { double seconds = 0, db = 0; };

struct Report
{
    std::optional<double> loudness;
    double truePeak = 0, samplePeak = 0, riffDb = 0;
    std::vector<measure::Band> spectrum;
    std::vector<NoteResult> notes;
    std::vector<GapResult> gaps;
};

Report analyse (const Rendered&, const Riff&, const RenderSettings&);

/** Everything about how the sound was made that belongs in the JSON. */
std::string reportJson (const Report&, const Rendered&, const Riff&, const Preset&, const RenderSettings&);

/** The effect engine at full drive, fed a tone at the level of a string (-12 dBFS). */
measure::Aliasing aliasTest (Engine&, const Preset&, int rate, int block);

} // namespace tkt
