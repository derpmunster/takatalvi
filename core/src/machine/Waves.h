#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace tkt::machine {

/** One turn of a wave, read at any phase. 32 bits are one turn, so a phase wraps by itself. */
struct Wave
{
    const float* at = nullptr; ///< the sample before the first one
    int shift = 0;             ///< from a phase to a place in the table
    std::uint32_t rest = 0;    ///< the bits below that
    float scale = 0;           ///< and what makes them 0 to 1

    float operator() (std::uint32_t phase) const noexcept
    {
        const float* p = at + (phase >> shift);
        const float t = static_cast<float> (static_cast<std::int32_t> (phase & rest)) * scale;
        const float a = 0.5f * (p[2] - p[0]), b = p[0] - 2.5f * p[1] + 2.0f * p[2] - 0.5f * p[3], c = 0.5f * (p[3] - p[0]) + 1.5f * (p[1] - p[2]);
        return p[1] + t * (a + t * (b + t * c));
    }
};

/** Saws with fewer and fewer harmonics, half an octave apart, and a sine at the end. The one for a pitch
    holds nothing above kTop hertz, so no harmonic can fold back, at any sample rate and with no filter. */
class Waves
{
public:
    static constexpr double kTop = 18000;
    static constexpr int kCount = 21, kSine = kCount - 1;

    /** The same for every machine in the process. Not for the audio thread: the first call makes them. */
    static const Waves& shared();

    const Wave& operator[] (int i) const noexcept { return waves_[static_cast<std::size_t> (i)]; }
    /** The richest saw that stays under kTop at this pitch. */
    static int forPitch (double hz) noexcept;

private:
    Waves();
    std::array<Wave, kCount> waves_;
    std::vector<float> samples_;
};

} // namespace tkt::machine
