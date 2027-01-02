#include "Test.h"
#include "measure/Fft.h"
#include "render/Render.h"
#include <tkt/Engine.h>
#include <tkt/Hand.h>
#include <tkt/RiffMidi.h>
#include <tkt/SixStrings.h>
#include <tkt/Rng.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <numbers>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// A riff as MIDI, played into a second engine, has to give what the riff player gives in the first.

using namespace tkt;
using What = MidiEvent::What;

namespace {

Riff riffOf (const std::string& name)
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (readFile (TKT_TEST_DATA "/../../content/" + name + ".riff"), errors);
    for (const auto& e : errors) std::cout << describe (e, name) << "\n";
    return riff.value();
}

Riff textRiff (const std::string& events, const std::string& header = "meter: 4/4\nbars: 2")
{
    std::vector<TextError> errors;
    const auto riff = parseRiff ("format: 1\nname: T\ntype: riff\nbpm: 120\ntuning: standard\nroot: C#1\n" + header + "\n\n" + events, errors);
    for (const auto& e : errors) std::cout << describe (e, "text") << "\n";
    return riff.value();
}

const char* const kRiffs[] { "riffs/murtuma", "riffs/kiskot", "riffs/routanousu",
                             "riffs/laukka", "riffs/jaanmurtaja", "riffs/nietos", "riffs/pyry", "riffs/vino", "riffs/syvanne", "riffs/naulain", "riffs/viima",
                             "riffs/railo", "riffs/ahtojaa", "riffs/tuisku", "riffs/halla", "riffs/lohkare", "riffs/hyrsky", "riffs/jannite", "riffs/tykky",
                             "riffs/hanki", "riffs/uhku", "riffs/jyry", "riffs/kaiku", "riffs/nuoska", "riffs/ukkonen", "riffs/viiru", "riffs/pohja",
                             "riffs/puuska", "riffs/kohva", "riffs/kide", "riffs/valkea", "riffs/ruoska", "riffs/sohjo", "riffs/kajo", "riffs/kuilu",
                             "riffs/virta", "riffs/romu", "riffs/tahko", "riffs/haka", "riffs/loimu", "riffs/louhi", "riffs/uurre", "riffs/hile",
                             "riffs/ahjo", "riffs/hukka", "riffs/riite", "riffs/tuoni", "riffs/tiera", "riffs/manala", "riffs/jotos", "riffs/korpi",
                             "riffs/vyory", "riffs/kontio", "riffs/naali", "riffs/ruska", "riffs/kaira", "riffs/salama", "riffs/usva", "riffs/halko", "riffs/airut" };

/** What the strings of one take got, and when each note ended. */
struct Take final : PerformanceObserver
{
    struct Hit { std::int64_t time = 0, end = -1; Stroke stroke; bool rang = false; };
    void played (Part part, std::int64_t time, const Stroke& s) noexcept override
    {
        if (part != Part::GuitarLeft) return;
        const bool rang = finish (time, s.string);
        hits.push_back ({ time, -1, s, rang });
    }
    void released (Part part, std::int64_t time, const Release& r) noexcept override { if (part == Part::GuitarLeft) finish (time, r.string); }
    /** True if the string rang until now. */
    bool finish (std::int64_t time, int string)
    {
        for (auto h = hits.rbegin(); h != hits.rend(); ++h)
            if (h->stroke.string == string) { if (h->end >= 0) return false; h->end = time; return true; }
        return false;
    }
    std::vector<Hit> hits;
    std::vector<float> sound; ///< the left side
};

constexpr double kRate = 48000;
constexpr int kBlock = 128;

std::unique_ptr<Engine> engineFor (Take& take)
{
    auto e = createEngine (Engine::Mode::Instrument);
    e->prepare (kRate, kBlock);
    e->reset (7);
    e->setObserver (&take);
    return e;
}

/** Once through the riff, held by its key. */
Take byKey (const Riff& riff)
{
    Take take;
    const auto e = engineFor (take);
    e->setRiff (&riff);
    std::vector<float> l (kBlock), r (kBlock);
    const auto length = static_cast<std::int64_t> (riff.seconds() * kRate);
    e->noteOn (0, Engine::kRiffHome, 1.0f);
    for (std::int64_t at = 0; at < length + 4800; at += kBlock)
    {
        if (at <= length && at + kBlock > length) e->noteOff (static_cast<int> (length - at), Engine::kRiffHome);
        e->process (l.data(), r.data(), kBlock, { riff.bpm, 0, false });
        take.sound.insert (take.sound.end(), l.begin(), l.end());
    }
    std::erase_if (take.hits, [&] (const auto& h) { return h.time > length + 600; }); // the next time round may have begun
    take.sound.resize (static_cast<std::size_t> (length));
    return take;
}

/** These notes as a host would play them. The wheels are read as the plugin reads them. */
Take byMidi (const RiffMidi& midi)
{
    Take take;
    const auto e = engineFor (take);
    std::vector<float> l (kBlock), r (kBlock);
    std::size_t next = 0;
    const double perTick = 60.0 / (midi.bpm * kMidiTicks) * kRate;
    const auto length = static_cast<std::int64_t> (midi.length * perTick);
    for (std::int64_t at = 0; at < length + 4800; at += kBlock)
    {
        for (; next < midi.events.size(); ++next)
        {
            const auto& m = midi.events[next];
            const auto offset = std::llround (m.tick * perTick) - at;
            if (offset >= kBlock) break;
            const int o = static_cast<int> (offset);
            switch (m.what)
            {
                case What::NoteOn:
                {
                    NoteTouch touch;
                    touch.palm = m.palm;
                    if (m.technique > 0) touch.technique = m.technique;
                    e->noteOn (o, m.key, static_cast<float> (m.value) / 127.0f, touch);
                    break;
                }
                case What::NoteOff:    e->noteOff (o, m.key); break;
                case What::ModWheel:   e->modWheel (static_cast<float> (m.value) / 127.0f, o); break;
                case What::PitchWheel: e->pitchWheel (static_cast<float> (m.value - 8192) / 8192.0f * 200.0f, o); break;
            }
        }
        e->process (l.data(), r.data(), kBlock, { midi.bpm, 0, false });
        take.sound.insert (take.sound.end(), l.begin(), l.end());
    }
    take.sound.resize (static_cast<std::size_t> (length));
    return take;
}
Take byMidi (const Riff& riff, RiffCarrier carrier = RiffCarrier::File) { return byMidi (riffToMidi (riff, carrier)); }

/** How far apart two takes sound: the mean distance of their spectra, a third of an octave at a time, wherever the
    first is within 40 dB of its loudest. In dB. Waves cannot be compared, because so much gain turns every small
    difference into another wave. */
double apartInSound (const Take& a, const Take& b)
{
    constexpr std::size_t size = 4096;
    const auto bands = [] (const Take& t, std::size_t from)
    {
        std::vector<std::complex<double>> f (size);
        for (std::size_t i = 0; i < size; ++i) f[i] = static_cast<double> (t.sound[from + i]) * (0.5 - 0.5 * std::cos (2 * std::numbers::pi * static_cast<double> (i) / size));
        measure::fft (f);
        std::vector<double> level;
        for (double low = 60; low < 9000; low *= std::exp2 (1 / 3.0))
        {
            double sum = 0;
            for (auto k = static_cast<std::size_t> (low * size / kRate); static_cast<double> (k) < low * std::exp2 (1 / 3.0) * size / kRate; ++k) sum += std::norm (f[k]);
            level.push_back (10 * std::log10 (sum + 1e-12));
        }
        return level;
    };
    std::vector<std::vector<double>> x, y;
    double loudest = -200;
    for (std::size_t at = 0; at + size <= std::min (a.sound.size(), b.sound.size()); at += size / 2)
    {
        x.push_back (bands (a, at));
        y.push_back (bands (b, at));
        for (const double v : x.back()) loudest = std::max (loudest, v);
    }
    double sum = 0;
    int n = 0;
    for (std::size_t t = 0; t < x.size(); ++t)
        for (std::size_t k = 0; k < x[t].size(); ++k)
            if (x[t][k] > loudest - 40) { sum += std::abs (x[t][k] - std::max (y[t][k], loudest - 60)); ++n; }
    return sum / n;
}

int pitchOf (const Stroke& s) { return Tuning::guitarStandard().midi[s.string] + s.fret; }
float centsOf (const Stroke& s) { return 100 * static_cast<float> (pitchOf (s)) + s.bendCents; } ///< where a bend takes it
int placesOf (int pitch)
{
    const auto t = Tuning::guitarStandard();
    return static_cast<int> (std::count_if (t.midi.begin(), t.midi.begin() + t.strings, [&] (int open) { return pitch >= open && pitch <= open + kMaxFret; }));
}
bool plain (Articulation a) { return a == Articulation::Open || a == Articulation::PalmMute; }
bool legato (Articulation a) { return a == Articulation::HammerOn || a == Articulation::PullOff || a == Articulation::Slide; }

struct Apart
{
    int notes = 0, technique = 0, otherString = 0, forced = 0, otherWay = 0, harder = 0, picked = 0, mixed = 0, pickedElsewhere = 0;
    double time = 0, end = 0, force = 0, forceRaised = 0, palm = 0, bend = 0; ///< at the most; the time in samples, the end in seconds
};

Apart compare (const std::vector<Take::Hit>& a, const std::vector<Take::Hit>& b, bool oneForAll = false)
{
    Apart d;
    CHECK (a.size() == b.size() && ! a.empty());
    for (std::size_t i = 0; i < std::min (a.size(), b.size()); ++i)
    {
        const auto &x = a[i].stroke, &y = b[i].stroke;
        ++d.notes;
        CHECK (std::abs (centsOf (x) - centsOf (y)) < 0.1f);
        d.time = std::max (d.time, std::abs (static_cast<double> (a[i].time - b[i].time)));
        if (a[i].end >= 0 && b[i].end >= 0) d.end = std::max (d.end, std::abs (static_cast<double> (a[i].end - b[i].end)) / kRate);
        else CHECK (a[i].end < 0 && b[i].end < 0);
        // Two techniques in one chord: a file has one articulation key for all that is struck at once (CONTRACTS, "A riff as MIDI").
        const bool mixed = oneForAll && std::any_of (a.begin(), a.end(), [&] (const auto& o) { return std::abs (o.time - a[i].time) < 240 && o.stroke.art != x.art; });
        d.mixed += mixed && x.art != y.art;
        d.technique += ! mixed && x.art != y.art && ! (plain (x.art) && plain (y.art));
        d.otherString += x.string != y.string;
        d.forced += x.string != y.string && placesOf (pitchOf (x)) == 1;
        d.otherWay += x.up != y.up;
        // In a file Hand takes another string rather than one that is held, so a slur goes through only where there is no other.
        const bool picked = legato (x.art) && a[i].rang && ! b[i].rang, elsewhere = oneForAll && placesOf (pitchOf (x)) > 1;
        d.picked += picked && ! elsewhere;
        d.pickedElsewhere += picked && elsewhere;
        const double more = static_cast<double> (y.velocity - x.velocity);
        if (more > 0.005) { ++d.harder; d.forceRaised = std::max (d.forceRaised, 20 * std::log10 (static_cast<double> (y.velocity / x.velocity))); }
        else d.force = std::max (d.force, std::abs (more));
        if (plain (x.art)) d.palm = std::max (d.palm, static_cast<double> (std::abs (x.palm - y.palm)));
        d.bend = std::max (d.bend, static_cast<double> (std::abs (x.bendCents - y.bendCents)));
    }
    return d;
}

void print (const std::string& name, const Apart& d)
{
    std::cout << "    " << name << ": " << d.notes << " notes. Apart at most: time " << d.time << " samples, end " << 1000 * d.end << " ms, force " << d.force << ", palm " << d.palm
              << "\n      struck harder for a light palm: " << d.harder << ", by " << d.forceRaised << " dB at most. On another string: " << d.otherString << ". Up instead of down or back: " << d.otherWay << ". Technique lost in a chord that has two: " << d.mixed << ". Picked instead of slurred: " << d.picked + d.pickedElsewhere << "\n";
}

/** What every host may ask of a list of events. */
void checkOrder (const RiffMidi& midi)
{
    std::map<int, int> down; // key to when
    int now = 0, wrong = 0, mod = 0, pitch = 8192, struck = -1, set = -1;
    for (const auto& e : midi.events)
    {
        // A host may play the wheels of one moment before or after its notes, so they have a moment of their own.
        // The kill switch may move together with a note: neither changes the other.
        const bool hand = e.what == What::ModWheel || e.what == What::PitchWheel || (e.key >= Hand::kFirstSwitch && e.key != Hand::kKill);
        if (! hand && e.key != Hand::kKill && e.what == What::NoteOn) struck = e.tick;
        wrong += hand && e.tick == struck;
        if (hand) set = e.tick;
        wrong += ! hand && e.key != Hand::kKill && e.what == What::NoteOn && set == e.tick && e.tick > 0;
        wrong += e.tick < now || e.tick > midi.length;
        now = e.tick;
        switch (e.what)
        {
            case What::NoteOn:     wrong += down.count (e.key) != 0 || e.value < 1 || e.value > 127 || e.key < 0 || e.key > 127; down[e.key] = e.tick; break;
            case What::NoteOff:    wrong += down.count (e.key) == 0 || down[e.key] >= e.tick; down.erase (e.key); break;
            case What::ModWheel:   wrong += e.value < 0 || e.value > 127; mod = e.value; break;
            case What::PitchWheel: wrong += e.value < 0 || e.value > 16383; pitch = e.value; break;
        }
    }
    wrong += ! down.empty() || mod != 0 || pitch != 8192; // nothing hangs, and the wheels are at rest again
    CHECK (wrong == 0);
}

int noteOns (const RiffMidi& m) { return static_cast<int> (std::count_if (m.events.begin(), m.events.end(), [] (const auto& e) { return e.what == What::NoteOn && e.key < Hand::kFirstSwitch; })); }

} // namespace

TEST ("riffmidi", "every riff that comes along sounds the same as notes, but for what notes cannot say")
{
    // Each riff is played four times through the whole instrument, so several riffs are played side by side.
    constexpr RiffCarrier carriers[] { RiffCarrier::File, RiffCarrier::Touch, RiffCarrier::Roll };
    struct Played { std::vector<Take::Hit> wanted, got[3]; };
    std::vector<Played> all (std::size (kRiffs));
    std::atomic<std::size_t> next { 0 };
    std::vector<std::future<void>> hands;
    for (unsigned i = 0; i < std::clamp (std::thread::hardware_concurrency(), 1u, 8u); ++i)
        hands.push_back (std::async (std::launch::async, [&]
        {
            for (std::size_t n = next++; n < all.size(); n = next++)
            {
                const auto riff = riffOf (kRiffs[n]);
                all[n].wanted = byKey (riff).hits;
                for (std::size_t c = 0; c < 3; ++c) all[n].got[c] = byMidi (riffToMidi (riff, carriers[c])).hits;
            }
        }));
    for (auto& h : hands) h.get();

    for (std::size_t n = 0; n < all.size(); ++n)
    {
        const auto* name = kRiffs[n];
        const auto riff = riffOf (name);
        for (std::size_t c = 0; c < 3; ++c)
        {
            const auto carrier = carriers[c];
            const auto midi = riffToMidi (riff, carrier);
            const auto d = compare (all[n].wanted, all[n].got[c], carrier != RiffCarrier::Roll);
            print (std::string (name) + (carrier == RiffCarrier::File ? ", file" : carrier == RiffCarrier::Touch ? ", with a touch for every note" : ", in a piano roll"), d);
            checkOrder (midi);
            CHECK (d.time == 0 && d.end < 0.012); // each release has its own small delay
            CHECK (d.force <= 0.004 && d.palm <= 0.0035); // a step of 127 is 0.004 of the force
            CHECK (d.technique == 0 && d.forced == 0 && d.picked == 0);
            // FL's message has no bends: there the note lies on the pitch where the bend ends (compare() checks the pitch).
            CHECK (d.bend == 0 || carrier == RiffCarrier::Roll);
            CHECK (d.forceRaised < 1.0 && (carrier == RiffCarrier::File || d.harder == 0));
        }
    }
}

TEST ("riffmidi", "the six-string has every note of every riff, in its key, with the same slurs, and the hand can hold it")
{
    int files = 0, notes = 0, stretched = 0;
    for (const auto* folder : { "riffs", "solos", "licks", "chords", "patterns" })
        for (const auto& f : std::filesystem::directory_iterator (TKT_TEST_DATA "/../../content/" + std::string (folder)))
        {
            if (f.path().extension() != ".riff") continue;
            const auto nine = riffOf (std::string (folder) + "/" + f.path().stem().string());
            const auto six = onSixStrings (nine);
            if (nine.type == "bass") { CHECK (six.tuning.strings == nine.tuning.strings && six.events.size() == nine.events.size()); continue; }
            ++files;
            CHECK (six.tuning.strings == 6 && six.events.size() == nine.events.size() && six.root == nine.root);
            bool good = true;
            for (std::size_t i = 0; i < std::min (six.events.size(), nine.events.size()); ++i)
            {
                const auto& a = nine.events[i];
                const auto& b = six.events[i];
                const int away = six.tuning.midi[static_cast<std::size_t> (b.string)] + b.fret - nine.tuning.midi[static_cast<std::size_t> (a.string)] - a.fret;
                good = good && b.string >= 0 && b.string < 6 && b.fret >= 0 && b.fret <= kMaxFret && away % 12 == 0 && std::abs (away) <= 12 && b.start == a.start && b.art == a.art;
                for (std::size_t j = i + 1; j < six.events.size() && six.events[j].start < b.start + b.length - 1e-9; ++j)
                {
                    const auto& o = six.events[j];
                    good = good && (o.string != b.string || nine.events[j].string == a.string);
                    stretched += o.fret > 0 && b.fret > 0 && std::abs (o.fret - b.fret) > kMaxStretch;
                }
                // What was hammered, pulled off or slid comes from the same string as before, as far as before.
                if (i == 0 || (a.art != Articulation::HammerOn && a.art != Articulation::PullOff && a.art != Articulation::Slide)) continue;
                for (std::size_t j = i; j-- > 0;)
                    if (nine.events[j].string == a.string)
                    {
                        if (nine.events[j].start + nine.events[j].length > a.start - 1e-9) good = good && six.events[j].string == b.string && (b.fret > six.events[j].fret) == (a.fret > nine.events[j].fret);
                        break;
                    }
            }
            if (! good) std::cout << "    " << f.path().filename().string() << "\n";
            CHECK (good);
            notes += static_cast<int> (six.events.size());
        }
    std::cout << "    " << files << " files, " << notes << " notes, " << stretched << " pairs out of one hand's reach\n";
    CHECK (files > 90 && stretched <= 5);
}

TEST ("riffmidi", "a lighter palm than the force allows is worth striking harder for")
{
    const auto riff = textRiff ("1.1.0 9 0 d 0.3 1 0.4\n1.2.0 9 1 d 0.2 1 0.5\n1.3.0 9 0 d 0.6 1 0.3\n1.4.0 9 3 d 0.1 1 0.6\n2.1.0 9 0 d 0 2 0.4\n2.3.0 9 0 d 1 1 0.9\n2.4.0 9 0 d 0.5 1 0.7");
    const auto wanted = byKey (riff);
    const auto midi = riffToMidi (riff);
    auto soft = midi; // the same with the force as it is written, and so with the palm that goes with it
    std::size_t i = 0;
    for (auto& e : soft.events)
        if (e.what == What::NoteOn && e.key < Hand::kFirstSwitch) e.value = static_cast<int> (std::lround (127 * riff.events[i++].accent));
    const double harder = apartInSound (wanted, byMidi (midi)), tighter = apartInSound (wanted, byMidi (soft)), touch = apartInSound (wanted, byMidi (riff, RiffCarrier::Touch));
    std::cout << "    apart from the riff player: struck harder " << harder << " dB, with the tighter palm " << tighter << " dB, with a touch " << touch << " dB\n";
    CHECK (harder < 0.4 * tighter && touch < harder);
    // No harder than it takes, and the palm is then the one that was asked for.
    const auto file = byMidi (midi).hits;
    for (std::size_t n = 0; n < riff.events.size(); ++n)
    {
        const auto& e = riff.events[n];
        const float lowest = e.palm > 0 ? std::max (e.accent, 0.85f - 0.45f * e.palm) : e.accent;
        const float harderBy = file[n].stroke.velocity / wanted.hits[n].stroke.velocity; // both with the same small error of the hand
        CHECK (std::abs (harderBy - (0.5f + 0.5f * lowest) / (0.5f + 0.5f * e.accent)) < 0.009f && std::abs (file[n].stroke.palm - e.palm) < 0.01f);
    }
}

TEST ("riffmidi", "every technique arrives, and a slide keeps the string ringing where it lies on no other")
{
    const std::string head = "meter: 4/4\nbars: 3";
    const auto low = textRiff ("1.1.0 9 0 d 0 1 0.6\n1.2.0 9 2 d 0 1 0.5 slide\n1.3.0 9 4 d 0 0.5 0.5 hammer\n1.3.480 9 1 d 0 0.5 0.5 pull\n1.4.0 9 0 d 0 1 0.6 dead\n"
                               "2.1.0 9 3 d 0 1 0.7 vibrato\n2.2.0 9 2 d 0 1 0.8 pinch\n2.3.0 9 0 d 0 1 0.7 scrape\n2.4.0 9 0 d 1 1 0.5 mute\n3.1.0 9 0 d 0 4 0.7", head);
    const auto wanted = byKey (low), file = byMidi (low);
    const auto d = compare (wanted.hits, file.hits);
    const double near = apartInSound (wanted, file);
    print ("on the lowest string", d);
    CHECK (d.technique == 0 && d.otherString == 0 && d.picked == 0 && d.time == 0);
    checkOrder (riffToMidi (low));

    // The way without the longer key, to show that it is what does it.
    auto cut = riffToMidi (low);
    for (auto& e : cut.events)
        if (e.what == What::NoteOff && e.key < Hand::kFirstSwitch) e.tick -= e.tick % 480;
    std::stable_sort (cut.events.begin(), cut.events.end(), [] (const auto& a, const auto& b) { return a.tick != b.tick ? a.tick < b.tick : a.what == What::NoteOff && b.what != What::NoteOff; });
    const auto other = byMidi (cut);
    const double far = apartInSound (wanted, other);
    std::cout << "    apart from the riff player: " << near << " dB, and " << far << " dB with every key let go before the next note\n";
    CHECK (compare (wanted.hits, other.hits).picked >= 1 && far > 2 * near);

    // In a piano roll each note says how it is played, and there are no keys beside the notes.
    const auto roll = riffToMidi (low, RiffCarrier::Roll);
    const auto inRoll = byMidi (roll);
    const auto r = compare (wanted.hits, inRoll.hits);
    print ("on the lowest string, in a piano roll", r);
    std::cout << "    apart from the riff player: " << apartInSound (wanted, inRoll) << " dB\n";
    CHECK (r.technique == 0 && r.otherString == 0 && r.picked == 0 && r.time == 0 && apartInSound (wanted, inRoll) < 2 * near);
    CHECK (noteOns (roll) * 2 == static_cast<int> (roll.events.size()));
    checkOrder (roll);

    // Elsewhere the hand goes to another string. The note is there, at its time, but it is picked.
    const auto high = textRiff ("1.1.0 9 5 d 0 1 0.6\n1.2.0 9 7 d 0 1 0.5 slide");
    const auto e = compare (byKey (high).hits, byMidi (high).hits);
    CHECK (e.picked == 1 && e.technique == 0 && e.time == 0 && e.forced == 0);
    checkOrder (riffToMidi (high));
    // But not if the note says that it slides: then it goes on from the one that is held.
    const auto slid = compare (byKey (high).hits, byMidi (high, RiffCarrier::Roll).hits);
    CHECK (slid.picked == 0 && slid.technique == 0 && slid.time == 0);
    const auto chord = byMidi (textRiff ("1.1.0 9 1 d 0 1 0.6 vibrato\n1.1.0 8 3 d 0 1 0.6 pinch"), RiffCarrier::Roll).hits;
    CHECK (chord.size() == 2 && chord[0].stroke.art != chord[1].stroke.art && ! plain (chord[0].stroke.art) && ! plain (chord[1].stroke.art));
}

TEST ("riffmidi", "a touched harmonic goes out as the pitch that is heard")
{
    const int open = Tuning::guitarStandard().midi[2];
    const auto keyFor = [] (int fret)
    {
        const auto midi = riffToMidi (textRiff ("1.1.0 7 " + std::to_string (fret) + " d 0 2 0.6 harmonic"));
        CHECK (noteOns (midi) == 1);
        return std::find_if (midi.events.begin(), midi.events.end(), [] (const auto& e) { return e.what == What::NoteOn && e.key < Hand::kFirstSwitch; })->key;
    };
    CHECK (keyFor (12) == open + 12 && keyFor (7) == open + 19 && keyFor (19) == open + 19 && keyFor (5) == open + 24 && keyFor (4) == open + 28);
    // At the top of the neck there is no other string to go to.
    const auto top = textRiff ("1.1.0 1 24 d 0 2 0.6 harmonic");
    const auto heard = byMidi (top).hits;
    CHECK (heard.size() == 1 && heard[0].stroke.art == Articulation::NaturalHarmonic && heard[0].stroke.string == 8 && heard[0].stroke.fret == 24);
}

TEST ("riffmidi", "bends go as far as the pitch wheel does, and end where they should")
{
    const auto riff = textRiff ("1.1.0 9 3 d 0 1 0.6 bend=200\n1.2.0 9 3 d 0 1 0.6\n1.3.0 9 3 d 0 1 0.6 bend=-150\n1.4.0 9 3 d 0 1 0.6 bend=400\n2.1.0 9 3 d 0.5 1 0.6 bend=50");
    const auto midi = riffToMidi (riff);
    const auto heard = byMidi (midi).hits;
    CHECK (heard.size() == 5);
    const float cents[] { 200, 0, -150, 200, 50 };
    const int frets[] { 3, 3, 3, 5, 3 }; // 5 on the lowest string is the next one's open note
    for (std::size_t i = 0; i < heard.size(); ++i) CHECK (std::abs (heard[i].stroke.bendCents - cents[i]) < 0.05f && pitchOf (heard[i].stroke) == 25 + frets[i]);
    CHECK (compare (byKey (riff).hits, heard).time == 0);
    checkOrder (midi);
    const auto still = riffToMidi (textRiff ("1.1.0 9 3 d 0 1 0.6"));
    CHECK (std::none_of (still.events.begin(), still.events.end(), [] (const auto& e) { return e.what == What::PitchWheel; }));
}

TEST ("riffmidi", "chords, two notes of one pitch, and notes that end as the next begins")
{
    const auto chord = textRiff ("1.1.0 9 1 d 0.5 1 0.6\n1.1.0 8 3 d 0.3 1 0.7\n1.1.0 7 5 d 0 1 0.65\n1.2.0 9 1 d 0 3 0.9\n1.2.0 8 3 d 0 3 0.8");
    for (const auto carrier : { RiffCarrier::File, RiffCarrier::Touch, RiffCarrier::Roll })
    {
        const auto midi = riffToMidi (chord, carrier);
        const auto d = compare (byKey (chord).hits, byMidi (midi).hits);
        print (carrier == RiffCarrier::File ? "chords, file" : "chords, with a touch for every note", d);
        CHECK (d.time == 0 && d.palm < 0.0175 && d.force < 0.0045);
        checkOrder (midi);
    }

    // Hosts put the wheels of one moment before its notes, so there is one place of them for a chord, and one technique.
    const auto mixed = textRiff ("1.1.0 9 1 d 0 1 0.6\n1.1.0 8 3 d 0 1 0.6 bend=100\n1.2.0 9 1 d 0 1 0.6 vibrato\n1.2.0 8 3 d 0 1 0.6 vibrato\n1.3.0 9 1 d 0 1 0.6 vibrato\n1.3.0 8 3 d 0 1 0.6 pinch\n1.4.0 9 1 d 0 1 0.6 bend=100\n1.4.0 8 3 d 0 1 0.6 bend=100");
    const auto heard = byMidi (mixed).hits;
    checkOrder (riffToMidi (mixed));
    CHECK (heard.size() == 8);
    for (std::size_t i = 0; i < heard.size(); ++i)
    {
        const auto& s = heard[i].stroke;
        CHECK (s.art == (i / 2 == 1 ? Articulation::Vibrato : Articulation::Open) && std::abs (s.bendCents - (i / 2 == 3 ? 100.0f : 0.0f)) < 0.05f);
        CHECK (std::abs (centsOf (s) - static_cast<float> (i % 2 ? 3300 : 2600) - (i == 1 || i / 2 == 3 ? 100.0f : 0.0f)) < 0.05f);
    }

    // F#1 on the lowest string and the one beside it: a keyboard has it once.
    const auto doubled = riffToMidi (textRiff ("1.1.0 9 5 d 0 1 0.6\n1.1.0 8 0 d 0 2 0.6\n1.3.0 8 0 d 0 1 0.6"));
    CHECK (noteOns (doubled) == 2);
    checkOrder (doubled);

    // The same pitch again on another string while the first still rings ends it.
    const auto again = riffToMidi (textRiff ("1.1.0 9 5 d 0 4 0.6\n1.3.0 8 0 d 0 1 0.6"));
    CHECK (noteOns (again) == 2);
    checkOrder (again);
}

TEST ("riffmidi", "ticks are quarter notes in every metre")
{
    const auto riff = textRiff ("1.1.0 9 0 d 1 1 0.5\n1.4.480 9 0 d 1 0.5 0.5\n2.7.0 9 0 d 1 1 0.5", "meter: 7/8\nbars: 2");
    const auto midi = riffToMidi (riff);
    std::vector<int> on, off;
    for (const auto& e : midi.events)
        if (e.key >= 24 && e.key < Hand::kFirstSwitch) (e.what == What::NoteOn ? on : off).push_back (e.tick);
    CHECK (midi.length == 14 * 480 && midi.beatsPerBar == 7 && midi.beatUnit == 8);
    CHECK ((on == std::vector<int> { 0, 3 * 480 + 240, 13 * 480 }) && (off == std::vector<int> { 480, 4 * 480, 14 * 480 }));
}

TEST ("riffmidi", "whatever is written, every note comes once, at its time, and nothing hangs")
{
    Rng dice (11, 3);
    const char* const arts[] { "", "", "", "mute", "dead", "hammer", "pull", "slide", "vibrato", "harmonic", "pinch", "scrape", "bend=100", "bend=-300" };
    const char* const metres[] { "4/4", "7/8", "3/2", "13/16" };
    int riffs = 0, notes = 0;
    for (int i = 0; i < 400; ++i)
    {
        const std::string metre = metres[i % 4];
        const int beats = std::stoi (metre);
        std::string events;
        const auto pick = [&] (int n) { return std::min (n - 1, static_cast<int> (dice.uniform() * static_cast<float> (n))); };
        const int base = pick (18);
        for (int n = 1 + pick (24); n > 0; --n)
        {
            const int beat = pick (2 * beats);
            const double room = 2 * beats - beat - 0.75, length = std::min (0.01 + 3 * static_cast<double> (dice.uniform()), room);
            events += std::to_string (1 + beat / beats) + "." + std::to_string (1 + beat % beats) + "." + std::to_string (240 * pick (4)) + " " + std::to_string (1 + pick (9)) + " "
                    + std::to_string (pick (3) == 0 ? 0 : base + pick (6)) + (pick (2) ? " u " : " d ") + std::to_string (pick (2) ? dice.uniform() : 0.0f) + " " + std::to_string (std::max (0.01, length)) + " "
                    + std::to_string (dice.uniform()) + " " + arts[pick (static_cast<int> (std::size (arts)))] + "\n";
        }
        std::vector<TextError> errors;
        const auto riff = parseRiff ("format: 1\nname: T\ntype: riff\nbpm: 90\ntuning: standard\nroot: C#1\nmeter: " + metre + "\nbars: 2\n\n" + events, errors);
        if (! riff) continue; // two notes on one string at once
        ++riffs;
        for (const auto carrier : { RiffCarrier::File, RiffCarrier::Touch, RiffCarrier::Roll })
        {
            const auto midi = riffToMidi (*riff, carrier);
            checkOrder (midi);
            CHECK (carrier != RiffCarrier::Roll || noteOns (midi) * 2 == static_cast<int> (midi.events.size()));
            // A note may be missing only where its pitch is there already.
            std::vector<std::pair<int, int>> there;
            for (const auto& e : midi.events)
                if (e.what == What::NoteOn && e.key < Hand::kFirstSwitch) there.push_back ({ e.tick, e.key });
            int missing = 0;
            for (const auto& e : riff->events)
                missing += std::none_of (there.begin(), there.end(), [&] (const auto& n)
                {
                    // Bent ones may start as much nearer to where they end.
                    const int up = n.second - riff->tuning.midi[static_cast<std::size_t> (e.string)] - e.fret, bend = static_cast<int> (e.bendCents) / 100;
                    return n.first == static_cast<int> (std::lround (e.start * 3840 / riff->beatUnit)) && (e.art == Articulation::NaturalHarmonic || (up >= std::min (bend, 0) && up <= std::max (bend, 0)));
                });
            CHECK (missing == 0);
            notes += static_cast<int> (there.size());
        }
    }
    std::cout << "    " << riffs << " riffs, " << notes << " notes\n";
    CHECK (riffs > 80);
}

TEST ("riffmidi", "the kill switch goes out as its key, held for as long, in every carrier")
{
    const auto riff = textRiff ("1.1.0 9 0 d 0 8 0.8\n1.2.0 kill 0.5\n1.3.240 kill 1.25\n");
    for (const auto carrier : { RiffCarrier::File, RiffCarrier::Touch, RiffCarrier::Roll })
    {
        std::vector<std::pair<int, What>> got;
        for (const auto& e : riffToMidi (riff, carrier).events)
            if (e.key == Hand::kKill && (e.what == What::NoteOn || e.what == What::NoteOff)) got.emplace_back (e.tick, e.what);
        const auto tick = [] (double beats) { return static_cast<int> (std::lround (beats * kMidiTicks)); };
        CHECK (got == (std::vector<std::pair<int, What>> { { tick (1), What::NoteOn }, { tick (1.5), What::NoteOff }, { tick (2.25), What::NoteOn }, { tick (3.5), What::NoteOff } }));
    }
}

TEST ("riffmidi", "a bass line goes out as plain notes")
{
    for (const auto* name : { "bass/murtuma", "bass/kiskot", "bass/routanousu" })
    {
        const auto riff = riffOf (name);
        const auto midi = riffToMidi (riff);
        checkOrder (midi);
        CHECK (noteOns (midi) == static_cast<int> (riff.events.size()));
        CHECK (std::all_of (midi.events.begin(), midi.events.end(), [] (const auto& e) { return (e.what == What::NoteOn || e.what == What::NoteOff) && e.key < 96; }));
    }
}

TEST ("riffmidi", "the file says the same again when it is read, with its tempo and metre")
{
    for (const auto* name : kRiffs)
    {
        const auto riff = riffOf (name);
        const auto midi = riffToMidi (riff);
        const auto file = writeMidiFile (midi);
        std::size_t at = 0;
        const auto number = [&] (int bytes) { std::uint32_t v = 0; while (bytes-- > 0) v = v << 8 | file.at (at++); return v; };
        const auto length = [&] { std::uint32_t v = 0, b = 0; do v = v << 7 | ((b = number (1)) & 0x7f); while (b & 0x80); return v; };
        CHECK (std::string (file.begin(), file.begin() + 4) == "MThd");
        at = 4;
        CHECK (number (4) == 6 && number (2) == 0 && number (2) == 1 && number (2) == static_cast<std::uint32_t> (kMidiTicks));
        CHECK (std::string (file.begin() + 14, file.begin() + 18) == "MTrk");
        at = 18;
        CHECK (number (4) == file.size() - 22);

        std::vector<MidiEvent> read;
        std::string title;
        double bpm = 0;
        int now = 0, top = 0, bottom = 0;
        bool ended = false;
        while (at < file.size() && ! ended)
        {
            now += static_cast<int> (length());
            const auto status = number (1);
            if (status == 0xff)
            {
                const auto type = number (1), size = length();
                const auto from = at;
                if (type == 0x03) title = std::string (file.begin() + static_cast<std::ptrdiff_t> (at), file.begin() + static_cast<std::ptrdiff_t> (at + size));
                if (type == 0x51) bpm = 60.0e6 / number (3);
                if (type == 0x58) { top = static_cast<int> (number (1)); bottom = 1 << number (1); }
                ended = type == 0x2f;
                at = from + size;
                continue;
            }
            const int a = static_cast<int> (number (1)), b = static_cast<int> (number (1));
            if (status == 0x90) read.push_back ({ What::NoteOn, now, a, b });
            if (status == 0x80) read.push_back ({ What::NoteOff, now, a, 0 });
            if (status == 0xb0) { CHECK (a == 1); read.push_back ({ What::ModWheel, now, 0, b }); }
            if (status == 0xe0) read.push_back ({ What::PitchWheel, now, 0, a | b << 7 });
        }
        CHECK (ended && at == file.size() && now == midi.length && title == riff.name && std::abs (bpm - riff.bpm) < 0.001 && top == riff.beatsPerBar && bottom == riff.beatUnit);
        CHECK (read.size() == midi.events.size());
        for (std::size_t i = 0; i < std::min (read.size(), midi.events.size()); ++i)
        {
            const auto &x = read[i], &y = midi.events[i];
            CHECK (x.what == y.what && x.tick == y.tick && x.key == y.key && x.value == y.value);
        }
    }
}
