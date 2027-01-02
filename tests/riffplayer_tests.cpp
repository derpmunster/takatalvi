#include "AllocationCounter.h"
#include "Test.h"
#include "render/Render.h"
#include <tkt/Hand.h>
#include <tkt/RiffPlayer.h>
#include <tkt/Rng.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

// The riff player on its own: a song that these tests make up, and sinks that write down what comes.

using namespace tkt;

namespace {

Riff riffOf (const std::string& name)
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (readFile (TKT_TEST_DATA "/../../content/" + name + ".riff"), errors);
    for (const auto& e : errors) std::cout << describe (e, name) << "\n";
    return riff.value();
}

Riff textRiff (const std::string& header, const std::string& events)
{
    std::vector<TextError> errors;
    const auto riff = parseRiff ("format: 1\nname: T\nbpm: 120\n" + header + "\n\n" + events, errors);
    for (const auto& e : errors) std::cout << describe (e, "text") << "\n";
    return riff.value();
}

const char* const kRiffs[] = { "murtuma", "kiskot", "routanousu", "laukka", "jaanmurtaja", "nietos", "pyry", "vino", "syvanne", "naulain", "viima",
                               "railo", "ahtojaa", "tuisku", "halla", "lohkare", "hyrsky", "jannite", "tykky",
                               "hanki", "uhku", "jyry", "kaiku", "nuoska", "ukkonen", "viiru", "pohja",
                               "puuska", "kohva", "kide", "valkea", "ruoska", "sohjo", "kajo", "kuilu",
                               "virta", "romu", "tahko", "haka", "loimu", "louhi", "uurre", "hile",
                               "ahjo", "hukka", "riite", "tuoni", "tiera", "manala", "jotos", "korpi",
                               "vyory", "kontio", "naali", "ruska", "kaira", "salama", "usva", "halko", "airut" };

struct Got
{
    std::int64_t time = 0;
    bool isRelease = false;
    Stroke stroke; ///< of a release only the string
    bool same (const Got& o) const { return isRelease == o.isRelease && sameNote (o.stroke); }
    bool sameNote (const Stroke& s) const
    {
        return stroke.string == s.string && (isRelease || (stroke.fret == s.fret && stroke.velocity == s.velocity && stroke.art == s.art
                   && stroke.palm == s.palm && stroke.up == s.up && stroke.position == s.position && stroke.bendCents == s.bendCents));
    }
};

/** Writes down what comes, and checks what must always be true. */
struct Sink final : PerformanceSink
{
    std::vector<TimedKill> kills;
    void kill (const Kill& k) noexcept override { at (k.sampleOffset); if (keep) kills.push_back ({ clock + k.sampleOffset, k.down }); }
    std::vector<Got> got;
    std::int64_t clock = 0;
    int block = 0, last = 0, wrong = 0;
    std::uint32_t rings = 0;
    bool keep = true;

    void at (int offset) noexcept { if (offset < last || offset >= block) ++wrong; last = offset; }
    void stroke (const Stroke& s) noexcept override
    {
        at (s.sampleOffset);
        if (s.fret > kMaxFret) ++wrong;
        rings |= 1u << s.string;
        if (keep) got.push_back ({ clock + s.sampleOffset, false, s });
    }
    void release (const Release& r) noexcept override
    {
        at (r.sampleOffset);
        if (! (rings & (1u << r.string))) ++wrong; // let go of twice, or never struck
        rings &= ~(1u << r.string);
        Stroke s;
        s.string = r.string;
        if (keep) got.push_back ({ clock + r.sampleOffset, true, s });
    }
};

/** A player with a program and a song around it. */
struct Rig
{
    explicit Rig (const Riff& riff, const Riff* line = nullptr, double sampleRate = 48000)
        : rate (sampleRate), program (RiffPlayer::compile (riff, line, Tuning::guitarStandard(), Tuning::bassStandard()))
    {
        player.prepare (rate);
        player.use (program.get());
    }

    void block (int n)
    {
        for (auto* s : { &guitar, &bass }) { s->clock = time; s->block = n; s->last = 0; }
        player.process (n, bpm, beat, playing, 0.2f, guitar, bass);
        time += n;
        if (playing) beat += n * bpm / (60 * rate);
    }
    void run (std::int64_t samples, int size)
    {
        for (; samples > 0; samples -= size) block (static_cast<int> (std::min<std::int64_t> (samples, size)));
    }
    int wrong() const { return guitar.wrong + bass.wrong; }
    bool silent() const { return (guitar.rings | bass.rings) == 0; }

    double rate, bpm = 120, beat = 0;
    bool playing = false;
    std::int64_t time = 0;
    RiffPlayer::ProgramPtr program;
    RiffPlayer player;
    Sink guitar, bass;
};

/** What scheduleRiff says about one part, moved by a number of samples. */
std::vector<Got> scheduled (const Riff& riff, double rate, std::int64_t from)
{
    std::vector<Got> out;
    for (const auto& e : scheduleRiff (riff, rate, 0.2f))
    {
        Stroke s = e.stroke;
        if (e.isRelease) { s = {}; s.string = e.release.string; }
        out.push_back ({ from + e.time, e.isRelease, s });
    }
    return out;
}

/** Same events in the same order; gives how far the times are apart at most, or a million if anything else differs. */
double apart (const std::vector<Got>& a, const std::vector<Got>& b)
{
    if (a.size() != b.size()) return 1e6;
    double most = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (! a[i].same (b[i])) return 1e6;
        most = std::max (most, std::abs (static_cast<double> (a[i].time - b[i].time)));
    }
    return most;
}

std::vector<Got> strokesOf (const std::vector<Got>& all)
{
    std::vector<Got> out;
    for (const auto& g : all) if (! g.isRelease) out.push_back (g);
    return out;
}

} // namespace

//============================================================================== time
TEST ("riffplayer", "it plays what the renderer plays: same strokes, same samples, at any rate and block size")
{
    int compared = 0;
    double worst = 0;
    for (const std::string name : kRiffs)
    {
        const auto riff = riffOf ("riffs/" + name), bass = riffOf ("bass/" + name);
        const auto rounds = repeated (riff, 3), bassRounds = repeated (bass, 3); // as the renderer plays a riff again
        for (const double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
            for (const bool playing : { false, true })
            {
                std::vector<Got> first, firstBass;
                for (const int size : { 2048, 1, 16, 37, 128, 480, 1000 })
                {
                    if (rate > 50000 && size < 128) continue; // slow, and nothing new
                    Rig r (riff, &bass, rate);
                    r.bpm = riff.bpm;
                    r.playing = playing;
                    r.beat = 17.37;
                    r.player.keyDown (777, riff.root, 1); // in the first block, or some blocks ahead
                    const auto end = 777 + static_cast<std::int64_t> (2 * riff.seconds() * rate) - 100;
                    r.run (end, size);
                    for (const auto& [part, sink] : { std::pair { &rounds, &r.guitar }, std::pair { &bassRounds, &r.bass } })
                    {
                        auto want = scheduled (*part, rate, 777);
                        want.erase (std::find_if (want.begin(), want.end(), [&] (const Got& g) { return g.time >= end; }), want.end());
                        worst = std::max (worst, apart (sink->got, want));
                        compared += static_cast<int> (sink->got.size());
                    }
                    CHECK (r.wrong() == 0);
                    // Between block sizes not even one sample.
                    if (first.empty()) { first = r.guitar.got; firstBass = r.bass.got; }
                    CHECK (apart (first, r.guitar.got) == 0 && apart (firstBass, r.bass.got) == 0);
                }
            }
    }
    std::cout << "    " << compared << " strokes and releases compared\n";
    CHECK_NEAR ("furthest from scheduleRiff, samples", worst, 0, 1);
}

TEST ("riffplayer", "the kill switch goes with the riff, every time round, and comes up when the riff is let go")
{
    int compared = 0;
    for (const std::string name : { "virta" })
    {
        const auto riff = riffOf ("riffs/" + name);
        CHECK (! riff.kills.empty());
        const auto want = scheduleKills (repeated (riff, 3), 48000);
        for (const int size : { 1, 128, 1000 })
        {
            Rig r (riff);
            r.bpm = riff.bpm;
            r.player.keyDown (777, riff.root, 1);
            r.run (777 + static_cast<std::int64_t> (2.5 * riff.seconds() * 48000), size);
            const auto& got = r.guitar.kills;
            CHECK (got.size() > 2 * riff.kills.size() && got.size() <= want.size() && r.bass.kills.empty() && r.wrong() == 0);
            for (std::size_t i = 0; i < std::min (got.size(), want.size()); ++i, ++compared)
                CHECK (got[i].down == want[i].down && std::abs (got[i].time - 777 - want[i].time) <= 1);
        }
        // Let go in the middle of a cut.
        Rig r (riff);
        r.bpm = riff.bpm;
        r.player.keyDown (0, riff.root, 1);
        r.run (scheduleKills (riff, 48000).front().time + 200, 100);
        CHECK (r.guitar.kills.size() == 1 && r.guitar.kills.back().down);
        r.player.keyUp (0, riff.root);
        r.run (1000, 100);
        CHECK (r.guitar.kills.size() == 2 && ! r.guitar.kills.back().down && r.silent());
    }
    std::cout << "    " << compared << " moves compared\n";
}

TEST ("riffplayer", "a hundred times round without drift, and every time the same")
{
    for (const std::string name : kRiffs)
        for (const bool playing : { false, true })
        {
            const auto riff = riffOf ("riffs/" + name);
            const auto once = strokesOf (scheduled (riff, 44100, 0));
            Rig r (riff, nullptr, 44100);
            r.bpm = riff.bpm;
            r.playing = playing;
            r.beat = 1000.1;
            r.player.keyDown (5, riff.root, 1);
            r.run (static_cast<std::int64_t> (100 * riff.seconds() * r.rate), 512);
            const auto played = strokesOf (r.guitar.got);
            double most = 0;
            bool same = played.size() == 100 * once.size();
            for (std::size_t i = 0; i < played.size() && same; ++i)
            {
                const auto& e = riff.events[i % once.size()];
                const double want = 5 + (static_cast<double> (i / once.size()) * riff.seconds() + e.start * riff.secondsPerBeat()) * r.rate;
                same = played[i].sameNote (once[i % once.size()].stroke);
                most = std::max (most, std::abs (static_cast<double> (played[i].time) - want));
            }
            CHECK (same && r.wrong() == 0);
            const auto what = name + (playing ? ", with the song" : ", without") + ", worst of " + std::to_string (played.size()) + " strokes, samples";
            CHECK_NEAR (what, most, 0, 1);
        }
}

TEST ("riffplayer", "a tempo that moves takes the riff along: each stroke on its beat, none lost, none twice")
{
    const auto riff = riffOf ("riffs/routanousu"); // its beat is an eighth
    const auto once = strokesOf (scheduled (riff, 48000, 0));
    for (const bool playing : { true, false })
        for (const int size : { 64, 1000, 2048 })
        {
            Rig r (riff);
            r.playing = playing;
            r.beat = 3.3;
            Rng rng (6);
            double quarters = 0; // the song's own count since the key
            std::vector<std::pair<double, double>> places; // quarter notes at the first sample of each block, and a sample
            r.player.keyDown (0, riff.root, 1);
            for (int i = 0; i < 2000000 / size; ++i)
            {
                if (rng.uniform() < 0.3f) r.bpm = 60 + 180 * static_cast<double> (rng.uniform());
                places.push_back ({ quarters, r.bpm / (60 * r.rate) });
                r.block (size);
                quarters += size * r.bpm / (60 * r.rate);
            }
            const auto played = strokesOf (r.guitar.got);
            double most = 0;
            bool same = played.size() > once.size();
            for (std::size_t i = 0; i < played.size() && same; ++i)
            {
                same = played[i].sameNote (once[i % once.size()].stroke);
                const double want = static_cast<double> (i / once.size()) * 48 + riff.events[i % once.size()].start / 2;
                const auto [from, step] = places[static_cast<std::size_t> (played[i].time / size)];
                most = std::max (most, std::abs (from + static_cast<double> (played[i].time % size) * step - want) / step);
            }
            CHECK (same && r.wrong() == 0);
            const auto what = std::string (playing ? "with the song" : "without") + ", blocks of " + std::to_string (size) + ", worst of " + std::to_string (played.size()) + " strokes, samples";
            CHECK_NEAR (what, most, 0, 1);
        }

    // A host that tells the new tempo a block too late, or counts in coarse steps: still each stroke once and in order.
    for (const bool coarse : { false, true })
    {
        Rig r (riff);
        r.playing = true;
        Rng rng (8);
        double real = 50, tempo = 120;
        r.player.keyDown (0, riff.root, 1);
        for (int i = 0; i < 2000; ++i)
        {
            r.bpm = tempo;
            if (rng.uniform() < 0.2f) tempo = 60 + 180 * static_cast<double> (rng.uniform());
            r.beat = coarse ? std::floor (real * 96) / 96 : real;
            r.block (256);
            real += 256 * tempo / (60 * r.rate);
        }
        const auto got = strokesOf (r.guitar.got);
        bool same = got.size() > 20;
        for (std::size_t i = 0; i < got.size() && same; ++i) same = got[i].sameNote (once[i % once.size()].stroke);
        CHECK (same && r.wrong() == 0);
    }
}

TEST ("riffplayer", "the song stops, starts, jumps and loops under a held key")
{
    const auto riff = riffOf ("riffs/murtuma"); // 32 quarter notes
    const auto bass = riffOf ("bass/murtuma");
    const auto once = strokesOf (scheduled (riff, 48000, 0));
    const auto isSequence = [&] (const std::vector<Got>& got)
    {
        bool same = ! got.empty();
        for (std::size_t i = 0; i < got.size() && same; ++i) same = got[i].sameNote (once[i % once.size()].stroke);
        return same;
    };
    const auto begin = [&] (Rig& r)
    {
        r.bpm = riff.bpm;
        r.playing = true;
        r.beat = 8;
        r.player.keyDown (0, riff.root, 1);
    };

    {
        // Stop and start again, there and elsewhere: the riff does not notice.
        Rig still (riff, &bass), r (riff, &bass);
        begin (still);
        begin (r);
        still.run (48000 * 30, 300);
        for (int i = 0; i < 30; ++i)
        {
            r.playing = i % 3 != 1;
            if (i % 6 == 2) r.beat = 1000.77 + i;
            r.run (48000, 300);
        }
        CHECK (apart (r.guitar.got, still.guitar.got) <= 1 && apart (r.bass.got, still.bass.got) <= 1 && r.wrong() == 0);
    }
    {
        // A loop as long as the riff, or twice: it does not notice either.
        Rig still (riff, &bass), r (riff, &bass);
        begin (still);
        begin (r);
        const int samples = static_cast<int> (std::lround (32 * 60 / riff.bpm * 48000)); // not a whole number: the song's beats decide
        still.run (samples * 5LL, 256);
        for (int i = 0; i < 5; ++i)
        {
            r.run (samples, 256);
            r.beat -= i == 2 ? 0 : 32;
        }
        CHECK (apart (r.guitar.got, still.guitar.got) <= 1 && r.wrong() == 0);
    }
    {
        // A loop of the first half: every time the first half, from its first stroke, and nothing rings across.
        Rig r (riff, &bass);
        begin (r);
        const int samples = 480000 * 16 / 135; // 16 quarter notes at 108 bpm are 426666.67 samples
        std::vector<Got> pass, passBass;
        for (int i = 0; i < 6; ++i)
        {
            r.beat = 8;
            r.guitar.got.clear();
            r.bass.got.clear();
            r.run (samples * 15 / 2, 500);
            auto got = r.guitar.got;
            while (! got.empty() && got.front().isRelease && got.front().time == r.time - samples * 15 / 2) got.erase (got.begin()); // let go of at the jump
            for (auto& g : got) g.time -= r.time;
            if (i == 0) pass = got;
            CHECK (! got.empty() && got.front().sameNote (once[0].stroke) && got.front().time == -(samples * 15 / 2) && apart (got, pass) == 0);
        }
        CHECK (r.wrong() == 0);
    }
    {
        // Jumps to anywhere, back and forth: the place in the riff is always the song's, and every string is let go first.
        Rig r (riff, &bass);
        begin (r);
        r.block (64);
        Rng rng (4);
        double worst = 0;
        for (int i = 0; i < 3000; ++i)
        {
            const double from = r.beat;
            r.beat = 100 * static_cast<double> (rng.uniform());
            const auto before = r.guitar.got.size();
            const bool jumps = std::abs (std::remainder (r.beat - from, 32)) > 0.1;
            const double beat = r.beat;
            const auto time = r.time;
            r.run (200 + static_cast<int> (rng.uniform() * 40000), 1 + static_cast<int> (rng.uniform() * 1024));
            if (! jumps) continue;
            for (auto k = before; k < r.guitar.got.size(); ++k)
            {
                const auto& g = r.guitar.got[k];
                if (g.isRelease) continue;
                // Where in the riff is this stroke, by the song's count? The nearest event there must be it.
                double place = std::fmod (beat - 8 + static_cast<double> (g.time - time) * r.bpm / (60 * r.rate) + 64, 32);
                double nearest = 1e9;
                for (const auto& e : riff.events)
                    if (e.string == g.stroke.string && e.fret == g.stroke.fret)
                        nearest = std::min (nearest, std::abs (std::remainder (e.start - place, 32)));
                worst = std::max (worst, nearest / (r.bpm / (60 * r.rate)));
            }
        }
        r.player.allKeysUp (0);
        r.block (64);
        CHECK (r.wrong() == 0 && r.silent());
        CHECK_NEAR ("3000 jumps, worst stroke off its place in the song, samples", worst, 0, 1);
    }
    Rig r (riff);
    begin (r);
    r.run (48000 * 40, 512);
    CHECK (isSequence (strokesOf (r.guitar.got)));
}

//============================================================================== keys
TEST ("riffplayer", "every riff in every key: on the board, one hand, one octave for the whole riff")
{
    struct Count final : PerformanceSink
    {
        int strokes = 0, releases = 0;
        void stroke (const Stroke&) noexcept override { ++strokes; }
        void release (const Release&) noexcept override { ++releases; }
    };
    for (const std::string name : kRiffs)
    {
        const auto riff = riffOf ("riffs/" + name), bass = riffOf ("bass/" + name);
        for (const bool drop : { false, true })
        {
            const auto tuning = drop ? Tuning::guitarDrop() : Tuning::guitarStandard(), low = Tuning::bassStandard();
            const auto program = RiffPlayer::compile (riff, &bass, tuning, low);
            RiffPlayer player;
            player.prepare (48000);
            player.use (program.get());
            int unison = 0, widest = 0, withRoom = 0;
            for (int key = 0; key < 128; ++key)
            {
                Sink g, b;
                g.block = b.block = 1 << 30;
                player.reset();
                player.keyDown (0, key, 1);
                player.process (static_cast<int> (riff.seconds() * 48000) - 10, riff.bpm, 0, false, 0.2f, g, b);

                int octave[2] = { 99, 99 };
                bool right = g.wrong == 0 && b.wrong == 0;
                for (const auto& [part, sink, strings, which] : { std::tuple { &riff, &g, &tuning, 0 }, std::tuple { &bass, &b, &low, 1 } })
                {
                    const auto strokes = strokesOf (sink->got);
                    right = right && strokes.size() == part->events.size();
                    if (! right) break;
                    std::map<std::int64_t, std::vector<std::size_t>> chords;
                    for (std::size_t i = 0; i < strokes.size(); ++i)
                    {
                        const auto& e = part->events[i];
                        const auto& s = strokes[i].stroke;
                        const int moved = strings->midi[s.string] + s.fret - part->tuning.midi[static_cast<std::size_t> (e.string)] - e.fret - (key - riff.root);
                        if (octave[which] == 99) octave[which] = moved;
                        right = right && s.string == e.string && s.fret <= kMaxFret && moved == octave[which] && moved % 12 == 0;
                        chords[strokes[i].time].push_back (i);
                    }
                    for (const auto& [time, chord] : chords)
                    {
                        int least = 99, most = 0;
                        std::uint32_t used = 0;
                        for (const auto i : chord)
                        {
                            const auto& s = strokes[i].stroke;
                            right = right && (used & (1u << s.string)) == 0;
                            used |= 1u << s.string;
                            if (s.fret > 0) { least = std::min<int> (least, s.fret); most = std::max<int> (most, s.fret); }
                        }
                        if (most > 0) widest = std::max (widest, most - least);
                    }
                }
                CHECK (right);
                // The key itself sounds wherever the instrument has room for the riff there: a riff at home on a higher
                // string has none for the lowest keys.
                const bool room = std::all_of (riff.events.begin(), riff.events.end(), [&] (const auto& e)
                {
                    const int fret = riff.tuning.midi[static_cast<std::size_t> (e.string)] + e.fret + key - riff.root - tuning.midi[static_cast<std::size_t> (e.string)];
                    return fret >= 0 && fret <= kMaxFret;
                });
                if (room) CHECK (octave[0] == 0);
                withRoom += room;
                unison += octave[0] == octave[1];

                // And the hand that will play it never has to let go of a note to reach the next.
                Hand hand;
                hand.prepare (48000);
                hand.setTuning (tuning);
                Count played;
                for (const auto& e : g.got)
                    if (e.isRelease) hand.perform (Release { 0, e.stroke.string }, played); else hand.perform (e.stroke, played);
                CHECK (played.strokes + played.releases == static_cast<int> (g.got.size()));
            }
            std::cout << "    " << name << (drop ? ", dropped string" : "") << ": widest stretch " << widest << " frets, bass in the guitar's octave in " << unison << " of 128 keys\n";
            CHECK (widest <= kMaxStretch && withRoom >= 8);
        }
    }
}

TEST ("riffplayer", "riffs that are wider than a key leaves room for, and other tunings")
{
    const auto play = [] (const Riff& riff, int key, const Tuning& tuning)
    {
        const auto program = RiffPlayer::compile (riff, nullptr, tuning, Tuning::bassStandard());
        RiffPlayer player;
        player.prepare (48000);
        player.use (program.get());
        Sink g, b;
        g.block = 1 << 30;
        player.keyDown (0, key, 1);
        player.process (static_cast<int> (riff.seconds() * 48000) - 1, riff.bpm, 0, false, 0.2f, g, b);
        CHECK (g.wrong == 0);
        return strokesOf (g.got);
    };
    const auto standard = Tuning::guitarStandard();
    // 0 to 20 on one string: no octave has room for all of it in most keys. Two notes that sound together stay together.
    const auto wide = textRiff ("type: solo\nmeter: 4/4\nbars: 1\ntuning: standard\nroot: E4", "1.1.0 1 0 d 0 1 0.5\n1.2.0 1 20 d 0 1 0.5\n1.2.0 2 18 d 0 1 0.5\n1.3.0 1 24 d 0 1 0.5\n1.4.0 1 12 d 0 1 0.5\n");
    // A drone under a chord up the neck: open strings fit any hand, fretted ones do not.
    const auto drone = textRiff ("type: riff\nmeter: 4/4\nbars: 1\ntuning: standard\nroot: C#1", "1.1.0 9 0 d 0 4 0.5\n1.2.0 7 12 d 0 1 0.5\n1.2.0 6 14 d 0 1 0.5\n1.3.0 7 10 d 0 1 0.5\n");
    bool right = true;
    int widest = 0;
    for (int key = 0; key < 128; ++key)
    {
        const auto a = play (wide, key, standard);
        right = right && a.size() == 5 && a[2].stroke.fret + 2 == a[1].stroke.fret;
        for (std::size_t i = 0; i < a.size(); ++i) right = right && (a[i].stroke.fret - wide.events[i].fret - (key - 64)) % 12 == 0;
        const auto d = play (drone, key, standard);
        right = right && d.size() == 4;
        int low = 99, high = 0;
        for (const auto& s : d)
            if (s.stroke.fret > 0) { low = std::min<int> (low, s.stroke.fret); high = std::max<int> (high, s.stroke.fret); }
        widest = std::max (widest, high - low);
        for (std::size_t i = 0; i < d.size(); ++i) right = right && (d[i].stroke.fret - drone.events[i].fret - (key - 25)) % 12 == 0;
    }
    CHECK (right);
    std::cout << "    a drone under chords, widest stretch in any key: " << widest << " frets\n";
    CHECK (widest <= kMaxStretch);

    // Instruments strung otherwise sound the same notes: a dropped string, seven strings, all of it a tone down.
    const auto riff = riffOf ("riffs/routanousu");
    auto down = standard, seven = standard;
    for (auto& m : down.midi) m -= 2;
    seven.strings = 7; // the riff's lowest two strings are not there
    for (const auto& t : { Tuning::guitarDrop(), down })
    {
        const auto got = play (riff, riff.root, t);
        bool same = got.size() == riff.events.size();
        for (std::size_t i = 0; i < got.size() && same; ++i)
            same = t.midi[got[i].stroke.string] + got[i].stroke.fret == riff.tuning.midi[static_cast<std::size_t> (riff.events[i].string)] + riff.events[i].fret;
        CHECK (same);
    }
    CHECK (! play (riff, riff.root, seven).empty());

    // A bass line of half the length is played twice, and one in the riff's 12/8 keeps the time of its eighths.
    const auto four = textRiff ("type: riff\nmeter: 12/8\nbars: 2\ntuning: standard\nroot: C#1", "1.1.0 9 0 d 0.5 1 0.5\n");
    const auto two = textRiff ("type: bass\nmeter: 12/8\nbars: 1\ntuning: standard\nroot: C#1", "1.1.0 5 2 d 0 1 0.5\n1.7.0 5 3 d 0 6 0.5\n");
    Rig r (four, &two);
    r.player.keyDown (0, 25, 1);
    r.run (48000 * 12, 512); // two rounds of 24 eighths at a quarter second
    std::vector<std::int64_t> times;
    for (const auto& g : strokesOf (r.bass.got)) times.push_back (g.time);
    CHECK ((times == std::vector<std::int64_t> { 0, 72000, 144000, 216000, 288000, 360000, 432000, 504000 }));
    // Its last note runs into the first of the next time round, which takes the string over: no release between them.
    CHECK (std::count_if (r.bass.got.begin(), r.bass.got.end(), [] (const Got& g) { return g.isRelease; }) == 4);
}

TEST ("riffplayer", "keys: the last one held counts, a new one starts the riff at once, and letting go stops it")
{
    const auto riff = riffOf ("riffs/murtuma");
    for (const int size : { 1, 64, 2048 })
    {
        Rig r (riff);
        r.bpm = riff.bpm;
        CHECK (! r.player.isPlaying() && r.player.position() < 0);
        const auto to = [&] (std::int64_t time) { r.run (time - r.time, size); };
        // Every call comes before the block that holds its moment, as from a host.
        const auto when = [&] (std::int64_t time) { to (time / size * size); return static_cast<int> (time - r.time); };

        r.player.keyDown (when (1000), 25, 1);
        r.player.keyDown (when (31000), 30, 1);     // while the first is held
        r.player.keyUp (when (50000), 25);          // does not matter any more
        r.player.keyDown (when (90000), 27, 1);
        r.player.keyUp (when (100000), 27);         // back to 30, in the same place
        r.player.keyUp (when (200000), 30);
        to (250048);
        const auto& got = r.guitar.got;
        CHECK (r.wrong() == 0 && r.silent() && ! r.player.isPlaying() && r.player.position() < 0);
        const auto firstFrom = [&] (std::int64_t time) { return *std::find_if (got.begin(), got.end(), [&] (const Got& g) { return ! g.isRelease && g.time >= time; }); };
        CHECK (got.front().time == 1000 && got.front().stroke.fret == 0);
        CHECK (firstFrom (31000).time == 31001 && firstFrom (31000).stroke.fret == 5);
        CHECK (firstFrom (90000).time == 90001 && firstFrom (90000).stroke.fret == 2);
        CHECK (got.back().isRelease && got.back().time == 200000);
        // After the key at 100000 the riff goes on: strokes lie where they would have for the key at 90000.
        std::vector<Got> want;
        for (const auto& g : scheduled (riff, 48000, 90001))
            if (! g.isRelease && g.time >= 100000 && g.time < 200000) want.push_back (g);
        auto after = strokesOf (got);
        after.erase (after.begin(), std::find_if (after.begin(), after.end(), [] (const Got& g) { return g.time >= 100000; }));
        CHECK (after.size() == want.size());
        for (std::size_t i = 0; i < std::min (after.size(), want.size()); ++i)
            CHECK (std::abs (after[i].time - want[i].time) <= 1 && after[i].stroke.fret == want[i].stroke.fret + 5);
    }

    // The velocity only leans on the accents, and 1 leaves them as they are.
    const auto loudest = [&] (float velocity)
    {
        Rig r (riff);
        r.player.keyDown (0, 25, velocity);
        r.run (48000, 512);
        return static_cast<double> (r.guitar.got.front().stroke.velocity);
    };
    const double full = static_cast<double> (0.5f + 0.5f * riff.events.front().accent);
    CHECK_NEAR ("first stroke, key at 1", loudest (1), full, 0);
    CHECK_NEAR ("first stroke, key at 0", loudest (0), full - 0.1, 0.05);

    // A key let go in the sample in which it came, and one pressed again before it was let go.
    Rig r (riff);
    r.player.keyDown (10, 25, 1);
    r.player.keyUp (10, 25);
    r.block (512);
    CHECK (r.silent() && ! r.player.isPlaying());
    r.player.keyDown (0, 25, 1);
    r.player.keyDown (100, 25, 1);
    r.player.keyUp (200, 25);
    r.block (512);
    CHECK (r.silent() && ! r.player.isPlaying() && r.wrong() == 0);

    // The place that the window shows is in the riff's own beats.
    const auto twelve = riffOf ("riffs/routanousu");
    Rig w (twelve);
    w.player.keyDown (0, 25, 1);
    w.bpm = 120;
    w.run (48000, 480);
    CHECK_NEAR ("position after a second at 120, in eighths", w.player.position(), 4, 1e-9);
    w.run (48000 * 24, 480);
    CHECK_NEAR ("and one time round later", w.player.position(), 4, 1e-6);
}

TEST ("riffplayer", "another riff, or none, under a held key")
{
    const auto a = riffOf ("riffs/murtuma"), b = riffOf ("riffs/kiskot");
    Rig r (a);
    const auto second = RiffPlayer::compile (b, nullptr, Tuning::guitarStandard(), Tuning::bassStandard());
    r.player.keyDown (0, 25, 1);
    r.run (48000, 480);
    r.player.use (r.program.get()); // the same one: nothing happens
    r.block (480);
    CHECK_NEAR ("the same riff again: the place goes on", r.player.position(), 2.02, 1e-9);

    r.player.use (second.get());
    r.program.reset(); // from here on the first one is gone
    const auto from = r.time;
    r.run (48000, 480);
    const auto first = std::find_if (r.guitar.got.begin(), r.guitar.got.end(), [&] (const Got& g) { return g.time >= from && ! g.isRelease; });
    CHECK (first != r.guitar.got.end() && first->time == from && first->stroke.velocity == 0.5f + 0.5f * b.events.front().accent);

    r.player.use (nullptr);
    r.block (480);
    CHECK (r.silent() && ! r.player.isPlaying() && r.player.position() < 0);
    r.player.use (second.get());
    r.block (480);
    CHECK (r.player.isPlaying() && ! r.silent());
    r.player.keyUp (0, 25);
    r.block (480);
    CHECK (r.silent() && r.wrong() == 0);
}

//============================================================================== rules
TEST ("riffplayer", "random keys, tempos, jumps, loops and riffs: nothing hangs, nothing is let go twice, no allocation")
{
    std::vector<RiffPlayer::ProgramPtr> programs;
    for (const std::string name : kRiffs)
    {
        const auto riff = riffOf ("riffs/" + name), bass = riffOf ("bass/" + name);
        programs.push_back (RiffPlayer::compile (riff, &bass, Tuning::guitarStandard(), Tuning::bassStandard()));
    }
    const auto tiny = textRiff ("type: riff\nmeter: 1/16\nbars: 1\ntuning: standard\nroot: C#1", "1.1.0 9 0 d 0.5 0.5 0.5\n1.1.480 9 1 u 0.5 0.5 0.5\n");
    programs.push_back (RiffPlayer::compile (tiny, nullptr, Tuning::guitarStandard(), Tuning::bassStandard()));

    Rig r (tiny);
    r.guitar.keep = r.bass.keep = false;
    Rng rng (77);
    int count = 0, hung = 0;
    std::int64_t blocks = 0;
    {
        const AllocationCounter counter;
        for (int turn = 0; turn < 300; ++turn)
        {
            for (int i = 0; i < 300; ++i, ++blocks)
            {
                const int n = 1 + static_cast<int> (rng.uniform() * (rng.uniform() < 0.5f ? 64 : 2048));
                const auto offset = [&] { return static_cast<int> (rng.uniform() * static_cast<float> (n) * 1.2f) - 2; }; // some too early, some for later
                const int calls = rng.uniform() < 0.02f ? 700 : static_cast<int> (rng.uniform() * 3);
                for (int k = 0; k < calls; ++k)
                {
                    const float what = rng.uniform();
                    const int note = static_cast<int> (rng.uniform() * 140) - 5;
                    if (what < 0.3f) r.player.keyDown (offset(), note, rng.uniform());
                    else if (what < 0.6f) r.player.keyUp (offset(), note);
                    else if (what < 0.61f) r.player.allKeysUp (offset());
                    else if (what < 0.65f) r.player.use (rng.uniform() < 0.2f ? nullptr : programs[static_cast<std::size_t> (rng.uniform() * 4)].get());
                    else if (what < 0.7f) r.playing = ! r.playing;
                    else if (what < 0.75f) r.beat = 200 * static_cast<double> (rng.uniform()) - 50;
                    else if (what < 0.8f) r.bpm = 20 + 400 * static_cast<double> (rng.uniform());
                    else if (what < 0.81f) r.bpm = what < 0.803f ? 0 : what < 0.806f ? -5 : std::numeric_limits<double>::quiet_NaN();
                }
                if (! std::isfinite (r.beat)) r.beat = 0;
                r.block (n);
                if (! (r.bpm > 0)) { r.bpm = 120; r.beat = 0; }
            }
            r.player.allKeysUp (4000); // after everything that still waits
            for (int i = 0; i < 4; ++i) r.block (2048);
            hung += ! r.silent() || r.player.isPlaying();
        }
        count = counter.count();
    }
    std::cout << "    " << blocks << " blocks\n";
    CHECK_NEAR ("strings that hang after the last key", hung, 0, 0);
    CHECK_NEAR ("releases without a note, times out of order, frets off the board", r.wrong(), 0, 0);
    CHECK_NEAR ("allocations", count, 0, 0);
}
