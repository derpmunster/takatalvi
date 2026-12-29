// Plays the real instruments (core/src/strings) and measures or writes what comes out. Built by tools/bench/notes.sh.
//   notes table            levels, decays, brightness and cost, note by note
//   notes wav <dir>        the notes as WAV files, for onset_spectrum.py and measure_refs.py; eight takes of each, for stroke_spread.py
#include "measure/Measure.h"
#include "measure/Wav.h"
#include <tkt/DenormalGuard.h>
#include <tkt/Models.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>
using namespace tkt;
struct Note { const char* name; bool bass; int string, fret; float velocity, palm; Articulation art = Articulation::Open; };
static std::vector<float> play (const Note& n, double seconds, int rate = 48000, std::uint64_t seed = 1, int strokes = 1)
{
    const auto i = n.bass ? makeBass (BassHand::Pick) : makeGuitar (PickupKind::TightHumbucker);
    i->prepare (rate, 512); i->setTuning (n.bass ? Tuning::bassStandard() : Tuning::guitarStandard()); i->reset (seed);
    Stroke s; s.string = static_cast<std::uint8_t> (n.string); s.fret = static_cast<std::uint8_t> (n.fret); s.velocity = n.velocity; s.palm = n.palm; s.art = n.palm > 0 ? Articulation::PalmMute : n.art;
    const int each = static_cast<int> (seconds * rate); std::vector<float> x (static_cast<std::size_t> (each * strokes));
    for (int k = 0; k < strokes; ++k) { i->stroke (s); for (int a = 0; a < each; a += 512) i->process (x.data() + k * each + a, std::min (512, each - a)); }
    return x;
}
static const Note kNotes[] = {
    { "C#1 open", false, 0, 0, 1, 0 }, { "C#1 palm .3", false, 0, 0, .8f, .3f }, { "C#1 palm .5", false, 0, 0, .8f, .5f }, { "C#1 palm .7", false, 0, 0, .8f, .7f }, { "C#1 palm 1", false, 0, 0, .8f, 1 }, { "C#1 dead", false, 0, 0, .8f, 0, Articulation::Dead },
    { "D#1 palm .7", false, 0, 2, .8f, .7f }, { "F#1 open", false, 1, 0, 1, 0 }, { "F#1 palm .7", false, 1, 0, .8f, .7f }, { "B1 open", false, 2, 0, 1, 0 }, { "B1 palm .7", false, 2, 0, .8f, .7f }, { "E2 open", false, 3, 0, 1, 0 }, { "E2 palm .7", false, 3, 0, .8f, .7f }, { "A2 open", false, 4, 0, 1, 0 }, { "D3 open", false, 5, 0, 1, 0 }, { "G3 open", false, 6, 0, 1, 0 }, { "B3 open", false, 7, 0, 1, 0 }, { "E4 open", false, 8, 0, 1, 0 }, { "E4 fret 12", false, 8, 12, 1, 0 },
    { "bass B0", true, 0, 0, 1, 0 }, { "bass C#1", true, 0, 2, 1, 0 }, { "bass C#1 palm .7", true, 0, 2, .8f, .7f }, { "bass E1", true, 1, 0, 1, 0 }, { "bass G2", true, 4, 0, 1, 0 } };
int main (int argc, char** argv)
{
    if (argc > 2) { for (const auto& n : kNotes) { std::string f = n.name; for (auto& c : f) if (c == ' ') c = '_'; else if (c == '#') c = 's'; for (std::uint64_t t = 1; t <= 8; ++t) writeFile (std::string (argv[2]) + "/" + (t > 1 ? "take" + std::to_string (t) + "_" : "") + f + ".wav", wavBytes ({ 48000, { play (n, 3, 48000, t) } })); } return 0; }
    std::printf ("%-18s %7s %7s %7s %7s %8s  (medians of 8 strokes; decays by measure::decay, loud = RMS of the first 0.45 s)\n", "", "peak", "loud", "at .1", "at .3", "cents");
    for (const auto& n : kNotes)
    {
        std::vector<double> p, l, a, b, c; const auto t = n.bass ? Tuning::bassStandard() : Tuning::guitarStandard(); const double hz = t.frequency (n.string, n.fret);
        for (std::uint64_t s = 1; s <= 8; ++s) { const auto x = play (n, 1.2, 48000, s); const measure::Signal y (x); p.push_back (measure::samplePeakDb (y)); l.push_back (measure::rmsDb (y.first (21600))); const auto d = measure::decay (y, 48000, hz); a.push_back (d.at100ms.value_or (-99)); b.push_back (d.at300ms.value_or (-99)); c.push_back (measure::cents (measure::pitch (y.subspan (2400), 48000).value_or (1), hz)); }
        const auto m = [] (std::vector<double> v) { std::sort (v.begin(), v.end()); return (v[3] + v[4]) / 2; };
        std::printf ("%-18s %7.1f %7.1f %7.1f %7.1f %8.2f\n", n.name, m (p), m (l), m (a), m (b), m (c));
    }
    for (int rate : { 48000, 192000 })
    {
        const DenormalGuard guard; // the Engine has one too
        std::vector<double> r; std::unique_ptr<StringInstrument> two[2]; for (auto& t : two) { t = makeGuitar (PickupKind::TightHumbucker); t->prepare (rate, 128); }
        for (int k = 0; k < 9; ++k)
        {
            float x[128]; const int blocks = 2 * rate / 128; timespec a, b; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &a);
            for (int i = 0; i < blocks; ++i) for (auto& t : two) { if (i % (blocks / 8) == 0) for (int s = 0; s < 9; ++s) { Stroke q; q.string = static_cast<std::uint8_t> (s); t->stroke (q); } t->process (x, 128); }
            clock_gettime (CLOCK_THREAD_CPUTIME_ID, &b); r.push_back (100 * (static_cast<double> (b.tv_sec - a.tv_sec) + 1e-9 * static_cast<double> (b.tv_nsec - a.tv_nsec)) / 2);
        }
        std::sort (r.begin(), r.end()); std::printf ("two takes of nine open strings, struck 4 times a second, %d Hz: %.2f %% of a core (%.2f to %.2f)\n", rate, r[4], r.front(), r.back());
    }
}
