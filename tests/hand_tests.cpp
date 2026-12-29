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
    void bend (const Bend& b) noexcept override { bends.push_back (b); }
    int sounding() const { return static_cast<int> (std::count_if (fret.begin(), fret.end(), [] (int f) { return f >= 0; })); }
    std::array<int, kMaxStrings> fret = { -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    std::vector<Stroke> strokes;
    std::vector<Bend> bends;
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
        const int note = 20 + static_cast<int> (rng.uniform() * 100); // key switches too
        if (rng.uniform() < 0.1f) h.sustain (0, rng.uniform() < 0.5f, r);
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
    h.sustain (0, false, r);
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

TEST ("hand", "the sustain pedal holds let-go notes until it comes up")
{
    Hand h; Recorder r;
    h.prepare (48000);
    h.noteOn (0, 25, 1.0f, r);
    h.noteOn (0, 40, 1.0f, r);
    h.sustain (0, true, r);
    h.noteOff (0, 25, r);
    CHECK (r.sounding() == 2);
    h.noteOn (0, 25, 1.0f, r); // again while it rings: the same string, not another
    CHECK (r.sounding() == 2 && r.strokes.back().string == r.strokes.front().string);
    h.noteOff (0, 25, r);
    h.sustain (0, false, r);
    CHECK (r.sounding() == 1); // the key that is still down
    h.noteOff (0, 40, r);
    CHECK (r.sounding() == 0);
}

TEST ("hand", "velocity goes from tight mute to open accent, and the mod wheel tightens")
{
    Hand h; Recorder r;
    h.prepare (48000);
    float lastPalm = 1.1f, lastVelocity = 0;
    for (const float v : { 0.1f, 0.4f, 0.55f, 0.7f, 0.85f, 1.0f })
    {
        h.noteOn (0, 25, v, r);
        const auto& s = r.strokes.back();
        CHECK (s.palm <= lastPalm && s.velocity > lastVelocity);
        lastPalm = s.palm;
        lastVelocity = s.velocity;
    }
    CHECK (r.strokes[1].palm == 1.0f && lastPalm == 0.0f && lastVelocity == 1.0f && r.strokes[0].velocity >= 0.5f);

    h.setPalmWheel (0.5f);
    h.noteOn (0, 25, 1.0f, r);
    CHECK (r.strokes.back().palm == 0.5f && r.strokes.back().art == Articulation::PalmMute);
    h.setPalmWheel (1.0f);
    h.noteOn (0, 25, 0.7f, r);
    CHECK (r.strokes.back().palm == 1.0f);
}

TEST ("hand", "the pitch wheel bends new strokes, and key switches choose how they are played")
{
    Hand h; Recorder r;
    h.prepare (48000);
    h.setBend (-150);
    h.noteOn (0, 25, 1.0f, r);
    CHECK (r.strokes.back().bendCents == -150);
    h.setBend (0);
    h.noteOn (0, Hand::kFirstSwitch + static_cast<int> (Articulation::PinchHarmonic), 1.0f, r);
    h.noteOn (0, 30, 0.3f, r);
    CHECK (r.strokes.back().art == Articulation::PinchHarmonic && r.strokes.back().palm == 0.0f && r.strokes.back().bendCents == 0);
    h.noteOff (0, Hand::kFirstSwitch + static_cast<int> (Articulation::PinchHarmonic), r);
    h.noteOn (0, 30, 0.3f, r);
    CHECK (r.strokes.back().art == Articulation::PalmMute);

    const auto before = r.strokes.size();
    h.noteOn (0, Hand::kStrumUp, 1.0f, r);
    CHECK (r.strokes.size() == before + static_cast<std::size_t> (r.sounding()) && r.strokes.back().up);
}

TEST ("hand", "two notes on one key are told apart by their ids, and a slide finds its own string")
{
    Hand h; Recorder r;
    h.prepare (48000);
    NoteTouch first, second;
    first.id = 200;
    second.id = 201;
    second.cents = 30;
    h.noteOn (0, 45, 1.0f, r, first);
    const int a = r.strokes.back().string;
    h.bend (0, 200, 250, r);
    CHECK (r.bends.size() == 1 && r.bends[0].string == a && r.bends[0].cents == 250);
    h.noteOn (0, 45, 1.0f, r, second);
    const int b = r.strokes.back().string;
    CHECK (a != b && r.sounding() == 2 && r.bends.back().string == b && r.bends.back().cents == 30);
    h.noteOff (0, 200, r);
    CHECK (r.fret[static_cast<std::size_t> (a)] < 0 && r.fret[static_cast<std::size_t> (b)] >= 0);
    h.bend (0, 200, 100, r); // gone
    CHECK (r.bends.size() == 2);
    h.noteOff (0, 45, r);    // no key of that number is down
    CHECK (r.sounding() == 1);
    h.noteOff (0, 201, r);
    CHECK (r.sounding() == 0);
}

TEST ("hand", "a note's own palm and picking place, and nothing when it says nothing")
{
    Hand h; Recorder r;
    h.prepare (48000);
    h.setPickPosition (0.2f);
    const auto play = [&] (float palm, float position)
    {
        NoteTouch t;
        t.palm = palm;
        t.position = position;
        h.noteOn (0, 25, 100.0f / 127.0f, r, t);
        return r.strokes.back();
    };
    h.noteOn (0, 25, 100.0f / 127.0f, r);
    const auto usual = r.strokes.back(), same = play (0, 0);
    CHECK (usual.palm == same.palm && usual.position == same.position && r.bends.empty());
    CHECK (play (1, 0).palm == 1.0f && play (-1, 0).palm == 0.0f && play (-1, 0).art == Articulation::Open);
    CHECK (play (0.5f, 0).palm > usual.palm && play (-0.5f, 0).palm < usual.palm);
    CHECK (play (0, 1).position == 1.0f && play (0, -1).position == 0.0f && play (0, 0.5f).position > 0.2f);
}
