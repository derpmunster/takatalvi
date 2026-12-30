#include "Waves.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <utility>

namespace tkt::machine {

static constexpr double kMost = 1024; // harmonics of the richest saw: down to 17.6 Hz
static double harmonicsOf (int i) noexcept { return kMost * std::exp2 (-0.5 * i); }

/** Sums sines by their level: the length is a power of two. */
static void fromSpectrum (std::vector<std::complex<double>>& x)
{
    const std::size_t n = x.size();
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n / 2;
        for (; j & bit; bit /= 2) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (x[i], x[j]);
    }
    for (std::size_t half = 1; half < n; half *= 2)
        for (std::size_t k = 0; k < half; ++k)
        {
            const auto turn = std::polar (1.0, std::numbers::pi * static_cast<double> (k) / static_cast<double> (half));
            for (std::size_t i = k; i < n; i += 2 * half)
            {
                const auto a = x[i], b = x[i + half] * turn;
                x[i] = a + b;
                x[i + half] = a - b;
            }
        }
}

Waves::Waves()
{
    // At least eight places for a swing of the highest harmonic: what reading between them adds is under -90 dB.
    std::array<int, kCount> bits {};
    std::size_t total = 0;
    for (int i = 0; i < kCount; ++i)
    {
        int b = 11;
        while ((1 << b) < 8 * harmonicsOf (i)) ++b;
        bits[static_cast<std::size_t> (i)] = b;
        total += (std::size_t { 1 } << b) + 3;
    }
    samples_.resize (total);

    float* out = samples_.data();
    for (int i = 0; i < kCount; ++i)
    {
        const int b = bits[static_cast<std::size_t> (i)];
        const std::size_t n = std::size_t { 1 } << b;
        const double most = i == kSine ? 1.0 : harmonicsOf (i);
        std::vector<std::complex<double>> x (n);
        for (int h = 1; h <= static_cast<int> (most); ++h)
        {
            // The last ones fade out, so that going from one wave to the next is not heard.
            const double over = std::max (0.0, (h / most - 0.6) / 0.4), fade = std::cos (0.5 * std::numbers::pi * over);
            x[static_cast<std::size_t> (h)] = { 0.0, h == 1 ? -1.0 : -fade * fade / h };
        }
        fromSpectrum (x);
        for (std::size_t k = 0; k < n + 3; ++k)
            out[k] = static_cast<float> (x[(k + n - 1) % n].real());

        const std::uint32_t rest = (std::uint32_t { 1 } << (32 - b)) - 1;
        waves_[static_cast<std::size_t> (i)] = { out, 32 - b, rest, static_cast<float> (1.0 / (static_cast<double> (rest) + 1.0)) };
        out += n + 3;
    }
}

const Waves& Waves::shared()
{
    static const Waves waves;
    return waves;
}

int Waves::forPitch (double hz) noexcept
{
    return std::clamp (static_cast<int> (std::ceil (2 * std::log2 (std::max (hz, 1.0) * kMost / kTop))), 0, kSine);
}

} // namespace tkt::machine
