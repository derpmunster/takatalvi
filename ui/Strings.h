#pragma once
#include "Instrument.h"
#include "Parts.h"
#include <array>

namespace ui {

/** The strings of the instrument on screen, and the fingers on them: what a stroke does to a string, for the eye. A
    struck string swings, wider and longer the lower it is, until nobody would see it move. What sounds is lit until it
    is damped, also when it has stopped moving. A finger lights the place it presses. A muted string swings little, its
    light is paler, the finger is a ring, and the palm lies on it at the bridge.

    Knows nothing of the look of the instrument under them, and takes everything in millimetres. */
class Strings
{
public:
    /** Another instrument. What already sounds is lit at once and does not swing again. */
    void use (const Instrument&);
    void set (int string, const PlayModel::Sounding&);
    void advance (double seconds);

    /** Where this string has to be drawn again since the last time this was asked, or nothing. */
    juce::Rectangle<float> takeChange (int string);
    /** `area` is what will be drawn: strings that are not in it are passed over. */
    void draw (juce::Graphics&, juce::Rectangle<float> area) const;

    bool isLit (int string) const noexcept { return at (string).rings; }
    bool isMoving (int string) const noexcept { return at (string).swing > 0; }
    /** Half the width of what is seen of the swinging string. */
    float swing (int string) const noexcept { return at (string).swing; }
    /** The place where the finger is, 0 for none. It lies between two frets while a note slides. */
    float finger (int string) const noexcept { return at (string).place(); }

private:
    struct String
    {
        std::uint32_t strokes = 0;
        bool rings = false, known = false, changed = true;
        int fret = 0;
        float palm = 0, bend = 0, bendTo = 0;   ///< cents
        float swing = 0, tau = 1, phase = 0, glow = 0;
        juce::Rectangle<float> drawn;           ///< where its last picture is

        /** A small bend up pushes the string aside. Any other change of pitch moves the hand along the neck. */
        bool isPushed() const noexcept { return fret > 0 && bend > 0 && bend <= 250; }
        float place() const noexcept { return isPushed() ? static_cast<float> (fret) : juce::jlimit (0.0f, static_cast<float> (Instrument::frets), static_cast<float> (fret) + bend / 100.0f); }
    };
    String& at (int s) noexcept { return strings_[static_cast<std::size_t> (s)]; }
    const String& at (int s) const noexcept { return strings_[static_cast<std::size_t> (s)]; }
    float push (int string) const noexcept;
    juce::Rectangle<float> extent (int string) const;
    void drawString (juce::Graphics&, int string) const;
    void drawFinger (juce::Graphics&, int string) const;

    const Instrument* instrument_ = nullptr;
    std::array<String, tkt::kMaxStrings> strings_ {};
};

} // namespace ui
