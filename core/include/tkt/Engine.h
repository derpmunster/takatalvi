#pragma once
#include "EventQueue.h"
#include "Hand.h"
#include "Handover.h"
#include "Models.h"
#include "Params.h"
#include "PedalParams.h"
#include "Processor.h"
#include "RiffPlayer.h"
#include "StringInstrument.h"
#include "TakeHumaniser.h"
#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace tkt {

/** The inner two play only when `guitar_takes` says four. */
enum class Part { GuitarLeft, GuitarRight, Bass, GuitarInnerLeft, GuitarInnerRight };
inline constexpr int kNumParts = 5;

/** Hears every stroke, release and bend at the moment the strings get it. Called on the audio thread. */
class PerformanceObserver
{
public:
    virtual ~PerformanceObserver() = default;
    /** `time` is in samples since the last reset. */
    virtual void played (Part, std::int64_t time, const Stroke&) noexcept = 0;
    virtual void released (Part, std::int64_t time, const Release&) noexcept = 0;
    /** A ringing string moves to `cents` from its fret. The vibrato of pressure() is not told. */
    virtual void bent (Part, std::int64_t, const Bend&) noexcept {}
    /** The guitar's kill switch goes down or comes up, whoever moves it. */
    virtual void killed (std::int64_t, bool /*down*/) noexcept {}
    /** Everything is silent at once, without releases: a reset. On the thread that asked for it. */
    virtual void silenced() noexcept {}
};

class Board;
class KindSwitch;
class PedalValues;

/** The whole sound. One class serves both plugins (D1).

    Instrument: the guitar in two takes or four, and the bass, each with its own strings, seed, chain, level and
    pan, and one master. All guitars get the same strokes and each plays its own take of them (TakeHumaniser).
    The audio passed to process() is overwritten.

    Effect: one guitar chain. The audio passed to process() is the input.

    Pedals stand on a guitar board and a bass board, before and after the amp (CONTRACTS.md, "Pedals and
    boards"). The effect has only the guitar board.

    Kinds of amps and cabinets change in a 20 ms fade, pickups and hands with the next stroke. Two more takes
    join with the next stroke and leave in 20 ms.

    The constructor, prepare(), setBoard(), setRiff(), setOwnCabinet() and collect() allocate or free, and are not
    for the audio thread. Everything else is safe on it, and must be called from one thread at a time. Offsets
    count from the start of the next process(). */
class Engine
{
public:
    enum class Mode { Instrument, Effect };

    /** One model, or several to choose from, by the number that the parameter gives them. A number without a model
        gets the first. All have to be equally late. */
    struct Kinds
    {
        Kinds() = default;
        Kinds (std::nullptr_t) {}
        template <typename P, typename = std::enable_if_t<std::is_base_of_v<Processor, P>>>
        Kinds (std::unique_ptr<P> one) { if (one != nullptr) add (std::move (one)); }
        void add (std::unique_ptr<Processor> p) { models.push_back (std::move (p)); }
        Processor* at (int kind) const noexcept
        {
            return models.empty() ? nullptr : models[kind >= 0 && kind < static_cast<int> (models.size()) ? static_cast<std::size_t> (kind) : 0].get();
        }
        std::vector<std::unique_ptr<Processor>> models;
    };

    /** Any of them may be missing; the sound then passes straight through. An effect has no machine. */
    struct GuitarChain
    {
        std::unique_ptr<Processor> gate;
        Kinds amp, cabinet;
        std::unique_ptr<MachineLayer> machine {};
    };

    struct Models
    {
        std::unique_ptr<StringInstrument> guitarLeft, guitarRight, bass;
        GuitarChain left, right;
        Kinds bassRig;
        std::unique_ptr<Processor> master;
        std::unique_ptr<StringInstrument> guitarInnerLeft {}, guitarInnerRight {}; ///< without them there are always two takes
        GuitarChain innerLeft {}, innerRight {};
    };

    struct Transport
    {
        double bpm = 120.0;
        double beat = 0.0;    ///< at the first sample of the block, in quarter notes
        bool playing = false;
    };

    explicit Engine (Models);          ///< the instrument; the left, the right and the bass strings are needed
    explicit Engine (GuitarChain);     ///< the effect
    ~Engine();

    void prepare (double sampleRate, int maxBlock);

    /** Puts a board in another order. The new order is built here, on the calling thread, and heard a moment
        after the next process(). May run beside process() and the other calls of the audio thread, but not
        beside prepare(), collect() or another setBoard(). The order has to be valid (BoardText.h). */
    void setBoard (BoardKind, const BoardOrder&);
    /** The order that was asked for last. For the thread that calls setBoard(). */
    BoardOrder board (BoardKind) const;
    /** The user's own cabinet, which plays while `cab_model` is kOwnCabinet. Heard a moment after the next process().
        Without one, or with an empty one, the closed four stands in. Same rules as setBoard(). */
    void setOwnCabinet (const Impulse&);

    /** What the riff keys play: a riff with its bass line, if it has one, or no riff. Heard from its first beat at
        once if a riff key is held. The tunings are those of the instruments. Same rules as setBoard(). */
    void setRiff (const Riff* guitar, const Riff* bass = nullptr, const Tuning& = Tuning::guitarStandard(), const Tuning& ofBass = Tuning::bassStandard());
    /** While there is a riff, the notes from 0 up to here that lie below the instrument hold it. The one in the
        middle plays it as it was written, and the others transpose it. */
    static constexpr int kRiffKeys = 24, kRiffHome = 12;
    /** In beats of the riff's metre, or negative. Audio thread. */
    double riffPosition() const noexcept { return riff_.position(); }

    /** Frees what is no longer played, which the setters do too. Same rules as setBoard(). */
    void collect();
    /** Until the last orders, amps and cabinets asked for are the only ones heard. Audio thread. */
    bool isChanging() const noexcept;
    using PedalFactory = std::function<std::unique_ptr<Processor> (PedalType)>;
    /** Other pedals than makePedal()'s, for tests. Before prepare(). */
    void setPedalFactory (PedalFactory);
    using ImpulseFactory = std::function<std::unique_ptr<Processor> (const Impulse&)>;
    /** Other than makeImpulseCabinet(), for tests. Before setOwnCabinet(). */
    void setImpulseFactory (ImpulseFactory f) { makeOwnCabinet_ = std::move (f); }

    /** Silence, and the start of the random sequence. */
    void reset (std::uint64_t seed) noexcept;

    /** The nine-string's. The six-string has its own. */
    void setTuning (const Tuning&) noexcept;
    void setBassTuning (const Tuning&) noexcept;
    /** In the parameter's own unit, as in Params.cpp. Clamped to its range, and a choice to a whole number. */
    void setParam (ParamId, float value) noexcept;
    /** `index` is the place in pedalParams(), and `value` in that parameter's own unit. */
    void setPedalParam (int index, float value) noexcept;

    // What the player does. `keys_play` says whether the guitars or the bass get it, except perform(), which is for the
    // guitars, and performBass(). Riff keys and expression() are for all. With `bass_lock` the bass follows the guitars,
    // unless it is played itself.
    void noteOn (int offset, int note, float velocity, const NoteTouch& = {}) noexcept;
    /** `id` is the MIDI key, or the id that noteOn was given. */
    void noteOff (int offset, int id) noexcept;
    /** Slides a held note to `cents` from its key's own pitch. */
    void bend (int offset, int id, float cents) noexcept;
    void allNotesOff (int offset) noexcept; ///< the bass as well
    void sustain (int offset, bool down) noexcept;
    void pitchWheel (float cents, int offset = 0) noexcept;
    void modWheel (float amount, int offset = 0) noexcept;
    /** Strikes the chord that is held, or a power chord on the last root. `position` and `palm` below 0 leave them
        to the knob and the wheel. */
    void strum (int offset, bool up, float speed, float velocity, float position = -1.0f, float palm = -1.0f) noexcept;
    /** Moving one way strikes down, moving back strikes up, and moving faster strikes harder. 0 to 1. */
    void strumWheel (int offset, float place) noexcept;
    /** Damps a power chord that a strum struck without any key held. */
    void endStrum (int offset) noexcept;
    /** Vibrato on every string that rings, 0 to 1. */
    void pressure (int offset, float amount) noexcept;
    /** Where the pick strikes, 0 to 1, until `pick_position` moves. */
    void pickPosition (int offset, float position) noexcept;
    /** How loud the instruments go into their pedals and amps, 0 to 1. */
    void expression (int offset, float amount) noexcept;
    /** Holds the guitar's kill switch down, or lets it go: what the key Hand::kKill does. Whoever plays the bass hears nothing of it. */
    void kill (const Kill&) noexcept;
    void perform (const Stroke&) noexcept;
    void perform (const Release&) noexcept;
    void performBass (const Stroke&) noexcept;
    void performBass (const Release&) noexcept;
    /** The one that the player plays with: the guitars', or the bass's while playsBass(). */
    Hand& hand() noexcept { return playsBass_ ? bassHand_ : hand_; }
    bool playsBass() const noexcept { return playsBass_; }

    /** Any n. Longer blocks than maxBlock are cut up. */
    void process (float* l, float* r, int n, const Transport&) noexcept;

    /** One part of the last process() call, valid if its n was at most maxBlock. */
    struct PartSignal
    {
        const float* strings;     ///< mono, before the chain, not delayed
        const float *l, *r;       ///< after the chain, level and pan, before the pedals after the amp and the master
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

    /** Gate, amp and cabinet, or the bass's rig in the amp's place. */
    struct Chain
    {
        Chain();
        explicit Chain (GuitarChain);
        ~Chain();
        Chain (Chain&&) noexcept;
        Chain& operator= (Chain&&) noexcept;

        template <typename Function> void every (Function&& f) const
        {
            if (models.gate != nullptr) f (*models.gate);
            for (const auto* kinds : { &models.amp, &models.cabinet })
                for (const auto& p : kinds->models) f (*p);
        }
        int latency() const noexcept;
        void process (float* l, float* r, int n, const Context&, float* spareL, float* spareR) noexcept;

        GuitarChain models;
        std::unique_ptr<KindSwitch> amp, cabinet;
    };

    /** The vibrato of one take. Moves in steps of a few milliseconds, which the strings join up. */
    struct Vibrato
    {
        bool on = false;
        float depth = 0, cents = 0;   // how far it goes, and where it is
        double turn = 0;              // 0 to 1, once round
    };

    struct PartState
    {
        std::unique_ptr<StringInstrument> strings;
        Chain chain;
        TakeHumaniser take;
        EventQueue queue;
        std::int64_t struckAt = 0;    // when this take plays the stroke it was given last
        std::vector<float> clean, layer, l, r;
        std::vector<float> delay;     // makes every part as late as the latest
        std::size_t delayAt = 0;
        Ramp left, right;             // level and pan together
        Ramp panLeft, panRight;       // pan alone, for a part that goes through pedals first
        Ramp volume;                  // of the playing, before the pedals
        Ramp live;                    // 0 while the kill switch is down
        Vibrato vibrato;
        std::array<bool, kMaxStrings> rings {};
        std::array<float, kMaxStrings> bent {}; // where vibrato starts from, in cents from the fret
    };

    /** Passes what a hand does on to the parts that hear it. */
    struct Fan final : PerformanceSink
    {
        Fan (Engine& e, bool isBass) noexcept : engine (e), bass (isBass) {}
        void stroke (const Stroke&) noexcept override;
        void release (const Release&) noexcept override;
        void bend (const Bend&) noexcept override;
        Engine& engine;
        const bool bass;
    };

    /** Passes what a riff plays on to a hand. */
    struct RiffHand final : PerformanceSink
    {
        RiffHand (Engine& e, bool isBass) noexcept : engine (e), bass (isBass) {}
        void stroke (const Stroke&) noexcept override;
        void release (const Release&) noexcept override;
        void bend (const Bend&) noexcept override;
        void kill (const Kill&) noexcept override;
        Engine& engine;
        const bool bass;
        int offset = 0;               // of the riff player's block in ours
    };

    /** Something that the player does, and when. */
    struct Action
    {
        enum class What : std::uint8_t { NoteOn, NoteOff, Bend, AllOff, Sustain, PitchWheel, ModWheel, PickPosition, Strum, StrumWheel, EndStrum,
                                         Stroke, Release, BassStroke, BassRelease, Kill };
        What what = What::AllOff;
        bool on = false;              // the pedal is down, or the strum goes up
        int key = 0;                  // a note, or the id of one
        float amount = 0, speed = 0, position = -1, palm = -1;
        NoteTouch touch {};
        tkt::Stroke stroke {};
        std::int64_t time = 0;
    };
    using What = Action::What;
    static Action simple (What, int key, float amount, bool on = false) noexcept;
    static Action striking (What, const Stroke&) noexcept;

    struct RiffSet { RiffPlayer::ProgramPtr program, six; int root = 0; bool hasBass = false; };
    struct RiffKey { int key = 0, id = 0; float velocity = 0; };
    struct OwnCabinets { std::vector<std::unique_ptr<Processor>> takes; };
    /** The kill switch is down while anybody holds it: the knob, a key, or a riff. */
    enum KillBy : unsigned { KilledByKnob = 1, KilledByKey = 2, KilledByRiff = 4 };
    struct Change { std::int64_t time = 0; enum Kind : std::uint8_t { Pressure, Volume, KeyKills, RiffKills } kind = Pressure; float value = 0; };

    /** Lock to guitar: which note of the guitars the bass plays. */
    struct Lock
    {
        int string = -1, bassString = -1;    // the guitar's and the bass's, or -1
        int note = 0;
        std::int64_t from = 0, heard = 0;    // when the notes that are struck together began, and when the bass plays
        bool gathers = false, any = false;   // while one action goes on, it only looks for the lowest
        std::int64_t first = 0;
        Stroke lowest {};
    };

    /** Where a controller that strums is, and since when it has gone the same way. */
    struct StrumWheel { bool known = false, up = false, struck = false; float at = 0, turn = 0; std::int64_t since = 0, last = 0; };

    static constexpr float kInnerWidth = 0.5f;      ///< where the inner takes stand between the middle and the outer ones
    static constexpr std::int64_t kNever = std::numeric_limits<std::int64_t>::max();

    PartState& part (Part p) noexcept { return parts_[static_cast<std::size_t> (p)]; }
    float value (ParamId p) const noexcept { return params_[static_cast<std::size_t> (p)]; }
    int choice (ParamId p) const noexcept { return static_cast<int> (value (p)); }
    template <typename Function> void everyGuitar (Function&& f) noexcept;   // also the inner ones that do not play
    template <typename Function> void everyChain (Function&& f) noexcept;    // of the guitar, or of the effect
    void applyParam (ParamId) noexcept;
    void applyLevels() noexcept;
    void chooseKinds (bool atOnce) noexcept;
    void takeNews() noexcept;
    void retireCabinet() noexcept;

    // EnginePlaying.cpp: what the player does.
    void does (Action, int offset) noexcept;
    void act (const Action&) noexcept;
    void takeUp (bool bass) noexcept;
    void chooseGuitar() noexcept;
    void tuneGuitars() noexcept;
    const RiffPlayer::Program* programOf (const RiffSet& s) const noexcept { return sixStrings_ ? s.six.get() : s.program.get(); }
    Fan& played() noexcept { return playsBass_ ? bass_ : guitars_; }
    int lowestNote() const noexcept;
    int noteOf (const Stroke& s) const noexcept { return tuning_.midi[s.string] + s.fret; }
    void riffKeyDown (int key, int id, float velocity, std::int64_t time) noexcept;
    void riffKeyUp (int id, std::int64_t time) noexcept;
    void turnStrumWheel (float place, std::int64_t time) noexcept;
    void changes (Change::Kind, int offset, float value) noexcept;
    void setKill (KillBy, bool down) noexcept;
    void playHands (std::int64_t until, const Transport&, std::int64_t blockStart) noexcept;
    template <typename Function> void everyListener (bool bass, Function&& f) noexcept;
    void push (PartState&, const EventQueue::Event&) noexcept;
    void hearGuitar (const Stroke&) noexcept;
    void followGathered() noexcept;
    void follow (const Stroke&) noexcept;
    void letBassGo (int offset) noexcept;
    void nextChange() noexcept;
    bool isLocked() const noexcept { return mode_ == Mode::Instrument && choice (ParamId::BassLock) == 1 && ! playsBass_; }
    bool followsGuitar() const noexcept { return isLocked() && ! (riffRuns_ && riffNow_ != nullptr && riffNow_->hasBass); }

    void setTakes (bool four) noexcept;
    void join (std::int64_t time) noexcept;
    void startInner() noexcept;
    std::uint64_t seedOfJoin (std::size_t take) const noexcept;
    void applyDue() noexcept;
    std::int64_t nextDue() const noexcept;
    static void silence (PartState&, std::uint64_t seed) noexcept;
    void shake (PartState&, float pressure, double hertz) noexcept;
    static void bendString (PartState&, int string) noexcept;
    void renderStrings (std::size_t part, int offset, int n) noexcept;
    Board& boardOf (BoardKind k) const noexcept { return *boards_[static_cast<std::size_t> (k)]; }
    void processRig (BoardKind, float* l, float* r, int offset, int n, const Context&) noexcept;
    void processInstrument (float* l, float* r, int offset, int n, Context) noexcept;
    void processEffect (float* l, float* r, int n, Context) noexcept;

    const Mode mode_;
    std::unique_ptr<Processor> master_;
    std::unique_ptr<PedalValues> pedals_;
    std::array<std::unique_ptr<Board>, 2> boards_;
    std::unique_ptr<Board> innerBoard_;        // what stands before the amp, for the two takes in the middle
    std::vector<PartState> parts_;             // by Part, or none in an effect
    Chain effect_;
    Hand hand_, bassHand_;
    bool playsBass_ = false;                   // the player has the bass in their hands
    Fan guitars_ { *this, false }, bass_ { *this, true };
    std::vector<float> clean_;                 // the input of an effect, or all strings together
    std::vector<float> rigL_, rigR_, rigClean_; // all takes of the guitar, or the bass
    std::vector<float> spareL_, spareR_;       // for a second amp or cabinet while one fades to the other
    std::array<Ramp, 2> rigLevel_;             // of the guitars and of the bass
    Ramp inputGain_, outputGain_;
    std::array<float, kNumParams> params_ {};
    PerformanceObserver* observer_ = nullptr;
    double sampleRate_ = 48000.0;
    std::int64_t clock_ = 0;
    std::uint64_t seed_ = 1;
    int maxBlock_ = 0, partLatency_ = 0, latency_ = 0, dropped_ = 0, joins_ = 0, rampSteps_ = 960;

    bool sixStrings_ = false;
    Tuning nineTuning_ = Tuning::guitarStandard(), tuning_ = nineTuning_, bassTuning_ = Tuning::bassStandard();
    Lock lock_;
    StrumWheel strumWheel_;

    bool four_ = false;                        // four takes play
    std::int64_t joinAt_ = kNever, leaveAt_ = kNever;

    float pressure_ = 0;
    unsigned killed_ = 0;                      // who holds the kill switch down, KillBy
    int killId_ = -1, killSteps_ = 48;         // the key that does, and how long a contact takes
    int vibratoStep_ = 192;
    std::array<Change, 64> changes_ {};        // by time
    int changeCount_ = 0;

    ImpulseFactory makeOwnCabinet_ = makeImpulseCabinet;
    Handover<OwnCabinets> ownCabinets_;
    OwnCabinets *own_ = nullptr, *ownBefore_ = nullptr; // the second still fades out

    RiffPlayer riff_;
    Handover<RiffSet> riffs_;
    RiffSet *riffNow_ = nullptr, *riffBefore_ = nullptr; // the second is let go in the riff player's next block
    RiffHand riffGuitars_ { *this, false }, riffBass_ { *this, true };
    std::array<RiffKey, kRiffKeys> riffKeys_ {};   // held, the last one last
    int riffKeyCount_ = 0;
    bool riffRuns_ = false;                    // it has something to say
    std::int64_t riffTo_ = 0;                  // it has played up to here
    std::array<Action, 256> waiting_ {};       // by time: what the player does while a riff runs
    int waitingCount_ = 0;
};

/** The engine as shipped, from the models of Models.h. */
std::unique_ptr<Engine> createEngine (Engine::Mode);

} // namespace tkt
