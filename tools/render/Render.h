#pragma once
#include "Drums.h"
#include "measure/Measure.h"
#include "measure/Wav.h"
#include <tkt/Engine.h>
#include <tkt/Models.h>
#include <tkt/PresetText.h>
#include <tkt/RiffText.h>
#include <array>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace tkt {

/** What is played together. Without a guitar the bass is measured instead. */
struct Session
{
    std::optional<Riff> guitar, bass;
    std::optional<DrumPattern> drums;

    const Riff& lead() const { return guitar ? *guitar : *bass; }
};

/** The riff again and again. The takes play every time afresh. */
Riff repeated (const Riff&, int times);

/** Repeats the bass and the drums to the length of the riff. Throws std::runtime_error, with a reason a
    musician can use, if tempo, metre or length do not fit. */
Session makeSession (const Riff& riff, const std::optional<Riff>& bass, const std::optional<DrumPattern>& drums, int loops);

/** A board put in another order while the riff plays. */
struct Reorder { double seconds = 0; BoardKind board = BoardKind::Guitar; BoardOrder order; };

/** A parameter that moves while the riff plays: one of paramTable(), or else a pedal's. */
struct Turn { double seconds = 0; const ParamInfo* param = nullptr; int pedal = -1; float value = 0; };

struct RenderSettings
{
    int rate = 48000, block = 128;
    std::uint64_t seed = 1;
    double tail = 2.0;
    double drumLevel = -3.0;     ///< loudness of the drums against everything else, in LU
    std::vector<Reorder> reorders {}; ///< in the order of their times
    std::vector<Turn> turns {};       ///< so are these
    std::optional<Impulse> cabinet {}; ///< the user's own, which cab_model has as its last choice
};

struct PlayedEvent { std::int64_t time = 0; bool isRelease = false; Stroke stroke; };

struct Rendered
{
    Audio output;                                ///< stereo, everything
    Audio band;                                  ///< the engine alone, without the drums
    Audio drums;                                 ///< at the level they have in the output; empty without drums
    std::array<std::vector<float>, kNumParts> strings; ///< mono, before each part's chain
    std::array<Audio, kNumParts> parts;          ///< stereo, after chain, level and pan, before the master
    std::array<std::vector<PlayedEvent>, kNumParts> played; ///< what each take really did, `string` set for releases too
    bool plays (Part p) const { return ! played[static_cast<std::size_t> (p)].empty(); }
    int latency = 0;                             ///< of the engine; already taken out of every signal here
    int droppedEvents = 0;
    double cpuPercent = 0, worstBlockPercent = 0;
};

/** Plays through a fresh engine. Same arguments, same samples, at any block size. A bass line of its own wins over
    the lock to the guitars. */
Rendered render (Engine&, const Session&, const Preset&, const RenderSettings&);

struct NoteResult
{
    const RiffEvent* event = nullptr;
    double seconds = 0, expectedHz = 0;      ///< seconds: when this take struck it
    measure::Decay decay;                    ///< on the string signal
    std::optional<double> pitchHz, cents;    ///< on the string signal
    double outputDb = measure::kFloorDb;     ///< loudest RMS level after the part's chain
};

struct GapResult { double seconds = 0, db = 0; };

struct Takes
{
    double correlation = 0;          ///< of the two string signals, sample against sample
    double bestCorrelation = 0;      ///< the highest, with one moved by up to 15 ms
    double spreadMs = 0;             ///< standard deviation of left minus right, stroke by stroke
    double widestMs = 0;             ///< the largest distance between the two
    double latestMs = 0;             ///< the most either is behind the written time
};

struct Report
{
    std::optional<double> loudness;
    double truePeak = 0, samplePeak = 0, riffDb = 0;
    std::vector<measure::Band> spectrum;
    std::vector<NoteResult> notes;           ///< of the left guitar, or the bass if it is alone
    std::vector<GapResult> gaps;             ///< of the band, without the drums
    std::optional<double> strokeSpreadDb;    ///< middle difference between neighbouring like strokes, after the chain
    std::optional<Takes> takes;
    std::optional<double> guitarLowDb, bassLowDb; ///< RMS under 100 Hz, after the chains
    std::vector<measure::Click> stringClicks, outputClicks;
};

Report analyse (const Rendered&, const Session&, const RenderSettings&);
std::string reportJson (const Report&, const Rendered&, const Session&, const Preset&, const RenderSettings&);

/** The amp alone at full drive, fed a tone at the level of a string (-12 dBFS). The cabinet is left out,
    because it would hide what the amp folds back. */
measure::Aliasing aliasTest (Engine&, const Preset&, int rate, int block);

/** Gains in dB that bring every piece to the target loudness. If that would push any true peak over the
    ceiling, all of them end up equally loud a little lower. Throws if a piece is too quiet to measure. */
struct Matching { double lufs = 0; std::vector<double> gainsDb; };
Matching matchLoudness (const std::vector<Audio>&, double targetLufs, double ceilingDbtp);
void applyGain (Audio&, double db);

} // namespace tkt
