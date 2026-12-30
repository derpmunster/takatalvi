#include "Test.h"
#include "render/Render.h"
#include <tkt/Engine.h>
#include <tkt/Hand.h>
#include <tkt/RiffMidi.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <string>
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

const char* const kRiffs[] { "riffs/murtuma", "riffs/kiskot", "riffs/routanousu" };

/** What the strings of one take got, and when each note ended. */
struct Take final : PerformanceObserver
{
    struct Hit { std::int64_t time = 0, end = -1; Stroke stroke; };
    void played (Part part, std::int64_t time, const Stroke& s) noexcept override
    {
        if (part != Part::GuitarLeft) return;
        finish (time, s.string);
        hits.push_back ({ time, -1, s });
    }
    void released (Part part, std::int64_t time, const Release& r) noexcept override { if (part == Part::GuitarLeft) finish (time, r.string); }
    void finish (std::int64_t time, int string)
    {
        for (auto h = hits.rbegin(); h != hits.rend(); ++h)
            if (h->stroke.string == string) { if (h->end < 0) h->end = time; return; }
    }
    std::vector<Hit> hits;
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
std::vector<Take::Hit> byKey (const Riff& riff)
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
    }
    std::erase_if (take.hits, [&] (const auto& h) { return h.time > length + 600; }); // the next time round may have begun
    return take.hits;
}

/** The same riff from its MIDI, as a host would play it. The wheels are read as the plugin reads them. */
std::vector<Take::Hit> byMidi (const Riff& riff, RiffCarrier carrier = RiffCarrier::File)
{
    Take take;
    const auto e = engineFor (take);
    const auto midi = riffToMidi (riff, carrier);
    std::vector<float> l (kBlock), r (kBlock);
    std::size_t next = 0;
    const double perTick = 60.0 / (midi.bpm * kMidiTicks) * kRate;
    for (std::int64_t at = 0; at < static_cast<std::int64_t> (midi.length * perTick) + 4800; at += kBlock)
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
                    e->noteOn (o, m.key, static_cast<float> (m.value) / 127.0f, touch);
                    break;
                }
                case What::NoteOff:    e->noteOff (o, m.key); break;
                case What::ModWheel:   e->modWheel (static_cast<float> (m.value) / 127.0f, o); break;
                case What::PitchWheel: e->pitchWheel (static_cast<float> (m.value - 8192) / 8192.0f * 200.0f, o); break;
            }
        }
        e->process (l.data(), r.data(), kBlock, { riff.bpm, 0, false });
    }
    return take.hits;
}

int pitchOf (const Stroke& s) { return Tuning::guitarStandard().midi[s.string] + s.fret; }
bool plain (Articulation a) { return a == Articulation::Open || a == Articulation::PalmMute; }

struct Apart
{
    int notes = 0, technique = 0, otherString = 0, forced = 0, otherWay = 0, harder = 0;
    double time = 0, end = 0, force = 0, forceRaised = 0, palm = 0, bend = 0; ///< at the most; the time in samples, the end in seconds
};

Apart compare (const std::vector<Take::Hit>& a, const std::vector<Take::Hit>& b)
{
    Apart d;
    CHECK (a.size() == b.size() && ! a.empty());
    const auto tuning = Tuning::guitarStandard();
    for (std::size_t i = 0; i < std::min (a.size(), b.size()); ++i)
    {
        const auto &x = a[i].stroke, &y = b[i].stroke;
        ++d.notes;
        CHECK (pitchOf (x) == pitchOf (y));
        d.time = std::max (d.time, std::abs (static_cast<double> (a[i].time - b[i].time)));
        if (a[i].end >= 0 && b[i].end >= 0) d.end = std::max (d.end, std::abs (static_cast<double> (a[i].end - b[i].end)) / kRate);
        else CHECK (a[i].end < 0 && b[i].end < 0);
        d.technique += x.art != y.art && ! (plain (x.art) && plain (y.art));
        const int places = static_cast<int> (std::count_if (tuning.midi.begin(), tuning.midi.end(), [&] (int open) { return pitchOf (x) >= open && pitchOf (x) <= open + kMaxFret; }));
        d.otherString += x.string != y.string;
        d.forced += x.string != y.string && places == 1;
        d.otherWay += x.up != y.up;
        const double more = static_cast<double> (y.velocity - x.velocity);
        if (more > 0.004) { ++d.harder; d.forceRaised = std::max (d.forceRaised, 20 * std::log10 (static_cast<double> (y.velocity / x.velocity))); }
        else d.force = std::max (d.force, std::abs (more));
        d.palm = std::max (d.palm, static_cast<double> (std::abs (x.palm - y.palm)));
        d.bend = std::max (d.bend, static_cast<double> (std::abs (x.bendCents - y.bendCents)));
    }
    return d;
}

void print (const std::string& name, const Apart& d)
{
    std::cout << "    " << name << ": " << d.notes << " notes. Apart at most: time " << d.time << " samples, end " << 1000 * d.end << " ms, force " << d.force << ", palm " << d.palm
              << "\n      struck harder for a light palm: " << d.harder << ", by " << d.forceRaised << " dB at most. On another string: " << d.otherString << ". Up instead of down or back: " << d.otherWay << "\n";
}

} // namespace

TEST ("riffmidi", "every riff that comes along sounds the same as notes, but for what notes cannot say")
{
    for (const auto* name : kRiffs)
    {
        const auto riff = riffOf (name);
        const auto wanted = byKey (riff);
        const auto file = compare (wanted, byMidi (riff)), touch = compare (wanted, byMidi (riff, RiffCarrier::Touch));
        print (std::string (name) + ", file", file);
        print (std::string (name) + ", with a touch for every note", touch);
    }
}
