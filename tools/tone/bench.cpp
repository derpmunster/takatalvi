// Runs sound files through the tone models. Built and used by tools/tone/run.sh; proof.py does the measuring.
//   bench riff <name> <out.wav> [rate]             a test riff on the modelled strings:
//       guitar, bass    C#1 mutes, open strokes, hard stops
//       classic         fast E2 mutes and power chords
//       eight           F#1 mutes with a few open notes
//       chords          slow power chords on C#1 and above
//       picked          a soft broken chord
//       soft            the same strokes as classic, played softly
//       x.riff          a riff file
//   bench run <chain> <in.wav> <out.wav> [block] [model.index=value ...]
//   bench cpu [rate]                               cost of each model at blocks of 128
// A chain is names joined by commas: gate, amp (the industrial one), clean, crunch, modern, cab, bass, cleanbass, master,
// or x.wav for a cabinet recorded in that file.
// The clean input is the file itself.
// Latency is left in the output, and printed.
#include "measure/Wav.h"
#include "pedals_a/Play.h"
#include <tkt/DenormalGuard.h>
#include <tkt/Models.h>
#include <tkt/Rng.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <sstream>
#include <stdexcept>
#include <string>
using namespace tkt;

static std::unique_ptr<Processor> make (const std::string& name)
{
    if (name == "gate") return makeGate();
    if (name == "amp") return makeIndustrialAmp();
    if (name == "clean") return makeGuitarAmp (AmpKind::Clean);
    if (name == "crunch") return makeGuitarAmp (AmpKind::Crunch);
    if (name == "modern") return makeGuitarAmp (AmpKind::Modern);
    if (name == "cab") return makeGuitarCabinet();
    if (name == "bass") return makeDrivenBassRig();
    if (name == "cleanbass") return makeBassRig (BassRigKind::Clean);
    if (name == "master") return makeMaster();
    if (name.ends_with (".wav"))
    {
        const auto wav = readWav (name);
        return makeImpulseCabinet ({ static_cast<double> (wav.sampleRate), wav.channels[0], wav.channels.size() > 1 ? wav.channels[1] : std::vector<float>() });
    }
    throw std::runtime_error ("no model called " + name);
}

/** In sixteenths: when, how long, the lowest string and its fret, whether a fifth and an octave go with it, palm, force. */
struct Beat { double start, length; int string, fret; bool chord; float palm, velocity; };

static int beats (const std::vector<Beat>& played, double bpm, double sixteenths, const std::string& out, int rate)
{
    std::vector<bench::Note> notes;
    const double each = 15 / bpm;
    for (int pass = 0; pass < 2; ++pass)
        for (const auto& b : played)
            for (int s = 0; s < (b.chord ? 3 : 1); ++s)
            {
                const double start = (b.start + pass * sixteenths) * each + 0.0015 * s;
                notes.push_back ({ start, b.string + s, b.fret + (s > 0 ? 2 : 0), b.palm, b.velocity, start + b.length * each });
            }
    writeFile (out, wavBytes ({ rate, { bench::strings (notes, 2 * sixteenths * each + 0.5, rate) } }));
    return 0;
}

static int otherRiff (const std::string& name, const std::string& out, int rate)
{
    if (name.ends_with (".riff"))
    {
        writeFile (out, wavBytes ({ rate, { bench::strings (bench::readRiff (name), rate) } }));
        return 0;
    }
    std::vector<Beat> b;
    if (name == "classic" || name == "soft")
    {
        const float hard = name == "soft" ? 0.15f : 0.9f;
        for (const int k : { 0, 2, 3, 4, 6, 7, 8, 10, 11 }) b.push_back ({ 1.0 * k, 0.95, 3, 0, false, 0.6f, hard });
        b.push_back ({ 12, 3.8, 3, 3, true, 0, hard });
        for (const int k : { 16, 18, 19, 20, 22, 23 }) b.push_back ({ 1.0 * k, 0.95, 3, 0, false, 0.6f, hard });
        b.push_back ({ 24, 3.8, 3, 6, true, 0, hard });
        b.push_back ({ 28, 3.5, 3, 1, true, 0, hard });
        return beats (b, 180, 32, out, rate);
    }
    if (name == "eight")
    {
        for (const int k : { 0, 3, 4, 6, 9, 10, 13, 14 }) b.push_back ({ 1.0 * k, 1, 1, 0, false, 0.65f, 0.9f });
        for (const int k : { 16, 19, 22 }) b.push_back ({ 1.0 * k, 1, 1, 0, false, 0.65f, 0.9f });
        b.push_back ({ 20, 1.6, 1, 1, false, 0, 0.9f });
        b.push_back ({ 24, 3, 1, 0, false, 0, 0.9f });
        b.push_back ({ 28, 1.7, 1, 4, false, 0, 0.9f });
        b.push_back ({ 30, 1.7, 1, 1, false, 0, 0.9f });
        return beats (b, 128, 32, out, rate);
    }
    if (name == "chords")
    {
        b = { { 0, 7.8, 0, 0, true, 0, 0.9f }, { 8, 3.8, 0, 3, true, 0, 0.9f }, { 12, 3.6, 0, 1, true, 0, 0.9f }, { 16, 7.8, 0, 0, true, 0, 0.9f }, { 24, 7.5, 0, 6, true, 0, 0.9f } };
        return beats (b, 100, 32, out, rate);
    }
    if (name == "picked")
    {
        const int strings[] { 3, 5, 6, 7, 8, 7, 6, 5 }, frets[] { 0, 2, 0, 0, 0, 0, 0, 2 };
        for (int k = 0; k < 8; ++k) b.push_back ({ 2.0 * k, 8, strings[k], frets[k], false, 0, 0.45f });
        return beats (b, 100, 16, out, rate);
    }
    throw std::runtime_error ("no riff called " + name);
}

static int riff (bool bass, const std::string& out, int rate)
{
    // Eighths and sixteenths at 125 bpm (0.12 s a sixteenth). x mute, X accented mute, o open, . stop.
    const std::string bar = "X-xxX-xxo---..X-xxx-X-..o-------....XxxxXxxxX-..";
    const auto s = bass ? makeBass (BassHand::Pick) : makeGuitar (PickupKind::TightHumbucker);
    s->prepare (rate, 4096);
    s->setTuning (bass ? Tuning::bassStandard() : Tuning::guitarStandard());
    s->reset (7);
    std::vector<float> x;
    const int each = static_cast<int> (std::lround (0.12 * rate));
    for (int pass = 0; pass < 2; ++pass)
        for (std::size_t i = 0; i < bar.size(); ++i)
        {
            const char c = bar[i];
            if (c == '.') s->release ({});
            else if (c != '-')
            {
                Stroke k;
                k.fret = bass ? 2 : 0;
                k.velocity = c == 'X' || c == 'o' ? 0.95f : 0.8f;
                k.palm = c == 'o' ? 0.0f : 0.7f;
                k.art = c == 'o' ? Articulation::Open : Articulation::PalmMute;
                k.up = i % 2 == 1;
                s->stroke (k);
            }
            const auto at = x.size();
            x.resize (at + static_cast<std::size_t> (each));
            for (int a = 0; a < each; a += 4096) s->process (x.data() + at + a, std::min (4096, each - a));
        }
    writeFile (out, wavBytes ({ rate, { x } }));
    return 0;
}

static int run (int argc, char** argv)
{
    std::vector<std::unique_ptr<Processor>> chain;
    std::vector<std::string> names;
    std::istringstream list (argv[2]);
    for (std::string name; std::getline (list, name, ',');) { chain.push_back (make (name)); names.push_back (name); }
    const auto in = readWav (argv[3]);
    const int block = argc > 5 ? std::atoi (argv[5]) : 128;
    for (int a = 6; a < argc; ++a)
    {
        const std::string s = argv[a];
        const auto dot = s.find ('.'), eq = s.find ('=');
        for (std::size_t k = 0; k < names.size(); ++k)
            if (names[k] == s.substr (0, dot)) chain[k]->setParam (std::stoi (s.substr (dot + 1)), std::stof (s.substr (eq + 1)));
    }
    int latency = 0;
    for (auto& p : chain) { p->prepare (in.sampleRate, block); p->reset(); latency += p->latencySamples(); }
    auto l = in.channels[0], r = in.channels.size() > 1 ? in.channels[1] : l;
    const auto clean = l;
    const DenormalGuard guard;
    Context c;
    c.sampleRate = in.sampleRate;
    for (std::size_t at = 0; at < l.size(); at += static_cast<std::size_t> (block))
    {
        c.clean = clean.data() + at;
        const int n = static_cast<int> (std::min (l.size() - at, static_cast<std::size_t> (block)));
        for (auto& p : chain) p->process (l.data() + at, r.data() + at, n, c);
    }
    writeFile (argv[4], wavBytes ({ in.sampleRate, { l, r } }));
    std::printf ("%d\n", latency);
    return 0;
}

static int cpu (int rate)
{
    const DenormalGuard guard;
    double total = 0;
    for (const char* name : { "gate", "amp", "clean", "crunch", "modern", "cab", "bass", "cleanbass", "master" })
    {
        const auto p = make (name);
        p->prepare (rate, 128);
        std::vector<double> costs;
        Rng rng (1);
        for (int k = 0; k < 9; ++k)
        {
            const int blocks = rate / 128;
            double spent = 0;
            for (int b = 0; b < blocks; ++b)
            {
                float l[128], r[128], clean[128];
                for (int i = 0; i < 128; ++i)
                    l[i] = r[i] = clean[i] = static_cast<float> (0.2 * std::sin (6.2832 * 34.65 * (b * 128 + i) / rate) + 0.02 * (rng.uniform() - 0.5));
                Context c; c.sampleRate = rate; c.clean = clean;
                timespec x, y;
                clock_gettime (CLOCK_THREAD_CPUTIME_ID, &x);
                p->process (l, r, 128, c);
                clock_gettime (CLOCK_THREAD_CPUTIME_ID, &y);
                spent += static_cast<double> (y.tv_sec - x.tv_sec) + 1e-9 * static_cast<double> (y.tv_nsec - x.tv_nsec);
            }
            costs.push_back (100 * spent);
        }
        std::sort (costs.begin(), costs.end());
        const std::string n = name;
        total += costs[4] * (n == "gate" || n == "amp" || n == "cab" ? 2 : n == "bass" || n == "master" ? 1 : 0);
        std::printf ("%-9s %5.2f %% of a core (%.2f to %.2f), latency %d samples\n", name, costs[4], costs.front(), costs.back(), p->latencySamples());
    }
    std::printf ("two guitars, a bass and the master: %.2f %%\n", total);
    return 0;
}

int main (int argc, char** argv)
{
    const std::string what = argc > 1 ? argv[1] : "";
    if (what == "riff" && argc > 3)
    {
        const std::string name = argv[2];
        const int rate = argc > 4 ? std::atoi (argv[4]) : 48000;
        return name == "bass" || name == "guitar" ? riff (name == "bass", argv[3], rate) : otherRiff (name, argv[3], rate);
    }
    if (what == "run" && argc > 4) return run (argc, argv);
    if (what == "cpu") return cpu (argc > 2 ? std::atoi (argv[2]) : 48000);
    std::fprintf (stderr, "see the top of tools/tone/bench.cpp\n");
    return 1;
}
