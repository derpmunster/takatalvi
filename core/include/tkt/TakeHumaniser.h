#pragma once
#include "Performance.h"
#include "Rng.h"
#include <array>
#include <cstdint>

namespace tkt {

/** Turns the strokes that were asked for into one take of them. Every take has its own seed, so two
    takes of a riff are two performances and never copies.

    Lateness wanders slowly, as a player's feel does, with a smaller error on every stroke on top. It
    is always 0 to kLatest, because the engine cannot play before it is told to. Notes struck at the
    same moment share one hand: they are late together, a little apart in the order of the strings.

    It draws the same number of random values for every stroke, and works in seconds, so neither the
    block size nor the sample rate changes the performance. */
class TakeHumaniser
{
public:
    static constexpr double kLatest = 0.012;

    void prepare (double sampleRate) noexcept { sampleRate_ = sampleRate; }
    void reset (std::uint64_t seed) noexcept;

    /** `time` is in samples: the wanted time goes in, and this take's own time comes out. Never earlier
        than the stroke before it on the same string. */
    Stroke stroke (std::int64_t& time, const Stroke&) noexcept;
    /** As late as the note that it ends, so that lengths are kept. */
    std::int64_t release (std::int64_t time, int string) const noexcept { return time + late_[static_cast<std::size_t> (string)]; }

private:
    Rng rng_;
    double sampleRate_ = 48000.0;
    double wander_ = 0, handLate_ = 0;
    std::int64_t handTime_ = 0;
    int inHand_ = 0;
    std::array<std::int64_t, kMaxStrings> late_ {}, last_ {};
};

} // namespace tkt
