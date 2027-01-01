#pragma once
#include "InstrumentChoice.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <vector>

/** The six instruments as plain geometry, in millimetres: where the strings and frets are, and the outlines of the
    parts. Nothing here says how it looks; that is InstrumentPicture's. The mouse and the picture ask the same places,
    so a click always lands on what is seen. */
namespace ui {

using Outline = std::vector<juce::Point<float>>; ///< closed, and drawn the same way round for every solid part

/** Round corners from (x, y, radius). Radius 0 is a sharp corner. */
struct Corner { float x, y, r; };
Outline cornered (const std::vector<Corner>&);
/** A closed curve through the points. */
Outline curved (std::initializer_list<juce::Point<float>>);
Outline boxed (float x0, float y0, float x1, float y1);
Outline disc (juce::Point<float> centre, float radius, int sides = 40);
bool contains (const Outline&, juce::Point<float>) noexcept;
juce::Path pathOf (const Outline&);

/** x runs along the strings from the nut (0) to the bridge (`scale`). y is 0 in the middle of the neck and grows towards
    the lowest string, which is string 0 and lies at the bottom, as in tab. */
struct Instrument
{
    static constexpr int frets = 24;

    struct Pickup
    {
        enum class Kind { Bar, Pole, Slim, Block } kind = Kind::Bar;
        float x = 0;            ///< its middle
        float width = 38;
        bool active = true;     ///< it is the one that is heard
    };
    struct Tuner { int string; juce::Point<float> post, peg; int side; }; ///< side is 1 below the head and -1 above
    struct Dial { juce::Point<float> place; float radius; };

    InstrumentKind kind = InstrumentKind::Rhythm;
    const char* name = "";
    int strings = 9;
    float scale = 711, nut = 8.6f, bridge = 11.9f; ///< the last two are from string to string there
    float margin = 5.5f;                           ///< from the outer string to the edge of the board
    float lowGauge = 3.1f, highGauge = 1.0f;       ///< as they are drawn
    Outline body, head;
    std::vector<Outline> holes;                    ///< through the body
    Outline mouth;                                 ///< of a body that is a skull; or empty
    std::vector<Outline> teeth;                    ///< between the strings
    std::vector<Outline> eyes;                     ///< that light up when it is played
    Outline slot, panel, plate;                    ///< an opening in the head, one with the circuit under it, a steel plate; or empty
    std::vector<Tuner> tuners;
    std::vector<Pickup> pickups;
    std::vector<Dial> dials;
    Dial kill { {}, 0 };                           ///< the button that cuts a guitar off, which the stage draws; a bass has none

    /** Made once. */
    static const Instrument& of (InstrumentKind);

    /** Where a fret's wire is. Between two frets for a pitch between them. */
    float fretX (float fret) const noexcept;
    /** The fret that a finger here presses, 1 to 24, or 0 off the board. */
    int fretAt (float x) const noexcept;
    /** Where the finger stands for this fret, just behind its wire. */
    float fingerX (float fret) const noexcept;
    float spacing (float x) const noexcept { return nut + (bridge - nut) * x / scale; }
    float stringY (int string, float x) const noexcept { return (static_cast<float> (strings - 1) * 0.5f - static_cast<float> (string)) * spacing (x); }
    /** The string within half a gap of this place, or -1. */
    int stringAt (juce::Point<float>) const noexcept;
    float half (float x) const noexcept { return static_cast<float> (strings - 1) * 0.5f * spacing (x) + margin; }
    float gauge (int string) const noexcept;
    float boardEnd() const noexcept { return fretX (frets) + 7.0f; }
    Outline board() const { return { { 0, -half (0) }, { boardEnd(), -half (boardEnd()) }, { boardEnd(), half (boardEnd()) }, { 0, half (0) } }; }
    /** The neck goes on under the board, into the body. */
    Outline heel() const { const float e = boardEnd(), h = half (e); return boxed (e - 26, -h, e + 34, h); }

    /** 0 at the bridge to 1 at the end of the board, as Stroke::position. */
    float pickPlace (float x) const noexcept { return juce::jlimit (0.0f, 1.0f, (scale - x) / (scale - boardEnd())); }

    juce::Path silhouette() const;
};

} // namespace ui
