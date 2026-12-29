#pragma once
#include <tkt/Rng.h>
#include <tkt/StringInstrument.h>

namespace tkt {

/** PLACEHOLDER, not the sound of Takatalvi. Four decaying sines and a tick of noise per string, so
    that the build, the renderer and the tests have something to work on until the real model
    arrives. Delete it then. */
class PlaceholderString final : public StringInstrument
{
public:
    void prepare (double sampleRate, int maxBlock) override;
    void reset (std::uint64_t seed) noexcept override;
    void setTuning (const Tuning& t) noexcept override { tuning_ = t; }
    void stroke (const Stroke&) noexcept override;
    void release (const Release&) noexcept override;
    void process (float* mono, int n) noexcept override;

private:
    static constexpr int kPartials = 4;

    struct Partial { double re = 0, im = 0, cosine = 1, sine = 0; };
    struct Voice
    {
        std::array<Partial, kPartials> partials;
        Rng noiseRng, strokeRng;
        double decay = 0;              // per sample
        double noise = 0, noiseDecay = 0;
        std::int64_t left = 0;         // samples until it is inaudible
    };

    Tuning tuning_ = Tuning::guitarStandard();
    std::array<Voice, kMaxStrings> voices_ {};
    double sampleRate_ = 48000.0;
};


} // namespace tkt
