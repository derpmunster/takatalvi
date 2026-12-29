#pragma once
#include "EventQueue.h"
#include "Hand.h"
#include "Params.h"
#include "Processor.h"
#include "StringInstrument.h"
#include <memory>
#include <vector>

namespace tkt {

/** The whole sound: hand, strings, processors, output. One class serves both plugins (D1).

    Instrument: notes and strokes go in, and the audio passed to process() is overwritten.
    Effect: the audio passed to process() is the input, and there are no strings.

    Only the constructor and prepare() allocate. Everything else is safe on the audio thread, and
    must be called from one thread at a time. Offsets count from the start of the next process(). */
class Engine : private PerformanceSink
{
public:
    enum class Mode { Instrument, Effect };

    struct Transport
    {
        double bpm = 120.0;
        double beat = 0.0;    ///< at the first sample of the block, in quarter notes
        bool playing = false;
    };

    /** `strings` is ignored for an effect. */
    Engine (Mode, std::unique_ptr<StringInstrument> strings, std::vector<std::unique_ptr<Processor>> chain);
    ~Engine() override;

    void prepare (double sampleRate, int maxBlock);
    /** Silence, and the start of the random sequence. */
    void reset (std::uint64_t seed) noexcept;

    void setTuning (const Tuning&) noexcept;
    /** In the parameter's own unit, as in Params.cpp. Clamped to its range. */
    void setParam (ParamId, float value) noexcept;

    void noteOn (int offset, int note, float velocity) noexcept;
    void noteOff (int offset, int note) noexcept;
    void allNotesOff (int offset) noexcept;
    void strum (int offset, bool up, float speed, float velocity) noexcept;
    void perform (const Stroke&) noexcept;
    void perform (const Release&) noexcept;
    Hand& hand() noexcept { return hand_; }

    /** Any n. Longer blocks than maxBlock are cut up. */
    void process (float* l, float* r, int n, const Transport&) noexcept;

    /** The signal before the amp for the last process() call. Valid if its n was at most maxBlock. */
    const float* cleanSignal() const noexcept { return clean_.data(); }
    int latencySamples() const noexcept { return latency_; }
    /** Events lost because the queue was full. Anything but 0 is a fault. */
    int droppedEvents() const noexcept { return dropped_; }

private:
    void stroke (const Stroke&) noexcept override;
    void release (const Release&) noexcept override;
    void renderStrings (int n) noexcept;
    void processChunk (float* l, float* r, int n, const Transport&) noexcept;

    /** Moves to its target in a straight line, one step per sample. */
    struct Ramp
    {
        void snap (float v) noexcept { value = target = v; left = 0; }
        void aim (float v, int steps) noexcept
        {
            if (v == target) return;
            target = v; left = steps; step = (target - value) / static_cast<float> (steps);
        }
        float next() noexcept
        {
            if (left > 0) value = --left == 0 ? target : value + step;
            return value;
        }
        float value = 1.0f, target = 1.0f, step = 0.0f;
        int left = 0;
    };

    const Mode mode_;
    std::unique_ptr<StringInstrument> strings_;
    std::vector<std::unique_ptr<Processor>> chain_;
    Hand hand_;
    EventQueue queue_;
    std::vector<float> clean_;
    Ramp inputGain_, outputGain_;
    std::array<float, kNumParams> params_ {};
    double sampleRate_ = 48000.0;
    std::int64_t clock_ = 0;
    int maxBlock_ = 0, latency_ = 0, dropped_ = 0, rampSteps_ = 960;
};

/** The engine as shipped. This is the one place that names the string model and the amp, so a new
    model is plugged in at Factory.cpp and nowhere else. */
std::unique_ptr<Engine> createEngine (Engine::Mode);

} // namespace tkt
