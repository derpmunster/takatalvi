// Plays every kind and every technique of the real instruments. Built and run by tools/bench/techniques.sh.
//   techniques one <file.wav> <guitar|bass> <kind> <string> <fret> <articulation> <velocity> <palm> <position> <up> <seconds> <seed> <rate>
//   techniques levels      each kind against the first at the same stroke, dB over the first 0.45 s, and its peak
//   techniques cost        CPU of each kind and technique, % of a core
#include "measure/Measure.h"
#include "measure/Wav.h"
#include <tkt/DenormalGuard.h>
#include <tkt/Models.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <string>
#include <vector>
using namespace tkt;
static const char* const kArts[] = { "open", "palm", "dead", "hammer", "pull", "slide", "vibrato", "harmonic", "pinch", "scrape" };
static const char* const kKinds[2][3] = { { "tight", "thick", "clear" }, { "pick", "finger", "slap" } };

static std::unique_ptr<StringInstrument> make (bool bass, int kind, int rate, std::uint64_t seed)
{
    auto i = bass ? makeBass (static_cast<BassHand> (kind)) : makeGuitar (static_cast<PickupKind> (kind));
    i->prepare (rate, 512); i->setTuning (bass ? Tuning::bassStandard() : Tuning::guitarStandard()); i->reset (seed);
    return i;
}
static std::vector<float> play (bool bass, int kind, const Stroke& s, double seconds, std::uint64_t seed = 1, int rate = 48000)
{
    const auto i = make (bass, kind, rate, seed);
    std::vector<float> x (static_cast<std::size_t> (seconds * rate));
    i->stroke (s);
    for (std::size_t a = 0; a < x.size(); a += 512) i->process (x.data() + a, static_cast<int> (std::min<std::size_t> (512, x.size() - a)));
    return x;
}
static Stroke hit (int string, int fret, Articulation art, float velocity, float palm, float position = 0.2f, bool up = false)
{
    Stroke s; s.string = static_cast<std::uint8_t> (string); s.fret = static_cast<std::uint8_t> (fret); s.art = art; s.velocity = velocity; s.palm = palm; s.position = position; s.up = up; return s;
}
static double middle (std::vector<double> v) { std::sort (v.begin(), v.end()); return v[v.size() / 2]; }

static void levels()
{
    struct Case { const char* name; Articulation art; int fret; float velocity, palm; };
    const Case cases[] = { { "open", Articulation::Open, 0, 1, 0 }, { "soft", Articulation::Open, 0, .4f, 0 }, { "fret 5", Articulation::Open, 5, .8f, 0 }, { "fret 12", Articulation::Open, 12, .8f, 0 }, { "fret 24", Articulation::Open, 24, .8f, 0 }, { "palm .3", Articulation::PalmMute, 0, .8f, .3f }, { "palm .7", Articulation::PalmMute, 0, .8f, .7f }, { "palm 1", Articulation::PalmMute, 0, .8f, 1 }, { "dead", Articulation::Dead, 0, .8f, 0 }, { "harmonic 12", Articulation::NaturalHarmonic, 12, .8f, 0 }, { "harmonic 5", Articulation::NaturalHarmonic, 5, .8f, 0 }, { "harmonic 3", Articulation::NaturalHarmonic, 3, .8f, 0 }, { "pinch 3", Articulation::PinchHarmonic, 3, 1, 0 }, { "vibrato 7", Articulation::Vibrato, 7, .8f, 0 }, { "scrape", Articulation::Scrape, 0, .8f, 0 } };
    for (const bool bass : { false, true })
        for (const auto& c : cases)
        {
            double worst[3] {}, sum[3] {}, top[3] { -99, -99, -99 }, first = 0; const int strings = bass ? 5 : 9;
            std::string each;
            for (int s = 0; s < strings; ++s)
            {
                double ref = 0;
                for (int k = 0; k < 3; ++k)
                {
                    std::vector<double> l, p;
                    for (std::uint64_t seed = 1; seed <= 9; ++seed) { const auto x = play (bass, k, hit (s, c.fret, c.art, c.velocity, c.palm), 0.45, seed); l.push_back (measure::rmsDb (x)); p.push_back (measure::samplePeakDb (x)); }
                    const double m = middle (l); if (k == 0) { ref = m; first += m / strings; }
                    if (std::abs (m - ref) > std::abs (worst[k])) worst[k] = m - ref;
                    sum[k] += (m - ref) / strings; top[k] = std::max (top[k], middle (p));
                }
            }
            std::printf ("%-7s %-12s %s %6.1f dB, peak %5.1f", bass ? "bass" : "guitar", c.name, kKinds[bass][0], first, top[0]);
            for (int k = 1; k < 3; ++k) std::printf (" | %s mean %+5.2f worst %+5.2f peak %5.1f", kKinds[bass][k], sum[k], worst[k], top[k]);
            std::printf ("\n");
        }
}

static double cost (bool bass, int kind, Articulation art, int fret, int rate)
{
    const DenormalGuard guard;
    std::vector<double> r; std::unique_ptr<StringInstrument> two[2]; for (auto& t : two) t = make (bass, kind, rate, 1);
    for (int k = 0; k < 9; ++k)
    {
        float x[128]; const int blocks = 2 * rate / 128; timespec a, b; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &a);
        for (int i = 0; i < blocks; ++i) for (auto& t : two) { if (i % (blocks / 4) == 0) for (int s = 0; s < (bass ? 5 : 9); ++s) t->stroke (hit (s, fret, art, 1, 0)); t->process (x, 128); }
        clock_gettime (CLOCK_THREAD_CPUTIME_ID, &b); r.push_back (100 * (static_cast<double> (b.tv_sec - a.tv_sec) + 1e-9 * static_cast<double> (b.tv_nsec - a.tv_nsec)) / 2);
    }
    return middle (r);
}

/** Microseconds of one stroke with the 2.7 ms after it, less what the same time costs without it: what a block may have to carry. */
static double strokeCost (bool bass, int kind, Articulation art, int fret, int rate)
{
    const DenormalGuard guard;
    const auto i = make (bass, kind, rate, 1); std::vector<float> x (static_cast<std::size_t> (rate / 375)); const int n = static_cast<int> (x.size());
    const auto now = [] { timespec t; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t); return 1e6 * static_cast<double> (t.tv_sec) + 1e-3 * static_cast<double> (t.tv_nsec); };
    std::vector<double> r;
    for (int k = 0; k < 400; ++k)
    {
        const int s = k % (bass ? 5 : 9);
        const double a = now(); i->process (x.data(), n);
        const double b = now(); i->stroke (hit (s, fret, art, 1, 0)); i->process (x.data(), n);
        const double c = now(); r.push_back ((c - b) - (b - a));
    }
    return middle (r);
}

int main (int argc, char** argv)
{
    const std::string what = argc > 1 ? argv[1] : "";
    if (what == "one" && argc > 14)
    {
        int art = 0; while (art < 9 && std::string (kArts[art]) != argv[7]) ++art;
        const auto x = play (std::string (argv[3]) == "bass", std::atoi (argv[4]), hit (std::atoi (argv[5]), std::atoi (argv[6]), static_cast<Articulation> (art), std::strtof (argv[8], nullptr), std::strtof (argv[9], nullptr), std::strtof (argv[10], nullptr), std::atoi (argv[11]) != 0), std::atof (argv[12]), static_cast<std::uint64_t> (std::atoi (argv[13])), std::atoi (argv[14]));
        writeFile (argv[2], wavBytes ({ std::atoi (argv[14]), { x } }));
        return 0;
    }
    if (what == "levels") { levels(); return 0; }
    if (what == "cost")
        for (const int rate : { 48000, 192000 })
        {
            std::printf ("two takes, every string struck twice a second, %d Hz, %% of a core\n", rate);
            for (const bool bass : { false, true })
                for (int k = 0; k < 3; ++k) std::printf ("  %-6s %-6s open     %.2f, one stroke %.0f us\n", bass ? "bass" : "guitar", kKinds[bass][k], cost (bass, k, Articulation::Open, 0, rate), strokeCost (bass, k, Articulation::Open, 0, rate));
            for (const auto art : { Articulation::Vibrato, Articulation::NaturalHarmonic, Articulation::PinchHarmonic, Articulation::Scrape })
                std::printf ("  guitar tight  %-8s %.2f, one stroke %.0f us\n", kArts[static_cast<int> (art)], cost (false, 0, art, 5, rate), strokeCost (false, 0, art, 5, rate));
        }
    return what == "cost" ? 0 : 1;
}
