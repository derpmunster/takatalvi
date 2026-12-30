#pragma once
#include "Look.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace ui {

/** The host's own menu for a parameter (automation, controller links), and one of ours if the host has none.
    `reset` is what "Reset" does in ours. */
void showParameterMenu (juce::Component& control, const juce::MouseEvent&, juce::RangedAudioParameter&, std::function<void()> reset);

/** 0 to 10 for a knob that goes from 0 to 1, and the parameter's own text for any other. */
juce::String shownValue (const juce::RangedAudioParameter&, double value);

/** A knob with its value in the middle and its name below. Drag up or right, or turn the wheel; with Shift or
    Ctrl it moves ten times finer. A double click resets it. */
class Knob final : public juce::Slider
{
public:
    /** Leaves room for a name of `nameHeight` under the ring. */
    Knob (juce::RangedAudioParameter&, const juce::String& name, const juce::String& spokenName, float nameHeight = 12.0f);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override { reset(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }

    void reset();
    void setDim (bool d) { if (std::exchange (dim_, d) != d) repaint(); } ///< its pedal is off; it can still be turned
    juce::RangedAudioParameter& parameter() noexcept { return parameter_; }

private:
    void moveBy (double part); ///< of the whole range, as one gesture
    juce::Rectangle<float> ring() const;

    juce::RangedAudioParameter& parameter_;
    const juce::String name_;
    const float nameHeight_;
    std::unique_ptr<ScopedDragNotification> held_;
    juce::Point<float> last_;
    bool dim_ = false;
    double exact_ = 0;     ///< 0 to 1, where the hand is, also between two steps of the parameter
    std::unique_ptr<juce::SliderParameterAttachment> attachment_;
};

/** The lamp of a pedal. It is lit while the pedal is on. */
class Lamp final : public juce::Button
{
public:
    Lamp (juce::RangedAudioParameter&, const juce::String& spokenName);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::RangedAudioParameter& parameter_;
    juce::ButtonParameterAttachment attachment_;
};

/** A switch with two or three places. A click goes to the next one. */
class ModeSwitch final : public juce::Button
{
public:
    ModeSwitch (juce::RangedAudioParameter&, const juce::StringArray& modes, const juce::String& spokenName);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void clicked() override { set ((mode_ + 1) % modes_.size()); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void set (int mode);
    int mode() const noexcept { return mode_; }

private:
    juce::RangedAudioParameter& parameter_;
    const juce::StringArray modes_;
    const juce::String spoken_;
    int mode_ = 0;
    juce::ParameterAttachment attachment_;
};

/** A word to press: a view, a board, undo. */
class TextButton final : public juce::Button
{
public:
    enum class Kind { Tab, Pill };
    TextButton (const juce::String& name, Kind kind) : Button (name), kind_ (kind) { setMouseClickGrabsKeyboardFocus (false); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    int idealWidth() const;

private:
    const Kind kind_;
};

/** A level in the top bar, always in sight. */
class LevelBar final : public juce::Slider
{
public:
    explicit LevelBar (juce::RangedAudioParameter&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    juce::Rectangle<float> track() const; ///< between the name and the number

private:
    juce::RangedAudioParameter& parameter_;
    std::unique_ptr<juce::SliderParameterAttachment> attachment_;
};

} // namespace ui
