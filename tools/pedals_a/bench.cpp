// The pedals of core/src/pedals on the real strings. Built and used by tools/pedals_a/run.sh; proof.py does the measuring.
//   bench riff <file.riff> <out.wav> [rate] [noise dBFS]      the modelled guitar plays a riff
//   bench notes <out.wav> <rate> <seconds> start:string:fret:palm:velocity:end ...
//   bench run <chain> <in.wav> <clean.wav> <out.wav> [knob=value ...]
//        a chain is names joined by commas: a pedal, `rig` (gate, amp and cabinet) or `amp` (without the cabinet).
//        A knob is <pedal>.<knob ID>, and <pedal>.mode counts from 0.
//   bench cpu [rate]                                          cost of each pedal at blocks of 128, mono and stereo
#include "Play.h"
#include "measure/Wav.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <iostream>
using namespace tkt;
using namespace tkt::bench;

static const PedalInfo* find (const std::string& id)
{
    for (const auto& p : pedalTable()) if (p.id == id) return &p;
    return nullptr;
}
static std::vector<std::string> split (const std::string& s, char by)
{
    std::vector<std::string> out;
    std::istringstream in (s);
    for (std::string part; std::getline (in, part, by);) out.push_back (part);
    return out;
}

static int run (int argc, char** argv)
{
    const auto in = readWav (argv[3]), key = readWav (argv[4]);
    Sound s { in.channels[0], in.channels.size() > 1 ? in.channels[1] : in.channels[0] };
    const auto& clean = key.channels[0];
    for (const auto& name : split (argv[2], ','))
    {
        if (name == "rig" || name == "amp") { s = rig (s, clean, in.sampleRate, name == "rig"); continue; }
        const auto* info = find (name);
        if (info == nullptr) throw std::runtime_error ("no pedal called " + name);
        Knobs knobs;
        for (int k = 0; k < info->numKnobs; ++k) knobs.push_back ({ k, info->knobs[static_cast<std::size_t> (k)].def });
        for (int a = 6; a < argc; ++a)
        {
            const std::string w = argv[a];
            const auto dot = w.find ('.'), eq = w.find ('=');
            if (w.substr (0, dot) != name) continue;
            const auto id = w.substr (dot + 1, eq - dot - 1);
            const float value = std::stof (w.substr (eq + 1));
            if (id == "mode") { knobs.push_back ({ info->numKnobs, value / static_cast<float> (std::max (1, info->numModes - 1)) }); continue; }
            bool known = false;
            for (int k = 0; k < info->numKnobs; ++k)
                if (info->knobs[static_cast<std::size_t> (k)].id == id) { knobs.push_back ({ k, value }); known = true; }
            if (! known) throw std::runtime_error ("no knob called " + id);
        }
        s = pedal (info->type, knobs, s, clean, in.sampleRate);
    }
    writeFile (argv[5], wavBytes ({ in.sampleRate, { s.l, s.r } }));
    return 0;
}

static int cpu (int rate)
{
    const DenormalGuard guard;
    const auto in = strings (readRiff (TKT_CONTENT "/riffs/murtuma.riff"), rate);
    const auto n = std::min (in.size(), at (4, rate)) / 128 * 128;
    for (const auto type : { PedalType::Routa, PedalType::Paine, PedalType::Isku, PedalType::Pakkanen, PedalType::Ahjo, PedalType::Halla, PedalType::Railo })
        for (int mode = 0; mode < std::max (1, pedalInfo (type).numModes); ++mode)
        {
            const auto& info = pedalInfo (type);
            double cost[2] {};
            for (const bool stereo : { false, true })
            {
                std::vector<double> runs;
                auto p = ready (type, { { info.numKnobs, static_cast<float> (mode) / static_cast<float> (std::max (1, info.numModes - 1)) }, { 1, type == PedalType::Railo ? 0.5f : info.knobs[1].def } }, rate);
                for (int k = 0; k < 9; ++k)
                {
                    double spent = 0;
                    for (std::size_t i = 0; i < n; i += 128)
                    {
                        float l[128], r[128];
                        for (std::size_t j = 0; j < 128; ++j) { l[j] = in[i + j]; r[j] = stereo ? 0.8f * in[i + j] + 0.001f * static_cast<float> (j % 7) : l[j]; }
                        Context c; c.sampleRate = rate; c.clean = in.data() + i;
                        timespec x, y;
                        clock_gettime (CLOCK_THREAD_CPUTIME_ID, &x);
                        p->process (l, r, 128, c);
                        clock_gettime (CLOCK_THREAD_CPUTIME_ID, &y);
                        spent += static_cast<double> (y.tv_sec - x.tv_sec) + 1e-9 * static_cast<double> (y.tv_nsec - x.tv_nsec);
                    }
                    runs.push_back (100 * spent * rate / static_cast<double> (n));
                }
                std::sort (runs.begin(), runs.end());
                cost[stereo] = runs[4];
            }
            std::printf ("%-9s mode %d  mono %5.2f %%  stereo %5.2f %% of a core\n", std::string (info.id).c_str(), mode, cost[0], cost[1]);
        }
    return 0;
}

int main (int argc, char** argv)
try
{
    const std::string what = argc > 1 ? argv[1] : "";
    if (what == "riff" && argc > 3)
    {
        const int rate = argc > 4 ? std::atoi (argv[4]) : 48000;
        auto x = strings (readRiff (argv[2]), rate);
        if (argc > 5) addNoise (x, std::atof (argv[5]));
        writeFile (argv[3], wavBytes ({ rate, { x } }));
        return 0;
    }
    if (what == "notes" && argc > 5)
    {
        const int rate = std::atoi (argv[3]);
        std::vector<Note> notes;
        for (int a = 5; a < argc; ++a)
        {
            const auto p = split (argv[a], ':');
            notes.push_back ({ std::stod (p[0]), std::stoi (p[1]), std::stoi (p[2]), std::stof (p[3]), std::stof (p[4]), p.size() > 5 ? std::stod (p[5]) : 0 });
        }
        writeFile (argv[2], wavBytes ({ rate, { strings (notes, std::atof (argv[4]), rate) } }));
        return 0;
    }
    if (what == "run" && argc > 5) return run (argc, argv);
    if (what == "cpu") return cpu (argc > 2 ? std::atoi (argv[2]) : 48000);
    std::fprintf (stderr, "see the top of tools/pedals_a/bench.cpp\n");
    return 1;
}
catch (const std::exception& e) { std::cerr << e.what() << "\n"; return 1; }
