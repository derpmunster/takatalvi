#pragma once
#include <algorithm>
#include <cmath>
#include <fstream>
#include <string>
#include <vector>

/** What both the stand-in FL Studio and the VST3 host play, so that the two can be compared. */
namespace script {

inline constexpr int kRate = 48000, kLength = 12 * kRate;
inline constexpr double kTempo = 130; ///< pedals that keep time go by it, also while the song stands still

struct Note { int at, length, key, velocity; };

/** Chugs, chords and single notes all over the neck. One key never overlaps itself. Always the same. */
inline std::vector<Note> notes()
{
    std::vector<Note> all;
    unsigned dice = 20261229;
    const auto roll = [&dice] (int n) { dice = dice * 1103515245u + 12345u; return static_cast<int> ((dice >> 16) % static_cast<unsigned> (n)); };
    std::vector<int> freeFrom (128, 0);
    for (int at = 1000; at < kLength - 2 * kRate; at += 1500 + roll (12000))
    {
        const int chord = roll (3) == 0 ? 3 : 1, root = 25 + roll (4) * (1 + roll (12));
        for (int i = 0; i < chord; ++i)
        {
            const int key = root + (i == 0 ? 0 : i == 1 ? 7 : 12);
            if (freeFrom[static_cast<std::size_t> (key)] > at)
                continue;
            const int length = 600 + roll (30000);
            all.push_back ({ at, length, key, 1 + roll (127) });
            freeFrom[static_cast<std::size_t> (key)] = at + length;
        }
    }
    return all;
}

/** Bursts of a buzzing string with rests between them, for the effect. */
inline std::vector<float> guitar()
{
    std::vector<float> x (kLength);
    for (int i = 0; i < kLength; ++i)
    {
        const int t = i % 30000;
        const double hz = 69.3 * (1 + (i / 30000) % 4);
        const double fade = t < 20000 ? std::exp (-t / 9000.0) : 0;
        x[static_cast<std::size_t> (i)] = static_cast<float> (0.3 * fade * (2 * std::fmod (hz * i / kRate, 1.0) - 1));
    }
    return x;
}

inline void save (const std::string& path, const void* data, std::size_t bytes)
{
    std::ofstream (path, std::ios::binary).write (static_cast<const char*> (data), static_cast<std::streamsize> (bytes));
}

inline std::vector<char> load (const std::string& path)
{
    std::ifstream in (path, std::ios::binary);
    return { std::istreambuf_iterator<char> (in), {} };
}

} // namespace script
