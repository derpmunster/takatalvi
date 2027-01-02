#pragma once
#include "Performance.h"
#include <array>
#include <cmath>

namespace tkt {

/** MIDI note number and cents for each string, lowest first. Middle C is C4, note 60. */
struct Tuning
{
    int strings = 0;
    std::array<int, kMaxStrings> midi {};
    std::array<float, kMaxStrings> cents {};

    double noteNumber (int string, int fret) const noexcept
    {
        const auto s = static_cast<std::size_t> (string);
        return midi[s] + fret + static_cast<double> (cents[s]) / 100.0;
    }

    double frequency (int string, int fret) const noexcept
    {
        return 440.0 * std::exp2 ((noteNumber (string, fret) - 69.0) / 12.0);
    }

    /** D7: C#1 F#1 B1 E2 A2 D3 G3 B3 E4. */
    static Tuning guitarStandard() noexcept { return { 9, { 25, 30, 35, 40, 45, 50, 55, 59, 64 }, {} }; }
    /** D7: the ninth string lowered to B0. */
    static Tuning guitarDrop() noexcept { auto t = guitarStandard(); t.midi[0] = 23; return t; }
    /** C#2 F#2 B2 E3 G#3 C#4: a six-string tuned three semitones down. Its strings are the nine-string's six lowest, an
        octave up, so a riff keeps its key and its fingers (D67). */
    static Tuning guitarSix() noexcept { return { 6, { 37, 42, 47, 52, 56, 61 }, {} }; }
    /** D8: B0 E1 A1 D2 G2. */
    static Tuning bassStandard() noexcept { return { 5, { 23, 28, 33, 38, 43 }, {} }; }
};

} // namespace tkt
