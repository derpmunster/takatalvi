#include "Filters.h"
#include <tkt/Models.h>

namespace tkt {
using namespace tone;

namespace {

/** A closed box with four 12-inch speakers and one microphone, as filters and a few reflections. The
    curve is drawn by hand from what such a box does: its tuning near 80 Hz, a thump above that, cone
    break-up as uneven peaks from 1 to 5 kHz, and a steep end near 5 kHz. No recorded impulse response. */
class GuitarCabinet final : public Processor
{
public:
    void prepare (double sampleRate, int) override
    {
        rate_ = sampleRate;
        for (auto& p : slide_) p.prepare (sampleRate);
        line_.assign (static_cast<std::size_t> (0.02 * sampleRate) + 2, D2 (0.0));
        for (std::size_t i = 0; i < kEchoes; ++i) tap_[i] = kEchoMs[i] * 0.001 * sampleRate;
        box_.c = highPass (72, 1.1, rate_);
        thump_.c = bell (118, 3, 1.1, rate_);
        for (std::size_t i = 0; i < kCone.size(); ++i) cone_[i].c = matchedBell (kCone[i].hz, kCone[i].db, kCone[i].q, rate_);
        dull_.set (2500, rate_);
        reset();
    }
    void reset() noexcept override
    {
        for (std::size_t i = 0; i < slide_.size(); ++i) { slide_[i].aim (param_[i]); slide_[i].snap(); used_[i] = -1; }
        grid_ = {};
        for (auto* b : { &box_, &thump_, &near_, &presence_, &end1_, &end2_ }) b->clear();
        for (auto& b : cone_) b.clear();
        dull_.clear();
        std::fill (line_.begin(), line_.end(), D2 (0.0));
        at_ = 0;
        tune (0);
    }
    void setParam (int index, float normalised) noexcept override
    {
        if (index < 0 || index > 1) return;
        const auto i = static_cast<std::size_t> (index);
        if (readParam (normalised, param_[i])) slide_[i].aim (param_[i]);
    }
    void process (float* l, float* r, int n, const Context&) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            slide_[0].next();
            const double far = slide_[1].next();
            if (grid_()) tune (Grid::kStep);

            D2 x = thump_ (box_ (D2 (tame (l[i]), tame (r[i]))));
            for (auto& b : cone_) x = b (x);
            x = end2_ (end1_ (presence_ (near_ (x))));

            // The other speakers, the back of the box, the floor and the wall answer a little later and duller.
            line_[at_] = dull_.low (x);
            for (std::size_t k = 0; k < kEchoes; ++k)
                x = x + echo (tap_[k]) * D2 (kEcho[k] * (k < 2 ? 1.0 : 0.15 + 0.85 * far));
            at_ = at_ + 1 == line_.size() ? 0 : at_ + 1;

            x = x * D2 (gain_.next());
            l[i] = static_cast<float> (x.left());
            r[i] = static_cast<float> (x.right());
        }
    }
    int latencySamples() const noexcept override { return 0; }

private:
    struct Peak { double hz, db, q; };
    static constexpr std::array<Peak, 6> kCone { { { 420, 1.5, 0.9 }, { 1150, -1.0, 1.6 }, { 1720, 2.0, 3.0 }, { 2450, 4.5, 2.2 }, { 3150, -3.0, 4.0 }, { 3900, 5.0, 2.6 } } };
    static constexpr std::size_t kEchoes = 5;
    static constexpr std::array<double, kEchoes> kEchoMs { 0.37, 1.31, 3.9, 7.3, 11.7 };
    static constexpr std::array<double, kEchoes> kEcho { 0.16, -0.14, -0.20, 0.15, -0.11 };

    /** Between two samples, so that a reflection comes at the same time at every rate. */
    D2 echo (double delay) const noexcept
    {
        const auto whole = static_cast<std::size_t> (delay);
        const double part = delay - static_cast<double> (whole);
        const auto a = at_ >= whole ? at_ - whole : at_ + line_.size() - whole;
        const auto b = a == 0 ? line_.size() - 1 : a - 1;
        return line_[a] * D2 (1 - part) + line_[b] * D2 (part);
    }
    void tune (int samples) noexcept
    {
        const double edge = slide_[0].now(), far = slide_[1].now();
        if (edge == used_[0] && far == used_[1]) return;
        used_ = { edge, far };
        near_.go (lowShelf (150, 2.5 - 6 * far, rate_), samples);                             // a close microphone lifts the lows
        presence_.go (matchedBell (3300, 3.5 - 9 * edge - 1.5 * far, 0.8, rate_), samples);   // the cone's centre is brighter than its edge
        const double end = 7400 * std::exp2 (-0.9 * edge - 0.25 * far);
        end1_.go (matchedLowPass (end, 1.05, rate_), samples);
        end2_.go (matchedLowPass (end * 1.12, 0.6, rate_), samples);
        gain_.go (fromDb (1.5 * edge + 1.5 * far), samples);
    }

    double rate_ = 48000;
    Ramp gain_;
    Grid grid_;
    std::array<double, 2> param_ { 0.3, 0.25 }, used_ {};
    std::array<Slide, 2> slide_;
    std::array<double, kEchoes> tap_ {};
    std::array<Biquad, 6> cone_;
    Biquad box_, thump_, near_, presence_, end1_, end2_;
    Pole dull_;
    std::vector<D2> line_;
    std::size_t at_ = 0;
};

} // namespace

std::unique_ptr<Processor> makeGuitarCabinet() { return std::make_unique<GuitarCabinet>(); }

} // namespace tkt
