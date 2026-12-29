#include "Test.h"
#include <tkt/Hand.h>
#include <tkt/Rng.h>
#include <algorithm>

using namespace tkt;

namespace {
/** Keeps the state of the strings as the string model would see it. */
struct Recorder : PerformanceSink
{
    void stroke (const Stroke& s) noexcept override { fret[s.string] = s.fret; strokes.push_back (s); }
    void release (const Release& r) noexcept override { fret[r.string] = -1; }
    int sounding() const { return static_cast<int> (std::count_if (fret.begin(), fret.end(), [] (int f) { return f >= 0; })); }
    std::array<int, kMaxStrings> fret = { -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    std::vector<Stroke> strokes;
};
}

TEST ("hand", "the lowest key plays the open lowest string")
{
    Hand h; Recorder r;
    h.prepare (48000);
    h.noteOn (7, 25, 1.0f, r);
    CHECK (r.strokes.size() == 1);
    CHECK (r.strokes[0].string == 0 && r.strokes[0].fret == 0 && r.strokes[0].sampleOffset == 7);
    CHECK (r.strokes[0].art == Articulation::Open);
    h.noteOff (9, 25, r);
    CHECK (r.sounding() == 0);
}

TEST ("hand", "a soft key gives a tight mute, and notes outside the guitar are ignored")
{
    Hand h; Recorder r;
    h.prepare (48000);
    h.noteOn (0, 25, 0.2f, r);
    CHECK (r.strokes[0].art == Articulation::PalmMute && r.strokes[0].palm == 1.0f);
    h.noteOn (0, 24, 1.0f, r);
    h.noteOn (0, 89, 1.0f, r);
    CHECK (r.strokes.size() == 1);
}

TEST ("hand", "random playing stays playable, and nothing is left ringing")
{
    Hand h; Recorder r;
    h.prepare (48000);
    Rng rng (3);
    int widest = 0;
    for (int i = 0; i < 100000; ++i)
    {
        const int note = 20 + static_cast<int> (rng.uniform() * 75);
        if (rng.uniform() < 0.6f) h.noteOn (0, note, rng.uniform(), r); else h.noteOff (0, note, r);
        h.advance (static_cast<int> (rng.uniform() * 9000));

        int low = 99, high = 0;
        for (int s = 0; s < kMaxStrings; ++s)
        {
            CHECK (h.fretOn (s) == r.fret[static_cast<std::size_t> (s)]); // the hand and the strings agree
            if (r.fret[static_cast<std::size_t> (s)] > 0) { low = std::min (low, r.fret[static_cast<std::size_t> (s)]); high = std::max (high, r.fret[static_cast<std::size_t> (s)]); }
        }
        widest = std::max (widest, high - low);
    }
    CHECK (widest <= kMaxStretch);
    for (int note = 0; note < 128; ++note) h.noteOff (0, note, r);
    CHECK (r.sounding() == 0);
}

TEST ("hand", "a strum strikes the held chord in order, both ways")
{
    Hand h; Recorder r;
    h.prepare (48000);
    h.setStrumMode (true);
    for (const int note : { 25, 32, 37 }) h.noteOn (0, note, 1.0f, r);
    CHECK (r.strokes.empty());
    h.strum (10, false, 0.5f, 1.0f, 0.2f, r);
    h.strum (10, true, 0.5f, 1.0f, 0.2f, r);
    CHECK (r.strokes.size() == 6);
    CHECK (r.strokes[0].string < r.strokes[1].string && r.strokes[1].string < r.strokes[2].string);
    CHECK (r.strokes[3].string == r.strokes[2].string && r.strokes[5].string == r.strokes[0].string);
    CHECK (r.strokes[0].sampleOffset == 10 && r.strokes[1].sampleOffset > 10);
}
