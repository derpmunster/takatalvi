#pragma once
#include <juce_core/juce_core.h>
#include <tkt/Engine.h>
#include <array>

/** What a hand does in the window, on its way to the audio thread, which plays it with the next block (Playing.h).
    All but take() are for the window thread, and false if the audio thread has not come for a while. A strike is
    refused first, then damping what has been let go already, and the end of a strike last, so that nothing is left
    ringing because its end was lost. */
class WindowHands
{
public:
    enum class What { Strum, EndStrum, Strike, LetGo, HoldRiff, LetRiffGo };
    struct Gesture
    {
        What what = What::EndStrum;
        bool bass = false;          ///< it is the bass's strings that are touched, not the guitar's
        float speed = 0;
        float ring = 0;             ///< what is let go rings for at least this many seconds from its stroke on
        tkt::Stroke stroke {};
    };

    /** The held chord, or a power chord on the last root, which rings until endStrum(). `position` and `palm` below 0
        leave them to the knob and the wheel. */
    bool strum (bool up, float speed, float velocity, float position = -1.0f, float palm = -1.0f, bool bass = false)
    {
        tkt::Stroke s;
        s.up = up;
        s.velocity = velocity;
        s.position = position;
        s.palm = palm;
        return push ({ What::Strum, bass, speed, 0, s }, kStrikesLeave);
    }
    bool endStrum (float ring = 0, bool bass = false) { return push ({ What::EndStrum, bass, 0, ring, {} }, ring > 0 ? 0 : kDampsLeave); }
    /** One string, on a fret of your choice. A fret past the last one is the one that is fingered, or none. `position`
        and `palm` below 0 as in strum(). */
    bool strike (const tkt::Stroke& s, bool bass = false) { return push ({ What::Strike, bass, 0, 0, s }, kStrikesLeave); }
    bool letGo (int string, float ring = 0, bool bass = false)
    {
        tkt::Stroke s;
        s.string = static_cast<std::uint8_t> (string);
        return push ({ What::LetGo, bass, 0, ring, s }, ring > 0 ? 0 : kDampsLeave);
    }

    /** The riff key that plays the riff as it was written. */
    bool holdRiff (bool down) { return push ({ down ? What::HoldRiff : What::LetRiffGo, false, 0, 0, {} }, down ? kStrikesLeave : 0); }

    /** Audio thread, or any other while that one stands still: `f` gets every gesture in turn. */
    template <typename Function> void take (Function&& f) noexcept
    {
        fifo_.read (fifo_.getNumReady()).forEach ([&] (int i) { f (waiting_[static_cast<std::size_t> (i)]); });
    }
    /** What nobody has played yet. While the audio thread stands still. */
    void forget() noexcept { take ([] (const Gesture&) {}); }

private:
    static constexpr int kStrikesLeave = 32, kDampsLeave = 16; ///< places: more than a hand can hold at once

    bool push (const Gesture& g, int leave = 0)
    {
        if (fifo_.getFreeSpace() <= leave)
            return false;
        const auto scope = fifo_.write (1);
        if (scope.blockSize1 + scope.blockSize2 < 1)
            return false;
        scope.forEach ([&] (int i) { waiting_[static_cast<std::size_t> (i)] = g; });
        return true;
    }

    std::array<Gesture, 128> waiting_ {};
    juce::AbstractFifo fifo_ { 128 };
};
