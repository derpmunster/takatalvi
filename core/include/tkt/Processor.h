#pragma once

namespace tkt {

struct Context
{
    double sampleRate = 48000.0;
    double bpm = 120.0;
    double beat = 0.0;              ///< position of the first sample, in quarter notes
    bool playing = false;
    const float* clean = nullptr;   ///< mono clean input for sidechains, n samples, never null in process()
};

/** An amp, a cabinet or a pedal. Works in place on stereo. l and r never alias.

    The output must not depend on how the audio is cut into blocks. Smooth parameters per sample.
    Only prepare() may allocate. */
class Processor
{
public:
    virtual ~Processor() = default;

    virtual void prepare (double sampleRate, int maxBlock) = 0;
    /** Silence, with every parameter already at its target. */
    virtual void reset() noexcept = 0;
    /** `normalised` is 0 to 1. Called on the audio thread, between blocks. */
    virtual void setParam (int index, float normalised) noexcept = 0;
    virtual void process (float* l, float* r, int n, const Context&) noexcept = 0;
    /** Fixed after prepare(). */
    virtual int latencySamples() const noexcept = 0;
};

} // namespace tkt
