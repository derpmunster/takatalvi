#pragma once
#include "EventQueue.h"
#include "Hand.h"
#include "Params.h"
#include "Processor.h"
#include "StringInstrument.h"
#include "TakeHumaniser.h"
#include <memory>
#include <vector>

namespace tkt {

enum class Part { GuitarLeft, GuitarRight, Bass };
inline constexpr int kNumParts = 3;

/** Hears every stroke and release at the moment the strings get it. Called on the audio thread. */
class PerformanceObserver
{
public:
    virtual ~PerformanceObserver() = default;
    /** `time` is in samples since the last reset. */
    virtual void played (Part, std::int64_t time, const Stroke&) noexcept = 0;
    virtual void released (Part, std::int64_t time, const Release&) noexcept = 0;
};

/** The whole sound. One class serves both plugins (D1).

    Instrument: three parts, each with its own strings, seed, chain, level and pan, and one master.
    Both guitars get the same strokes and each plays its own take of them (TakeHumaniser). The audio
    passed to process() is overwritten.

    Effect: one guitar chain. The audio passed to process() is the input.

    Only the constructor and prepare() allocate. Everything else is safe on the audio thread, and
    must be called from one thread at a time. Offsets count from the start of the next process(). */
class Engine
{
public:
    enum class Mode { Instrument, Effect };

    /** Any of them may be missing; the sound then passes straight through. */
    struct GuitarChain { std::unique_ptr<Processor> gate, amp, cabinet; };

    struct Models
    {
        std::unique_ptr<StringInstrument> guitarLeft, guitarRight, bass;
        GuitarChain left, right;
        std::unique_ptr<Processor> bassRig, master;
    };

    struct Transport
    {
        double bpm = 120.0;
        double beat = 0.0;    ///< at the first sample of the block, in quarter notes
        bool playing = false;
    };

    explicit Engine (Models);          ///< the instrument; all three strings are needed
    explicit Engine (GuitarChain);     ///< the effect
    ~Engine();

    void prepare (double sampleRate, int maxBlock);
    /** Silence, and the start of the random sequence. */
    void reset (std::uint64_t seed) noexcept;

    void setTuning (const Tuning&) noexcept;
    void setBassTuning (const Tuning&) noexcept;
    /** In the parameter's own unit, as in Params.cpp. Clamped to its range. */
    void setParam (ParamId, float value) noexcept;

    // What the player does. All of it goes to the guitars, except performBass.
    void noteOn (int offset, int note, float velocity, const NoteTouch& = {}) noexcept;
    /** `id` is the MIDI key, or the id that noteOn was given. */
    void noteOff (int offset, int id) noexcept;
    /** Slides a held note to `cents` from its key's own pitch. */
    void bend (int offset, int id, float cents) noexcept;
    void allNotesOff (int offset) noexcept; ///< the bass as well
    void sustain (int offset, bool down) noexcept;
    void pitchWheel (float cents) noexcept { hand_.setBend (cents); }
    void modWheel (float amount) noexcept { hand_.setPalmWheel (amount); }
    void strum (int offset, bool up, float speed, float velocity) noexcept;
    void perform (const Stroke&) noexcept;
    void perform (const Release&) noexcept;
    void performBass (const Stroke&) noexcept;
    void performBass (const Release&) noexcept;
    Hand& hand() noexcept { return hand_; }

    /** Any n. Longer blocks than maxBlock are cut up. */
    void process (float* l, float* r, int n, const Transport&) noexcept;

    /** One part of the last process() call, valid if its n was at most maxBlock. */
    struct PartSignal
    {
        const float* strings;     ///< mono, before the chain, not delayed
        const float *l, *r;       ///< after the chain, level and pan, before the master
    };
    PartSignal partSignal (Part) const noexcept;
    /** How late the parts are, and the whole sound. */
    int partLatencySamples() const noexcept { return partLatency_; }
    int latencySamples() const noexcept { return latency_; }

    /** Events lost because a queue was full. Anything but 0 is a fault. */
    int droppedEvents() const noexcept { return dropped_; }
    void setObserver (PerformanceObserver* o) noexcept { observer_ = o; }

private:
    /** Moves to its target in a straight line, one step per sample. */
    struct Ramp
    {
        void snap() noexcept { value = target; left = 0; }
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

    struct PartState
    {
        std::unique_ptr<StringInstrument> strings;
        std::vector<Processor*> chain;
        TakeHumaniser take;
        EventQueue queue;
        std::vector<float> clean, l, r;
        std::vector<float> delay;     // makes every part as late as the latest
        std::size_t delayAt = 0;
        Ramp left, right;             // level and pan together
    };

    /** Passes what a hand does on to the parts that hear it. */
    struct Fan final : PerformanceSink
    {
        Fan (Engine& e, int from, int to) noexcept : engine (e), first (from), last (to) {}
        void stroke (const Stroke&) noexcept override;
        void release (const Release&) noexcept override;
        void bend (const Bend&) noexcept override;
        Engine& engine;
        const int first, last;
    };

    PartState& part (Part p) noexcept { return parts_[static_cast<std::size_t> (p)]; }
    std::vector<Processor*> processors() const;
    void applyParam (ParamId) noexcept;
    void applyLevels() noexcept;
    void renderStrings (std::size_t part, int n) noexcept;
    void processInstrument (float* l, float* r, int n, Context) noexcept;
    void processEffect (float* l, float* r, int n, Context) noexcept;

    const Mode mode_;
    Models models_;
    std::vector<PartState> parts_;   // three, or none in an effect
    Hand hand_, bassHand_;
    Fan guitars_ { *this, 0, 2 }, bass_ { *this, 2, 3 };
    std::vector<float> clean_;       // the input of an effect, or all strings together
    Ramp inputGain_, outputGain_;
    std::array<float, kNumParams> params_ {};
    PerformanceObserver* observer_ = nullptr;
    double sampleRate_ = 48000.0;
    std::int64_t clock_ = 0;
    int maxBlock_ = 0, partLatency_ = 0, latency_ = 0, dropped_ = 0, rampSteps_ = 960;
};

/** The engine as shipped, from the models of Models.h. */
std::unique_ptr<Engine> createEngine (Engine::Mode);

} // namespace tkt
