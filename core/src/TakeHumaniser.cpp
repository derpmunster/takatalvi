#include <tkt/TakeHumaniser.h>
#include <algorithm>
#include <cmath>

namespace tkt {

void TakeHumaniser::reset (std::uint64_t seed) noexcept
{
    rng_.reset (seed, 77);
    wander_ = rng_.gaussian();
    handLate_ = 0;
    handTime_ = -1;
    inHand_ = 0;
    late_.fill (0);
    last_.fill (0);
}

Stroke TakeHumaniser::stroke (std::int64_t& time, const Stroke& wanted) noexcept
{
    const float feel = rng_.gaussian(), error = rng_.gaussian(), force = rng_.gaussian(), place = rng_.gaussian();

    if (time != handTime_)
    {
        // Seconds. The middle is far enough from 0 that most strokes are not cut off there.
        wander_ = 0.85 * wander_ + 0.527 * static_cast<double> (feel); // keeps a deviation of 1
        handLate_ = std::clamp (0.0055 + 0.0015 * wander_ + 0.0016 * static_cast<double> (error), 0.0, kLatest - 0.001);
        handTime_ = time;
        inHand_ = 0;
    }
    const double late = std::min (kLatest, handLate_ + 0.0007 * inHand_++);

    const auto s = static_cast<std::size_t> (wanted.string);
    const auto played = std::max (last_[s], time + static_cast<std::int64_t> (std::llround (late * sampleRate_)));
    late_[s] = played - time;
    last_[s] = played;
    time = played;

    auto stroke = wanted;
    stroke.velocity = std::clamp (wanted.velocity * (0.97f + 0.035f * force), 0.0f, 1.0f);
    stroke.position = std::clamp (wanted.position + 0.02f * place, 0.0f, 1.0f);
    return stroke;
}

} // namespace tkt
