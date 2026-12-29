#include "Filters.h"
#include <tkt/Models.h>

namespace tkt {
using namespace tone;

namespace {

/** Glue, then a limiter that looks ahead and measures between the samples. */
class Master final : public Processor
{
public:
    void prepare (double sampleRate, int) override
    {
        amount_.prepare (sampleRate);
        key_.set (90, sampleRate);
        level_.set (0.025, 0.140, sampleRate); // lets the front of a stroke through
        times_ = sampleRate < 70000 ? 4 : 2;
        window_ = static_cast<int> (0.0015 * sampleRate);
        recover_ = perSample (0.060, sampleRate);
        delay_ = kHalf + window_;
        design();
        sound_.assign (static_cast<std::size_t> (delay_ + 1), D2 (0.0));
        gains_.assign (static_cast<std::size_t> (window_), kOne);
        lows_.assign (static_cast<std::size_t> (window_ + 2), {});
        reset();
    }
    void reset() noexcept override
    {
        amount_.aim (param_); amount_.snap();
        key_.clear(); level_.clear();
        std::fill (sound_.begin(), sound_.end(), D2 (0.0));
        past_.fill (D2 (0.0));
        std::fill (gains_.begin(), gains_.end(), kOne);
        sum_ = kOne * window_;
        soundAt_ = gainAt_ = 0; pastAt_ = 0;
        first_ = count_ = 0; clock_ = 0;
        gain_ = 1;
    }
    void setParam (int index, float normalised) noexcept override
    {
        if (index == 0 && readParam (normalised, param_)) amount_.aim (param_);
    }
    void process (float* l, float* r, int n, const Context&) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            D2 x (tame (l[i]), tame (r[i]));

            // Glue: one level for both sides, 2 to 1 over a soft knee, with the gain given back.
            const double amount = amount_.next();
            const D2 k = abs (key_.high (x));
            const double over = level_ (D2 (std::max (k.left(), k.right()))).left() * 12 * amount;
            x = x * D2 ((1 + 2.2 * amount) / std::sqrt (std::sqrt (1 + over * over)));

            const double g = limit (peakNow (x));
            const D2 y = delayed (x) * D2 (g);
            l[i] = static_cast<float> (y.left());
            r[i] = static_cast<float> (y.right());
        }
    }
    int latencySamples() const noexcept override { return delay_; }

private:
    static constexpr int kHalf = 24;                       // the interpolator's delay
    static constexpr int kTaps = 2 * kHalf;
    static constexpr std::int64_t kOne = std::int64_t (1) << 40; // gains are whole numbers, so their running sum is exact
    static constexpr double kCeiling = 0.842;              // -1.5 dBTP: a short interpolator misses a little near the top

    void design() noexcept
    {
        for (int phase = 1; phase < times_; ++phase)
        {
            double sum = 0;
            auto& t = taps_[static_cast<std::size_t> (phase - 1)];
            for (int k = 0; k < kTaps; ++k)
            {
                const double at = k - kHalf + static_cast<double> (phase) / times_; // from the wanted point
                const double w = std::cos (kPi * at / (2 * kHalf + 1));
                t[static_cast<std::size_t> (k)] = std::sin (kPi * at) / (kPi * at) * w * w;
                sum += t[static_cast<std::size_t> (k)];
            }
            for (auto& v : t) v /= sum;
        }
    }

    /** The highest value from sample now - kHalf to the one after it. */
    double peakNow (D2 x) noexcept
    {
        pastAt_ = pastAt_ == 0 ? kTaps - 1 : pastAt_ - 1;
        past_[static_cast<std::size_t> (pastAt_)] = past_[static_cast<std::size_t> (pastAt_ + kTaps)] = x;
        const D2* p = past_.data() + pastAt_;
        D2 top = max (abs (p[kHalf]), abs (p[kHalf - 1]));
        for (int phase = 0; phase + 1 < times_; ++phase)
        {
            const double* t = taps_[static_cast<std::size_t> (phase)].data();
            D2 y (0.0);
            for (int k = 0; k < kTaps; ++k) y = y + p[k] * D2 (t[k]);
            top = max (top, abs (y));
        }
        return std::max (top.left(), top.right());
    }

    /** Down in time for the peak, in a straight line; back up slowly. */
    double limit (double peak) noexcept
    {
        const double wanted = peak > kCeiling ? kCeiling / peak : 1.0;

        // The lowest wish of the last window_ + 1 samples. lows_ is a ring of rising wishes.
        const int size = static_cast<int> (lows_.size());
        const auto entry = [&] (int i) -> Low& { return lows_[static_cast<std::size_t> ((first_ + i) % size)]; };
        while (count_ > 0 && entry (count_ - 1).gain >= wanted) --count_;
        entry (count_++) = { wanted, clock_ };
        while (entry (0).at < clock_ - window_) { first_ = (first_ + 1) % size; --count_; }
        ++clock_;
        const double lowest = entry (0).gain;

        gain_ = std::min (lowest, gain_ + (lowest - gain_) * recover_);
        const auto whole = static_cast<std::int64_t> (gain_ * static_cast<double> (kOne));
        auto& oldest = gains_[static_cast<std::size_t> (gainAt_)];
        sum_ += whole - oldest;
        oldest = whole;
        gainAt_ = gainAt_ + 1 == window_ ? 0 : gainAt_ + 1;
        return static_cast<double> (sum_) / (static_cast<double> (kOne) * window_);
    }

    D2 delayed (D2 x) noexcept
    {
        sound_[static_cast<std::size_t> (soundAt_)] = x;
        soundAt_ = soundAt_ == delay_ ? 0 : soundAt_ + 1;
        return sound_[static_cast<std::size_t> (soundAt_)];
    }

    struct Low { double gain = 1; std::int64_t at = 0; };
    double param_ = 0.5;
    Slide amount_;
    Pole key_;
    Follower level_;
    int times_ = 4, window_ = 72, delay_ = 84;
    double recover_ = 0, gain_ = 1;
    std::array<std::array<double, kTaps>, 3> taps_ {};
    std::array<D2, 2 * kTaps> past_ {};
    std::vector<D2> sound_;
    std::vector<std::int64_t> gains_;
    std::vector<Low> lows_;
    std::int64_t sum_ = 0, clock_ = 0;
    int soundAt_ = 0, gainAt_ = 0, pastAt_ = 0, first_ = 0, count_ = 0;
};

} // namespace

std::unique_ptr<Processor> makeMaster() { return std::make_unique<Master>(); }

} // namespace tkt
