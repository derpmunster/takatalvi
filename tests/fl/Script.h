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
    // A riff held on two keys below the guitar, and the strum keys.
    for (const Note n : { Note { 3 * kRate + 17, 2 * kRate, 14, 100 }, Note { 4 * kRate + 5, kRate / 2, 9, 127 }, Note { 7 * kRate + 700, 9000, 106, 110 }, Note { 7 * kRate + 12000, 9000, 107, 90 } })
        all.push_back (n);
    return all;
}

/** What the player's controllers do. `number` above 127 is pressure. Sent before the notes of the same sample. */
struct Move { int at, number, value; };
/** What the project ties to them. A tied parameter moves with its block, so these moves lie where the blocks of
    both hosts begin. */
inline constexpr const char* kTies = "cc 21: amp_model\ncc 22: guitar_takes\ncc 23: bass_lock\ncc 24: guitar_pickup\ncc 24: bass_hand 2 0\ncc 25: bass_amp\n"
                                     "cc 26: strum_mode\ncc 27: cab_model\ncc 28: machine_level 0.2 0.9\ncc 28: amp_drive 0.3 0.8\ncc 29: machine_octave\ncc 30: keys_play\n";
inline constexpr int kPressure = 128;
inline std::vector<Move> controllers()
{
    constexpr int tied = 480;
    std::vector<Move> all {
        { 20000, 1, 90 }, { 60000, 1, 0 }, { 70001, 2, 120 }, { 90000, 74, 20 }, { 100003, 11, 70 }, { 130000, 11, 127 },
        { 144100, kPressure, 127 }, { 170000, kPressure, 60 }, { 230000, kPressure, 0 }, { 250000, 64, 127 }, { 262000, 64, 0 },
    };
    for (int i = 0; i < 12; ++i) all.push_back ({ 340000 + 7000 * i, 16, i % 2 == 0 ? 127 : 0 }); // a pad that strums
    // Every tied one in turn, over its whole range. The bass does not follow the guitars at 300000, where the stand-in
    // host takes its last pedals away: the rest of that block is mixed on another way, which may round otherwise.
    for (int i = 0; i < 60; ++i) all.push_back ({ tied * (30 + 15 * i), 21 + i % 9, (i * 61) % 128 });
    for (int i = 0; i < 8; ++i) all.push_back ({ tied * (100 + 97 * i), 30, i % 2 == 0 ? 127 : 0 }); // the bass for two seconds, and the guitars
    all.push_back ({ tied * 940, 26, 127 }); // strum mode for the last two seconds
    all.push_back ({ tied * 960, 16, 100 });
    all.push_back ({ tied * 980, 16, 0 });
    all.push_back ({ kLength - 1, 121, 0 }); // the hand lets go of all of them
    std::stable_sort (all.begin(), all.end(), [] (const Move& a, const Move& b) { return a.at < b.at; });
    return all;
}

/** The user's own cabinet: a knock and what follows, on two channels that differ, as a WAV file of 16 bits. */
inline std::vector<char> cabinet()
{
    constexpr int length = 4800, bytes = length * 4;
    std::vector<char> file;
    const auto put = [&] (unsigned v, int n) { for (int i = 0; i < n; ++i) file.push_back (static_cast<char> ((v >> (8 * i)) & 255)); };
    const auto word = [&] (const char* w) { file.insert (file.end(), w, w + 4); };
    word ("RIFF"); put (36 + bytes, 4); word ("WAVE");
    word ("fmt "); put (16, 4); put (1, 2); put (2, 2); put (kRate, 4); put (kRate * 4, 4); put (4, 2); put (16, 2);
    word ("data"); put (bytes, 4);
    unsigned dice = 7;
    for (int i = 0; i < length; ++i)
        for (int c = 0; c < 2; ++c)
        {
            dice = dice * 1103515245u + 12345u;
            const double noise = static_cast<double> ((dice >> 16) % 2001) / 1000.0 - 1;
            put (static_cast<unsigned> (static_cast<int> (i < 40 ? 0 : 24000 * std::exp (-(i - 40) / 250.0) * (i == 40 ? 1 : 0.4 * noise))) & 0xffffu, 2);
        }
    return file;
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
