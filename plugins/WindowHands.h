#pragma once
#include <juce_core/juce_core.h>
#include <tkt/Engine.h>
#include <array>

/** What a hand does in the window, on its way to the audio thread, which plays it with the next block. Those before
    play() are for the window thread, and false if the audio thread has not come for a while. */
class WindowHands
{
public:
    /** The held chord, or a power chord on the last root, which rings until endStrum(). `position` and `palm` below 0
        leave them to the knob and the wheel. */
    bool strum (bool up, float speed, float velocity, float position = -1.0f, float palm = -1.0f)
    {
        tkt::Stroke s;
        s.up = up;
        s.velocity = velocity;
        s.position = position;
        s.palm = palm;
        return push ({ What::Strum, speed, s });
    }
    bool endStrum() { return push ({ What::EndStrum, 0, {} }); }
    /** One string, on a fret of your choice. */
    bool strike (const tkt::Stroke& s) { return push ({ What::Strike, 0, s }); }
    bool letGo (int string)
    {
        tkt::Stroke s;
        s.string = static_cast<std::uint8_t> (string);
        return push ({ What::LetGo, 0, s });
    }

    /** The riff key that plays the riff as it was written. */
    bool holdRiff (bool down) { return push ({ down ? What::HoldRiff : What::LetRiffGo, 0, {} }); }

    /** Audio thread. */
    void play (tkt::Engine& engine) noexcept
    {
        take ([&engine] (const Gesture& g)
        {
            switch (g.what)
            {
                case What::Strum:    engine.strum (0, g.stroke.up, g.speed, g.stroke.velocity, g.stroke.position, g.stroke.palm); break;
                case What::EndStrum: engine.endStrum (0); break;
                case What::Strike:   engine.perform (g.stroke); break;
                case What::LetGo:    engine.perform (tkt::Release { 0, g.stroke.string }); break;
                case What::HoldRiff:  engine.noteOn (0, tkt::Engine::kRiffHome, 1.0f); break;
                case What::LetRiffGo: engine.noteOff (0, tkt::Engine::kRiffHome); break;
            }
        });
    }
    /** What nobody has played yet. While the audio thread stands still. */
    void forget() noexcept { take ([] (const Gesture&) {}); }

private:
    enum class What { Strum, EndStrum, Strike, LetGo, HoldRiff, LetRiffGo };
    struct Gesture { What what = What::EndStrum; float speed = 0; tkt::Stroke stroke {}; };

    bool push (const Gesture& g)
    {
        const auto scope = fifo_.write (1);
        if (scope.blockSize1 + scope.blockSize2 < 1)
            return false;
        scope.forEach ([&] (int i) { waiting_[static_cast<std::size_t> (i)] = g; });
        return true;
    }
    template <typename Function> void take (Function&& f) noexcept
    {
        fifo_.read (fifo_.getNumReady()).forEach ([&] (int i) { f (waiting_[static_cast<std::size_t> (i)]); });
    }

    std::array<Gesture, 128> waiting_ {};
    juce::AbstractFifo fifo_ { 128 };
};
