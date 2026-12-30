// Numbers for the seven pedals of movement and space, on the real strings and amp. Built and run by run.sh.
//   survey             level, bands, width and new clicks at the defaults, in every mode, before and after the amp
//   cpu [rate]         cost and memory of each pedal in stereo at blocks of 128
//   rates [pedal]      whether they sound the same at every rate
//   wav <folder>       the riff through every pedal and mode at its defaults, after the amp
//   kide               how much of the pitch the crusher leaves
//   usva               decay, density and ringing of the room over its range
//   set <pedal> <mode> [knob=value ...]   the same figures for one setting
#include "Lab.h"
#include "measure/Wav.h"
#include <immintrin.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <new>
#include <tuple>
using namespace tkt;
using namespace tkt::lab;

static std::size_t taken = 0;
void* operator new (std::size_t n) { taken += n; if (void* p = std::malloc (n)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

static constexpr std::array mine { PedalType::Kide, PedalType::Avanto, PedalType::Tuisku, PedalType::Revontuli, PedalType::Napa, PedalType::Kaiku, PedalType::Usva };
static std::string riff;

static void figures (const std::string& name, PedalType type, int mode, const std::vector<Knob>& knobs = {})
{
    const auto& both = places (riff, 48000);
    for (const bool after : { false, true })
    {
        const auto& in = after ? both.after : both.before;
        const auto out = through (*pedal (type, 48000, knobs, mode), in);
        double peakIn = 0, peakOut = 0, step = -200;
        for (std::size_t i = 0; i < in.size(); ++i) { peakIn = std::max<double> (peakIn, std::abs (in.l[i])); peakOut = std::max<double> (peakOut, std::abs (out.l[i])); }
        const int clicks = newClicks (in, out, &step);
        std::printf ("%-22s %-6s in %6.1f  change %+5.2f dB  peak %+5.1f |", name.c_str(), after ? "after" : "before", level (in), levelChange (in, out), db (peakOut) - db (peakIn));
        for (const auto& [a, b] : { std::pair { 25., 60. }, { 60., 120. }, { 120., 250. }, { 250., 500. }, { 500., 1000. }, { 1000., 2000. }, { 2000., 4000. }, { 4000., 8000. }, { 8000., 16000. } })
        {
            static std::map<std::tuple<bool, double>, double> known; // the input's own
            const auto [it, isNew] = known.insert ({ { after, a }, 0 });
            if (isNew) it->second = band (in, a, b);
            std::printf (" %+5.1f", std::clamp (band (out, a, b) - it->second, -99., 99.));
        }
        std::printf (" | L-R likeness over 300 Hz %.2f -> %.2f | clicks %d (%.0f dB) | new %.1f dB\n", likeness (in, 300, 6000), likeness (out, 300, 6000), clicks, step, foreign (in.l, out.l));
    }
}
static std::string label (PedalType type, int mode)
{
    const auto& info = pedalInfo (type);
    std::string s (info.id);
    if (info.numModes > 0) s += " " + std::string (info.modes[static_cast<std::size_t> (mode)]);
    return s;
}

static void survey()
{
    std::printf ("bands: 25-60, 60-120, 120-250, 250-500, 500-1k, 1-2k, 2-4k, 4-8k, 8-16k\n");
    for (const auto type : mine)
        for (int mode = 0; mode < std::max (1, pedalInfo (type).numModes); ++mode) figures (label (type, mode), type, mode);
}

static void rates (const std::string& only)
{
    std::printf ("largest difference in a third octave against 48 kHz, 40 Hz to 9 kHz\n");
    for (const auto type : mine)
        for (int mode = 0; (only.empty() || only == pedalInfo (type).id) && mode < std::max (1, pedalInfo (type).numModes); ++mode)
            for (const bool after : { false, true })
            {
                const auto sound = [&] (int rate) -> const Sound& { const auto& p = places (riff, rate, 2); return after ? p.after : p.before; };
                std::printf ("%-22s %-6s", label (type, mode).c_str(), after ? "after" : "before");
                const auto reference = through (*pedal (type, 48000, {}, mode), sound (48000));
                for (const int rate : { 44100, 88200, 96000, 192000 })
                {
                    const auto w = apart (sound (48000), reference, sound (rate), through (*pedal (type, rate, {}, mode), sound (rate)));
                    std::printf ("  %6d: %+5.2f dB at %5.0f Hz", rate, w.db, w.hz);
                }
                std::printf ("\n");
            }
}

static double seconds() { timespec t; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t); return static_cast<double> (t.tv_sec) + 1e-9 * static_cast<double> (t.tv_nsec); }

/** Lets very small numbers be as slow as they are, for as long as it lives. */
struct NoGuard
{
    NoGuard() noexcept : old (_mm_getcsr()) { _mm_setcsr (old & ~0x8040u); }
    ~NoGuard() { _mm_setcsr (old); }
    unsigned old;
};

static void cpu (int rate)
{
    const DenormalGuard guard;
    const auto& in = places (riff, rate, 2, 0.5).after;
    for (const auto type : mine)
        for (int mode = 0; mode < std::max (1, pedalInfo (type).numModes); ++mode)
        {
            const auto before = taken;
            const auto p = pedal (type, rate, {}, mode);
            const double kb = static_cast<double> (taken - before) / 1024;
            std::vector<double> costs;
            for (int k = 0; k < 7; ++k)
            {
                auto l = in.l, r = in.r;
                double spent = 0;
                for (std::size_t a = 0; a + 128 <= l.size(); a += 128)
                {
                    Context c;
                    c.sampleRate = rate; c.bpm = 108; c.playing = true; c.beat = static_cast<double> (a) / rate * 1.8; c.clean = in.clean.data() + a;
                    const double t = seconds();
                    p->process (l.data() + a, r.data() + a, 128, c);
                    spent += seconds() - t;
                }
                costs.push_back (100 * spent / (static_cast<double> (l.size()) / rate));
            }
            // Then half a minute of nothing, twice: with the guard that the Engine has, and without. The dearest second.
            const auto silence = [&]
            {
                std::vector<float> l (static_cast<std::size_t> (rate)), r (l);
                const std::vector<float> none (l);
                double most = 0;
                for (int second = 0; second < 30; ++second)
                {
                    std::fill (l.begin(), l.end(), 0.0f);
                    std::fill (r.begin(), r.end(), 0.0f);
                    Context c;
                    c.sampleRate = rate; c.bpm = 108; c.clean = none.data();
                    const double t = seconds();
                    p->process (l.data(), r.data(), rate, c);
                    most = std::max (most, 100 * (seconds() - t));
                }
                return most;
            };
            const double silent = silence();
            auto l = in.l, r = in.r;
            Context c;
            c.sampleRate = rate; c.clean = in.clean.data();
            p->process (l.data(), r.data(), static_cast<int> (l.size()), c);
            double bare = 0;
            {
                const NoGuard none;
                bare = silence();
            }
            std::sort (costs.begin(), costs.end());
            std::printf ("%-22s %5.2f %% of a core (%.2f to %.2f), in silence at most %.2f (%.2f unguarded), %6.0f KB, latency %d\n", label (type, mode).c_str(), costs[3], costs.front(), costs.back(), silent, bare, kb, p->latencySamples());
        }
}

static void kide()
{
    // How much of a note is left, on a muted and on an open low string, before and after the amp
    for (const bool after : { false, true })
        for (const float palm : { 0.0f, 0.7f })
        {
            auto in = chug (48000, palm, 1.0);
            const double hz = measure::pitch (measure::Signal (in.l).subspan (4800, 28800), 48000).value_or (34.65);
            const auto clean = in.l;
            if (after) in.l = in.r = amped (in.l, 48000);
            const auto show = [&] (const char* name, const Sound& s)
            {
                auto heard = s;
                if (! after) heard.l = heard.r = amped (s.l, 48000);
                std::printf ("%s %s, %-28s partials over the rest %5.1f dB (100-1k) %5.1f (1-5k), level %+.1f\n", after ? "after" : "before", palm > 0 ? "mute" : "open", name,
                    tonality (heard.l, 48000, hz, 0.05, 0.4, 100, 1000), tonality (heard.l, 48000, hz, 0.05, 0.4, 1000, 5000), level (s, 0, 0.5) - level (in, 0, 0.5));
            };
            show ("dry", in);
            for (const auto& [name, knobs] : std::vector<std::pair<const char*, std::vector<Knob>>> { { "default", {} }, { "all wet", { { 3, 1 } } }, { "bits 0, wet", { { 0, 0 }, { 3, 1 } } }, { "bits .2, wet", { { 0, 0.2 }, { 3, 1 } } },
                     { "rate 0, wet", { { 1, 0 }, { 3, 1 } } }, { "rate .2, wet", { { 1, 0.2 }, { 3, 1 } } }, { "both 0, wet, open", { { 0, 0 }, { 1, 0 }, { 2, 1 }, { 3, 1 } } }, { "both 1, wet, open", { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 } } } })
                show (name, through (*pedal (PedalType::Kide, 48000, knobs), in));
        }
}

static void usva()
{
    std::printf ("size decay | wanted s | falls in s at 250-500, 500-1k, 1-2k, 2-4k, 4-8k | dense after ms | ringing dB at 0.3 and 0.8 of the fall | noise the same | riff: wet level re dry before, after the amp\n");
    for (const double size : { 0.0, 0.45, 1.0 })
        for (const double decay : { 0.0, 0.4, 0.7, 1.0 })
        {
            const double wanted = 0.2 * std::exp2 (6.6 * decay), length = std::min (12.0, 1.3 * wanted + 0.3);
            const std::vector<Knob> knobs { { 0, size }, { 1, decay }, { 3, 0 }, { 4, 1 } };
            const auto x = answer (*pedal (PedalType::Usva, 48000, knobs), 48000, length);
            auto n = noise (0.1, length, 48000).l;
            for (std::size_t i = 0; i < n.size(); ++i) n[i] *= static_cast<float> (std::pow (10, -3.0 * static_cast<double> (i) / 48000 / wanted));
            std::printf ("%4.2f %4.1f | %5.2f |", size, decay, wanted);
            for (const double hz : { 250., 500., 1000., 2000., 4000. }) std::printf (" %5.2f", fallTime (x, 48000, hz, 2 * hz));
            const double window = std::min (1.0, 0.4 * wanted), late = std::min (0.8 * wanted, length - window);
            std::printf (" | %4.0f | %4.1f %4.1f | %4.1f %4.1f |", 1000 * denseAfter (x, 48000), ringing (x, 48000, 0.3 * wanted, window), ringing (x, 48000, late, window), ringing (n, 48000, 0.3 * wanted, window), ringing (n, 48000, late, window));
            for (const bool after : { false, true })
            {
                const auto& in = after ? places (riff, 48000).after : places (riff, 48000).before;
                std::printf (" %+5.1f", levelChange (in, through (*pedal (PedalType::Usva, 48000, knobs), in)));
            }
            std::printf ("\n");
        }
}

int main (int argc, char** argv)
{
    riff = argc > 1 ? argv[1] : "";
    const std::string what = argc > 2 ? argv[2] : "survey";
    if (what == "survey") survey();
    else if (what == "rates") rates (argc > 3 ? argv[3] : "");
    else if (what == "kide") kide();
    else if (what == "usva") usva();
    else if (what == "cpu") cpu (argc > 3 ? std::atoi (argv[3]) : 48000);
    else if (what == "wav" && argc > 3)
    {
        const auto& in = places (riff, 48000).after;
        writeFile (std::string (argv[3]) + "/dry.wav", wavBytes ({ 48000, { in.l, in.r } }));
        for (const auto type : mine)
            for (int mode = 0; mode < std::max (1, pedalInfo (type).numModes); ++mode)
            {
                const auto out = through (*pedal (type, 48000, {}, mode), in);
                writeFile (std::string (argv[3]) + "/" + label (type, mode) + ".wav", wavBytes ({ 48000, { out.l, out.r } }));
            }
    }
    else if (what == "set" && argc > 4)
    {
        for (const auto type : mine)
        {
            const auto& info = pedalInfo (type);
            if (info.id != argv[3]) continue;
            std::vector<Knob> knobs;
            std::string name (info.id);
            for (int a = 5; a < argc; ++a)
            {
                const std::string s = argv[a], id = s.substr (0, s.find ('='));
                name += " " + s;
                for (int k = 0; k < info.numKnobs; ++k)
                    if (info.knobs[static_cast<std::size_t> (k)].id == id) knobs.push_back ({ k, std::atof (s.substr (id.size() + 1).c_str()) });
            }
            figures (name, type, std::atoi (argv[4]), knobs);
        }
    }
    return 0;
}
