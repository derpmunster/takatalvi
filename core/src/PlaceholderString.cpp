#include "PlaceholderString.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace tkt {

static constexpr double kSilence = 1.0e-7; // -140 dB

void PlaceholderString::prepare (double sampleRate, int) { sampleRate_ = sampleRate; reset (1); }

void PlaceholderString::reset (std::uint64_t seed) noexcept
{
    for (std::size_t s = 0; s < voices_.size(); ++s)
    {
        voices_[s] = {};
        voices_[s].noiseRng.reset (seed, 2 * s);
        voices_[s].strokeRng.reset (seed, 2 * s + 1);
    }
}

void PlaceholderString::stroke (const Stroke& s) noexcept
{
    auto& v = voices_[s.string];
    const double frequency = tuning_.frequency (s.string, s.fret) * std::exp2 (s.bendCents / 1200.0);
    const double variation = std::pow (10.0, 0.5 * v.strokeRng.bipolar() / 20.0);
    const double level = 0.17 * s.velocity * variation;
    const double seconds = s.art == Articulation::Dead ? 0.02 : 1.5 + (0.12 - 1.5) * std::clamp (s.palm, 0.0f, 1.0f);

    v.decay = std::exp (-1.0 / (seconds * sampleRate_));
    v.left = static_cast<std::int64_t> (-std::log (kSilence) * seconds * sampleRate_);
    v.noise = 0.1 * level;
    v.noiseDecay = std::exp (-1.0 / (0.002 * sampleRate_));

    for (int k = 0; k < kPartials; ++k)
    {
        auto& p = v.partials[static_cast<std::size_t> (k)];
        const double f = frequency * (k + 1);
        const double w = 2.0 * std::numbers::pi * f / sampleRate_;
        p.re = f < 0.45 * sampleRate_ ? level / (k + 1) : 0.0;
        p.im = 0.0;
        p.cosine = v.decay * std::cos (w);
        p.sine = v.decay * std::sin (w);
    }
}

void PlaceholderString::release (const Release& r) noexcept
{
    auto& v = voices_[r.string];
    if (v.left <= 0)
        return;

    constexpr double seconds = 0.006;
    const double faster = std::exp (-1.0 / (seconds * sampleRate_));
    for (auto& p : v.partials)
    {
        p.cosine *= faster;
        p.sine *= faster;
    }
    v.left = std::min (v.left, static_cast<std::int64_t> (-std::log (kSilence) * seconds * sampleRate_));
}

void PlaceholderString::process (float* mono, int n) noexcept
{
    std::fill_n (mono, n, 0.0f);

    for (auto& v : voices_)
    {
        const int run = static_cast<int> (std::min<std::int64_t> (n, v.left));
        for (int i = 0; i < run; ++i)
        {
            double sum = v.noise * v.noiseRng.bipolar();
            v.noise *= v.noiseDecay;
            for (auto& p : v.partials)
            {
                sum += p.im; // sine phase, so a stroke starts from zero
                const double re = p.re * p.cosine - p.im * p.sine;
                p.im = p.re * p.sine + p.im * p.cosine;
                p.re = re;
            }
            mono[i] += static_cast<float> (sum);
        }
        v.left -= run;
    }
}

} // namespace tkt
