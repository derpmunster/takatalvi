#pragma once
#include <optional>
#include <span>
#include <vector>

namespace tkt::measure {

using Signal = std::span<const float>;

/** Quieter than this is reported as this, so that silence is a number that can be compared. */
inline constexpr double kFloorDb = -200.0;
double toDb (double amplitude) noexcept;
double powerToDb (double power) noexcept;
double rmsDb (Signal) noexcept;
double samplePeakDb (Signal) noexcept;

/** Integrated loudness in LUFS, ITU-R BS.1770-4: K-weighting, 400 ms blocks with 75 % overlap,
    gates at -70 LUFS and at 10 LU under the ungated loudness. One channel, or left and right.
    Nothing if it is shorter than 400 ms or silent. */
std::optional<double> loudness (std::span<const Signal> channels, double sampleRate);

/** Highest value between the samples in dBTP, oversampled 4 times. */
double truePeakDb (Signal);

struct Band { double hz, db; };
/** RMS level of each third octave from 16 Hz up, in dBFS where a full-scale sine is -3.01. */
std::vector<Band> thirdOctaves (Signal, double sampleRate);

/** Frequency of a single note, 20 to 1500 Hz. Looks at the whole signal it is given, so leave the
    attack out. Nothing if it holds fewer than 2.5 periods or has no clear pitch. */
std::optional<double> pitch (Signal, double sampleRate);
double cents (double hz, double reference) noexcept;

struct Decay
{
    double peakDb = kFloorDb;                   ///< loudest RMS level of the note
    std::optional<double> at100ms, at300ms;     ///< dB relative to that peak; nothing if the note ends first
};
/** Decay of one note from its stroke to its end. The level is an RMS over a whole number of periods,
    at least 20 ms, and the times count from the middle of the loudest window. */
Decay decay (Signal note, double sampleRate, double expectedHz);

struct Aliasing
{
    double toneDb = kFloorDb;      ///< level of the tone in the output, dBFS peak
    double toneHz = 0;
    double worstDb = kFloorDb;     ///< the strongest alias relative to the tone
    double worstHz = 0;
    double totalDb = kFloorDb;     ///< everything that is neither the tone, a harmonic nor DC
};
/** A frequency near `hz` whose folded harmonics never land on real ones, for a length of 2^16. */
double aliasTestFrequency (double hz, double sampleRate) noexcept;
inline constexpr std::size_t kAliasLength = 1u << 16;
/** `output` must hold kAliasLength samples, taken after the processor has settled. */
Aliasing aliasing (Signal output, double sampleRate, double toneHz);

} // namespace tkt::measure
