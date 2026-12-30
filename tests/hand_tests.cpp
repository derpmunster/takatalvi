#include "Test.h"
#include <tkt/Hand.h>
#include <tkt/Rng.h>
#include <algorithm>
#include <tuple>
#include <utility>
#include <vector>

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

TEST ("hand", "a note's own technique, for itself alone, and a hammer-on, pull-off or slide on the string of the note that is held")
{
    Hand h; Recorder r;
    h.prepare (48000);
    const auto play = [&] (int id, int note, Articulation art)
    {
        NoteTouch t;
        t.id = id;
        t.technique = static_cast<int> (art);
        h.noteOn (0, note, 0.9f, r, t);
        return r.strokes.back();
    };
    for (int i = 0; i <= static_cast<int> (Articulation::Scrape); ++i)
    {
        const auto s = play (200, 30, static_cast<Articulation> (i));
        CHECK (s.art == static_cast<Articulation> (i) && s.palm == (s.art == Articulation::PalmMute ? 1.0f : 0.0f));
        h.noteOff (0, 200, r);
        h.noteOn (0, 30, 0.9f, r);
        CHECK (r.strokes.back().art == Articulation::Open);
        h.noteOff (0, 30, r);
    }
    // The note says more than the key that is held.
    h.noteOn (0, Hand::kFirstSwitch + static_cast<int> (Articulation::Scrape), 1.0f, r);
    CHECK (play (200, 30, Articulation::Vibrato).art == Articulation::Vibrato);
    h.noteOff (0, 200, r);
    h.noteOff (0, Hand::kFirstSwitch + static_cast<int> (Articulation::Scrape), r);

    for (const auto art : { Articulation::HammerOn, Articulation::PullOff, Articulation::Slide })
    {
        const int from = play (200, 41, Articulation::Open).string, other = play (201, 45, Articulation::Open).string;
        const auto s = play (202, art == Articulation::PullOff ? 40 : 43, art);
        CHECK (from != other && s.string == from && r.sounding() == 2);
        h.noteOff (0, 200, r); // its string is the next note's now
        CHECK (r.sounding() == 2);
        h.noteOff (0, 202, r);
        h.noteOff (0, 201, r);
        CHECK (r.sounding() == 0);
        CHECK (play (203, 43, art).fret + Tuning::guitarStandard().midi[r.strokes.back().string] == 43); // nothing is held, so it is picked where it lies best
        h.noteOff (0, 203, r);
    }

    // Fingered first and struck by a strum: a strum picks every string.
    h.setStrumMode (true);
    const auto before = r.strokes.size();
    for (const auto& [id, note, art] : { std::tuple { 200, 25, Articulation::Open }, { 201, 32, Articulation::PinchHarmonic }, { 202, 37, Articulation::HammerOn } })
    {
        NoteTouch t;
        t.id = id;
        t.technique = static_cast<int> (art);
        h.noteOn (0, note, 0.9f, r, t);
    }
    CHECK (r.strokes.size() == before);
    h.strum (0, false, 1.0f, 1.0f, 0.2f, r);
    int pinched = 0, open = 0;
    for (auto i = before; i < r.strokes.size(); ++i) { pinched += r.strokes[i].art == Articulation::PinchHarmonic; open += r.strokes[i].art == Articulation::Open; }
    CHECK (r.strokes.size() == before + 3 && pinched == 1 && open == 2);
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

namespace {
std::vector<int> notes (const Recorder& r, const Tuning& t = Tuning::guitarStandard())
{
    std::vector<int> v;
    for (const auto& s : r.strokes) v.push_back (t.midi[s.string] + s.fret);
    return v;
}
}

TEST ("hand", "with nothing held a strum plays a power chord on the last root, at first the lowest string")
{
    Hand h; Recorder r;
    h.prepare (48000);
    h.strum (0, false, 1.0f, 1.0f, 0.2f, r);
    CHECK ((notes (r) == std::vector<int> { 25, 32, 37 }));
    h.endStrum (100, r);
    CHECK (r.sounding() == 0);

    // The root is the lowest note of what was held last, and stays when the keys are let go.
    for (const int n : { 41, 29, 36 }) h.noteOn (0, n, 1.0f, r);
    for (const int n : { 41, 29, 36 }) h.noteOff (0, n, r);
    r.strokes.clear();
    h.noteOn (0, Hand::kStrumDown, 1.0f, r);
    CHECK ((notes (r) == std::vector<int> { 29, 36, 41 }));
    h.noteOff (0, Hand::kStrumDown, r); // the key holds what it struck
    CHECK (r.sounding() == 0);

    // In every tuning, on every root that the instrument has: the root first, then only fifths and octaves of it.
    for (const auto& t : { Tuning::guitarStandard(), Tuning::guitarDrop() })
    {
        Hand g;
        g.prepare (48000);
        g.setTuning (t);
        int least = 9;
        for (int root = t.midi[0]; root <= t.midi[8] + kMaxFret; ++root)
        {
            Recorder c;
            g.noteOn (0, root, 1.0f, c);
            g.noteOff (0, root, c);
            c.strokes.clear();
            g.strum (0, false, 1.0f, 1.0f, 0.2f, c);
            const auto played = notes (c, t);
            CHECK (! played.empty() && played[0] == root);
            for (const int n : played) CHECK (n == root || n == root + 7 || n == root + 12);
            if (root < 70) least = std::min (least, static_cast<int> (played.size()));
            g.endStrum (0, c);
            CHECK (c.sounding() == 0);
        }
        CHECK_NEAR ("fewest strings of a power chord up to A#4", least, 3, 0);
    }
}

TEST ("hand", "on a bass that power chord is root and fifth, wherever the root lies")
{
    const auto t = Tuning::bassStandard();
    Hand h;
    h.prepare (48000);
    h.setTuning (t);
    int two = 0;
    for (int root = t.midi[0]; root <= t.midi[4] + kMaxFret; ++root)
    {
        Recorder r;
        h.setRoot (root);
        h.strum (0, false, 1.0f, 1.0f, 0.2f, r);
        const auto played = notes (r, t);
        CHECK (! played.empty() && played.size() <= 2 && played[0] == root && (played.size() == 1 || played[1] == root + 7));
        if (played.size() == 2) CHECK (r.strokes[1].string == r.strokes[0].string + 1 && r.strokes[1].fret == r.strokes[0].fret + 2);
        two += played.size() == 2;
        h.endStrum (0, r);
        CHECK (r.sounding() == 0);
    }
    CHECK_NEAR ("lowest roots that have their fifth", two, t.midi[4] + kMaxFret - 7 - t.midi[0] + 1, 0);
}

TEST ("hand", "another instrument's hand goes on with the same wheels, pedal, pick, strum mode and root, and holds nothing yet")
{
    Hand guitar, bass; Recorder r, b;
    for (auto* h : { &guitar, &bass }) h->prepare (48000);
    bass.setTuning (Tuning::bassStandard());
    guitar.setBend (-120);
    guitar.setPalmWheel (0.5f);
    guitar.setPickPosition (0.7f);
    guitar.setPalmDepth (0.0f);
    guitar.sustain (0, true, r);
    guitar.noteOn (0, 76, 1.0f, r); // higher than the bass goes
    guitar.noteOn (0, 72, 1.0f, r);
    guitar.noteOff (0, 72, r);
    guitar.perform (Stroke {}, r); // the lowest string, open
    CHECK (r.sounding() == 3);
    bass.takeOver (guitar);
    CHECK (bass.root() == 60 && b.sounding() == 0);
    guitar.leave (0, r); // the key and the pedal's string, not the one that was struck by itself
    CHECK (r.sounding() == 1 && r.fret[0] == 0);
    guitar.allNotesOff (0, r);
    CHECK (r.sounding() == 0);

    bass.noteOn (0, 28, 0.3f, b);
    CHECK (b.strokes.size() == 1 && b.strokes[0].string == 1 && b.strokes[0].fret == 0);
    CHECK (b.strokes[0].bendCents == -120.0f && std::abs (b.strokes[0].palm - 0.5f) < 1e-6f && std::abs (b.strokes[0].position - 0.7f) < 1e-6f);
    bass.noteOff (0, 28, b);
    CHECK (b.sounding() == 1); // the pedal is down
    bass.sustain (0, false, b);
    CHECK (b.sounding() == 0);
    guitar.setStrumMode (true);
    bass.takeOver (guitar);
    b.strokes.clear();
    bass.noteOn (0, 30, 1.0f, b);
    CHECK (b.strokes.empty());
}

TEST ("hand", "the root of that power chord can be chosen, until a key comes down")
{
    Hand h; Recorder r;
    h.prepare (48000);
    CHECK (h.root() == 25);
    const auto strummed = [&] { r.strokes.clear(); h.strum (0, false, 1.0f, 1.0f, 0.2f, r); h.endStrum (0, r); return notes (r); };
    h.setRoot (28);
    CHECK (h.root() == 28 && (strummed() == std::vector<int> { 28, 35, 40 }));
    for (const int none : { -1, 24, 89, 1000 }) // the instrument has not got it
    {
        h.setRoot (none);
        CHECK (h.root() == 25 && (strummed() == std::vector<int> { 25, 32, 37 }));
    }
    h.setRoot (28);
    h.noteOn (0, 31, 1.0f, r);
    h.noteOff (0, 31, r);
    CHECK (h.root() == 31 && (strummed() == std::vector<int> { 31, 38, 43 }));

    // To choose one lets nothing go, and strikes nothing.
    h.strum (0, false, 1.0f, 1.0f, 0.2f, r);
    r.strokes.clear();
    h.setRoot (26);
    CHECK (r.sounding() == 3 && r.strokes.empty());
    h.endStrum (0, r);
    CHECK (r.sounding() == 0);
}

TEST ("hand", "in strum mode keys only finger, with their own touch, and a strum strikes what is held in its direction")
{
    Hand h; Recorder r;
    h.prepare (48000);
    h.setStrumMode (true);
    h.noteOn (0, 25, 1.0f, r, { 200, 1.0f, 0, 0 });
    h.noteOn (0, 32, 1.0f, r, { 201, 0, 0, 40 });
    h.noteOn (0, 37, 1.0f, r);
    CHECK (r.strokes.empty());
    h.strum (0, false, 0.5f, 0.8f, 0.2f, r);
    CHECK ((notes (r) == std::vector<int> { 25, 32, 37 }));
    CHECK (r.strokes[0].art == Articulation::PalmMute && r.strokes[0].palm == 1.0f && r.strokes[1].palm == 0.0f);
    CHECK (r.bends.size() == 1 && r.bends[0].cents == 40.0f);
    CHECK (r.strokes[0].sampleOffset < r.strokes[1].sampleOffset && ! r.strokes[0].up);
    r.strokes.clear();
    h.strum (0, true, 0.5f, 0.8f, 0.2f, r);
    CHECK ((notes (r) == std::vector<int> { 37, 32, 25 }) && r.strokes[0].up);
    h.endStrum (0, r); // held keys keep their notes
    CHECK (r.sounding() == 3);
    h.noteOff (0, 200, r);
    h.noteOff (0, 201, r);
    h.noteOff (0, 37, r);
    CHECK (r.sounding() == 0);
}

TEST ("hand", "a key struck over a power chord that the hand played by itself takes the hand back")
{
    Hand h; Recorder r;
    h.prepare (48000);
    h.strum (0, false, 1.0f, 1.0f, 0.2f, r);
    CHECK (r.sounding() == 3);
    h.noteOn (0, 45, 1.0f, r);
    CHECK (r.sounding() == 1);
    h.noteOff (0, 45, r);
    CHECK (r.sounding() == 0);
}

TEST ("hand", "a bass that follows plays one note at a time, in its own octave")
{
    Hand h; Recorder r;
    const auto bass = Tuning::bassStandard();
    h.prepare (48000);
    h.setTuning (bass);
    Stroke how;
    for (const auto& [asked, wanted] : { std::pair { 25, 25 }, { 23, 23 }, { 16, 28 }, { 3, 27 }, { 40, 40 }, { 88, 64 } })
    {
        r.strokes.clear();
        const int string = h.follow (how, asked, r);
        CHECK (string >= 0 && notes (r, bass) == std::vector<int> { wanted });
        CHECK (r.sounding() == 1);
        h.advance (24000);
    }
    // A slide stays on its string.
    how.art = Articulation::Open;
    const int string = h.follow (how, 30, r);
    how.art = Articulation::Slide;
    CHECK (h.follow (how, 35, r) == string);
}
