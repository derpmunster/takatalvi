#pragma once
#include "InstrumentStrings.h"
#include <array>
#include <vector>

namespace ui {

/** What manga draws round a guitar that is being played: lines of speed that reach in from the edges, lightning from the
    strings, and eyes that trail fire. It can be switched off.

    It moves twelve times a second, as anime does, and not with every picture of the screen. Nothing here lights a whole
    area up: only thin lines come and go, and the large bolts at most three times a second, because faster flashes can make
    people ill. */
class Lightning
{
public:
    static constexpr double frame = 1.0 / 12.0, leastBetweenLarge = 1.0 / 3.0;

    void use (const Instrument&);
    void setOn (bool);
    bool isOn() const noexcept { return on_; }
    /** What can be seen, in millimetres. */
    void setView (juce::Rectangle<float> v) { view_ = v; }

    /** A string was struck here. */
    void strike (int string, juce::Point<float> place, float velocity, float palm);
    /** Moves on by this much time. `rings` says which strings do. */
    void advance (double seconds, const Strings& rings);
    /** Whether it has to be drawn again, all of it. */
    bool takeChange() { return std::exchange (changed_, false); }

    void drawBehind (juce::Graphics&) const;  ///< the lines of speed, which are short when nobody plays
    void drawFire (juce::Graphics&, float glow) const; ///< under the eyes, as much as they glow
    void draw (juce::Graphics&) const;        ///< the bolts, over everything

    float energy() const noexcept { return energy_; }
    int bolts() const noexcept { return static_cast<int> (bolts_.size()); }
    int large() const noexcept { return large_; } ///< how many large ones there have been

private:
    using P = juce::Point<float>;
    struct Bolt { P from, to; float width = 3; int left = 3, of = 3; bool forks = false; std::vector<std::vector<P>> lines; };
    void add (P from, P to, float width, int frames, bool forks);
    void shape (Bolt&);
    std::vector<P> jagged (P from, P to);
    float between (float a, float b) { return a + (b - a) * random_.nextFloat(); }

    const Instrument* instrument_ = nullptr;
    juce::Rectangle<float> view_;
    std::vector<Bolt> bolts_;
    juce::Random random_ { 9 };
    bool on_ = true, changed_ = false;
    float energy_ = 0;                        ///< of the last strokes, 0 to 1
    double clock_ = 0, sinceLarge_ = 1, untilSpark_ = 0;
    int large_ = 0, side_ = 0;
    struct Hit { P place; float velocity = 0, palm = 0; int strings = 0; } hit_; ///< what was struck since the last frame
};

} // namespace ui
