#pragma once
#include "WindowHands.h"
#include <InstrumentChoice.h>
#include <Parts.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <limits>

/** The instrument between the window and the engine: what the window's hand does goes to the strings, and what sounds,
    whoever plays it, comes back to be seen. The audio thread leaves that in atomics and never waits.

    The window and the keys play the same instrument with the same hand, the engine's. When the player takes up the other
    one, all that they held is let go, also here.

    What the hand lets go rings for `ringSeconds` from its stroke on, or as long as it was held if that is longer. So a
    quick flick across the strings is a chord and not a tick, nothing hangs, and closing the window changes nothing. To let
    go of it once more damps it at once. The next strum damps what is left of the one before. What a key, a riff or a
    controller's chord has taken over in the meantime is theirs, and is left alone. A string that somebody only strums
    along with the others stays the window's. */
class Playing final : public ui::PlayModel, public ui::HasInstrument, public tkt::PerformanceObserver
{
public:
    static constexpr float ringSeconds = 2.0f;

    Playing (juce::AudioProcessor&, WindowHands&);

    // ui::PlayModel, for the window thread
    void setRoot (int note) override;
    int root() const override;
    bool strum (bool up, float speed, float velocity, float position = -1.0f, float palm = -1.0f) override;
    void endStrum() override;
    /** On a fret past the last one it is the one that is fingered, or the open string. */
    bool strike (const tkt::Stroke&) override;
    void letGo (int string) override;
    Sounding sounding (tkt::Part, int string) const override;
    tkt::Tuning tuning (tkt::Part) const override;
    bool isKilled() const override { return killed_.load (std::memory_order_relaxed); }
    ui::InstrumentChoice& instrument() override { return instrument_; }

    // The project. Any thread but the audio thread.
    void save (juce::ValueTree&) const;
    /** Nothing goes on sounding from the project before. */
    void load (const juce::ValueTree&);

    // Audio thread.
    /** Before the block's MIDI: what the window has done, and what has rung long enough. `wheel` is the palm of whoever
        does not say one. */
    void begin (tkt::Engine&, float wheel) noexcept;
    /** While the sustain pedal is down nothing ends. */
    void pedal (bool down) noexcept { pedal_ = down; }
    /** After the block. */
    void end (tkt::Engine&, int n) noexcept;

    // While the audio thread stands still.
    void prepare (double sampleRate) noexcept;
    /** The engine has begun anew. */
    void startOver (tkt::Engine&) noexcept;
    /** The host plays no more until prepare(), or until it comes back all the same. */
    void stop() noexcept { nothingSounds(); running_ = false; }

    // tkt::PerformanceObserver
    void played (tkt::Part, std::int64_t, const tkt::Stroke&) noexcept override;
    void released (tkt::Part, std::int64_t, const tkt::Release&) noexcept override;
    void bent (tkt::Part, std::int64_t, const tkt::Bend&) noexcept override;
    void killed (std::int64_t, bool down) noexcept override { killed_.store (down, std::memory_order_relaxed); }
    void silenced() noexcept override { nothingSounds(); }

private:
    using Gesture = WindowHands::Gesture;
    static constexpr std::int64_t kNever = std::numeric_limits<std::int64_t>::max();

    /** What the window's hand has struck and not yet let go of, on one string. */
    struct Mine
    {
        enum class How { Nothing, Single, Chord } how = How::Nothing;
        bool shared = false;                ///< somebody else has struck it since: a riff, or a strum over all that rings
        std::int64_t struck = 0;
        std::int64_t ends = kNever;
        int fret = 0;
    };
    /** A stroke of the window's own that may still be on its way, to know it when it arrives. */
    struct Own { tkt::Stroke stroke {}; std::int64_t until = -1; };
    /** The strings under the window's hand. */
    struct Strings
    {
        void sends (const tkt::Stroke&, std::int64_t until) noexcept;
        bool sent (const tkt::Stroke&, std::int64_t now) const noexcept;
        std::array<Mine, tkt::kMaxStrings> mine {};
        std::array<std::array<Own, 8>, tkt::kMaxStrings> own {};
        std::array<std::uint8_t, tkt::kMaxStrings> nextOwn {};
    };

    static tkt::Part partOf (bool bass) noexcept { return bass ? tkt::Part::Bass : tkt::Part::GuitarLeft; }
    std::atomic<std::uint64_t>& shownAt (tkt::Part p, int s) noexcept { return shown_[static_cast<std::size_t> (p)][static_cast<std::size_t> (s)]; }
    bool someoneListens() const noexcept;
    void nothingSounds() noexcept;
    void takeRoot (tkt::Engine&) noexcept;
    void chooseRoot (tkt::Engine&) noexcept;
    int rootNow (tkt::Engine&) const noexcept;
    void takeUp (tkt::Engine&) noexcept;
    void forgetWhatIsGone (tkt::Engine&) noexcept;
    std::int64_t arrival (const tkt::Stroke&) const noexcept;
    void strum (tkt::Engine&, const Gesture&) noexcept;
    void strike (tkt::Engine&, Gesture, float wheel) noexcept;
    void damp (tkt::Engine&, int string) noexcept;
    void endDue (tkt::Engine&) noexcept;

    juce::AudioProcessor& processor_;
    WindowHands& hands_;
    ui::InstrumentChoice instrument_;
    const tkt::Tuning nineTuning_ = tkt::Tuning::guitarStandard(), sixTuning_ = tkt::Tuning::guitarSix(), bassTuning_ = tkt::Tuning::bassStandard();

    // Window thread: what is held there, on the guitar and on the bass.
    std::array<bool, 2> strumHeld_ {};
    std::array<std::array<bool, tkt::kMaxStrings>, 2> heldString_ {};

    // Between the threads.
    std::array<std::array<std::atomic<std::uint64_t>, tkt::kMaxStrings>, tkt::kNumParts> shown_ {};
    static_assert (std::atomic<std::uint64_t>::is_always_lock_free);
    std::atomic<juce::uint32> lastBlock_ { 0 };             ///< when the audio thread was here
    std::atomic<bool> running_ { false }, killed_ { false };
    std::atomic<juce::uint32> projects_ { 0 }, projectSeen_ { 0 };
    std::atomic<int> wantedRoot_ { -1 };                    ///< a note, and the count of the wishes above it; -1 for none yet
    std::atomic<int> seenRoot_ { -1 }, root_ { 25 };

    // Audio thread.
    Strings strings_;
    bool six_ = false;                      ///< and on which guitar
    bool bass_ = false;                     ///< whose they are, as the engine said last
    double sampleRate_ = 48000;
    std::int64_t now_ = 0;
    bool pedal_ = false;
    int chosenRoot_ = -1, engineRoot_ = -1; ///< as it was chosen, and what the instrument made of it

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Playing)
};
