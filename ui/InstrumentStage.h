#pragma once
#include "InstrumentPicture.h"
#include "Lightning.h"
#include "Look.h"
#include "Parts.h"
#include "InstrumentStrings.h"
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>

namespace ui {

/** When a hand that moves across the strings has strummed, and how fast. The same rule as the engine's strum
    controller (Engine::strumWheel), so that the same movement gives the same strum from both: once for every movement
    one way, again when the hand turns back or has rested. */
class StrumTurn
{
public:
    /** `place` is 0 at the lowest string and 1 at the highest, and goes on beside them. */
    void start (float place, double seconds) { at_ = turn_ = place; since_ = last_ = seconds; struck_ = up_ = false; }
    /** The speed of the strum that this movement has become, 0 to 1, or nothing. `crossed` says whether there is a
        string between two places. */
    template <typename Crossed> std::optional<float> move (float place, double seconds, Crossed&& crossed)
    {
        if (juce::exactlyEqual (place, at_)) return {};
        const bool up = place < at_, rested = seconds - last_ > 0.15;
        if (up != up_ || rested)
        {
            up_ = up;
            turn_ = at_;
            since_ = rested ? seconds : last_;
            struck_ = false;
        }
        at_ = place;
        last_ = seconds;
        const float way = std::abs (place - turn_);
        if (struck_ || way < 0.04f || ! crossed (turn_, place)) return {}; // a hand that trembles does not strum
        struck_ = true;
        const double perSecond = static_cast<double> (way) / juce::jmax (0.01, seconds - since_);
        return static_cast<float> (juce::jlimit (0.0, 1.0, (std::log10 (perSecond) + 0.5) / 1.5));
    }
    /** From the highest string to the lowest. */
    bool isUp() const noexcept { return up_; }
    /** Between a slow strum and a fast one. */
    static float force (float speed) noexcept { return 0.6f + 0.4f * speed; }

private:
    float at_ = 0, turn_ = 0;
    double since_ = 0, last_ = 0;
    bool up_ = false, struck_ = false;
};

/** The instrument itself, to be seen and to be played.

    One rule for the mouse: what the button goes down on is struck alone, and as soon as the hand crosses another
    string with the button down it is a strum. So a click picks a string, on its open note behind the board and on a
    fret upon it, and a drag plays the chord, anywhere along the strings. Each turn of the hand strums once more. A click
    beside the strings lays the hand on them and damps what the window has struck. The kill switch on a guitar's body cuts it
    off for as long as the button is held on it. */
class InstrumentStage final : public juce::Component
{
public:
    /** What a stroke says whose string is not pressed here: the fret that is fingered already, or none. */
    static constexpr int asFingered = 255;

    explicit InstrumentStage (PlayModel&);
    ~InstrumentStage() override;

    void show (InstrumentKind);
    InstrumentKind shown() const noexcept { return instrument_->kind; }
    /** Moves everything on by this much time and looks at what sounds. True if something is to be drawn again. */
    bool advance (double seconds);
    /** Nobody has looked for a while: what sounds is shown as it is, and what is over is not made up for. */
    void catchUp();
    /** The button came up where nobody could see it, or there is nobody left to look: nothing stays held. */
    void letGo();
    bool isHeld() const noexcept { return held_.has_value(); }
    bool isTouched() const noexcept { return held_ && held_->touch; } ///< by a finger on the screen

    void setMuted (bool);                     ///< the switch on screen; a held Shift does the same
    bool isMuted() const noexcept { return muted_ || shift_; }

    void setLightning (bool);
    const Lightning& lightning() const noexcept { return lightning_; }

    std::function<float()> palmDepth;         ///< how tight the palm is, 0 to 1
    std::function<void (int)> stepRoot;       ///< from the keys, by semitones
    std::function<void (int)> chooseInstrument; ///< by number, from the keys
    std::function<void (bool)> kill;          ///< the kill switch is pressed, or let go
    std::function<void()> refused;            ///< nobody plays what was struck
    std::function<void()> keysMoved;          ///< they come here now, or do no more
    std::function<void (const juce::String&)> pointedAt; ///< the note under the mouse, or nothing

    // Where things are, for the tests and for whoever wants to point at something.
    juce::Point<float> placeOf (int string, float fret) const { return toScreen ({ instrument_->fingerX (fret), instrument_->stringY (string, instrument_->fingerX (fret)) }); }
    juce::Point<float> toScreen (juce::Point<float> mm) const noexcept { return { ox_ + k_ * mm.x, oy_ + k_ * mm.y }; }
    juce::Point<float> fromScreen (juce::Point<float> p) const noexcept { return { (p.x - ox_) / k_, (p.y - oy_) / k_ }; }
    const Instrument& instrument() const noexcept { return *instrument_; }
    const Strings& strings() const noexcept { return strings_; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { point (-1, 0); if (! held_) setShift (false); }
    void modifierKeysChanged (const juce::ModifierKeys& m) override { setShift (m.isShiftDown()); }
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override { repaint(); if (keysMoved != nullptr) keysMoved(); }
    void focusLost (FocusChangeType) override { setShift (false); repaint(); if (keysMoved != nullptr) keysMoved(); }
    void visibilityChanged() override { if (! isVisible()) letGo(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    void strum (bool up, float speed, float position = -1.0f); ///< as the keys do it

private:
    struct Held
    {
        int source = 0;             ///< which finger
        bool touch = false;
        int string = -1;            ///< struck alone, and still held
        bool strums = false, struck = false;
        bool kills = false;         ///< it is on the kill switch, and does nothing else
        juce::Point<float> last;    ///< in millimetres
        StrumTurn turn;
    };

    tkt::Part part() const noexcept { return isBass (instrument_->kind) ? tkt::Part::Bass : tkt::Part::GuitarLeft; }
    float across (juce::Point<float> mm) const noexcept;
    float palm() const { return isMuted() && palmDepth != nullptr ? palmDepth() : -1.0f; }
    void hold (const juce::MouseEvent&, bool strikes);
    void damp();
    void setShift (bool);
    void point (int string, int fret);
    void drawAgain (juce::Rectangle<float> mm);
    juce::Rectangle<float> labelOf (const Instrument::Tuner&) const;
    void drawStill (juce::Graphics&) const;
    void drawEyes (juce::Graphics&) const;
    bool isOnSwitch (juce::Point<float> mm) const noexcept { return instrument_->kill.radius > 0 && mm.getDistanceFrom (instrument_->kill.place) < instrument_->kill.radius + 4.0f; }
    juce::Rectangle<float> switchArea() const { return juce::Rectangle<float> (2, 2).withCentre (instrument_->kill.place).expanded (instrument_->kill.radius + 9.0f); }
    void drawSwitch (juce::Graphics&) const;
    void drawLabels (juce::Graphics&) const;

    PlayModel& model_;
    const Instrument* instrument_;
    std::array<std::unique_ptr<InstrumentPicture>, kNumInstruments> pictures_;
    juce::Image image_;             ///< all that never moves, in the screen's own pixels
    float imageScale_ = 0;
    juce::Point<float> imageShift_; ///< of the stage against the screen's pixels, less than one
    Strings strings_;
    Lightning lightning_;
    float eyes_ = 0;                ///< how much they glow
    std::array<bool, tkt::kMaxStrings> labelLit_ {};
    float k_ = 1, ox_ = 0, oy_ = 0; ///< from millimetres to here
    bool muted_ = false, shift_ = false, killed_ = false, overSwitch_ = false;
    int pointedString_ = -1, pointedFret_ = 0;
    std::optional<Held> held_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstrumentStage)
};

/** "G#", and "G#2" with its octave. Middle C is C4. */
juce::String noteName (int note, bool withOctave);

} // namespace ui
