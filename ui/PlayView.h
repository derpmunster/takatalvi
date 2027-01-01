#pragma once
#include "Controls.h"
#include "InstrumentStage.h"
#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace ui {

/** The instrument, to be seen and to be played with the mouse. Above it the six instruments, below it what a strum
    plays and the knobs of a hand. */
class PlayView final : public juce::Component,
                       private juce::ChangeListener
{
public:
    /** If the model has an instrument chosen (HasInstrument), that one is shown, and the choice is the model's. With
        presets the eight macros share the place with the knobs of the hand. */
    PlayView (juce::AudioProcessor&, PlayModel&, PresetModel* = nullptr);
    ~PlayView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    /** The screen's own clock calls it for every picture of the screen, with the time in seconds. It goes on at most
        60 times a second. */
    void tick (double now);
    /** Moves everything on by this much time, and shows what the parts behind the window say. A test may call it. */
    void advance (double seconds);

    // For the tests, and for whoever wants to point at something.
    InstrumentStage& stage() noexcept { return stage_; }
    InstrumentChoice& choice() noexcept { return choice_; }
    juce::Button& instrumentButton (InstrumentKind) const;
    juce::Button& rootButton (int semitones) const { return *roots_[static_cast<std::size_t> (semitones)]; }
    juce::Button& palmSwitch() const;
    juce::Button* strumSwitch() const;
    juce::Button& lightningSwitch() const;
    Knob* knob (const juce::String& parameter) const;   ///< of the row that is shown
    /** The macros, or the knobs of the hand. A new preset shows the first, and an instrument chosen here the second. */
    void showMacros (bool);
    TextButton& macrosButton() noexcept { return macros_; }
    TextButton& handButton() noexcept { return hands_; }
    int pictures() const noexcept { return pictures_; } ///< how often the instrument had to be drawn again
    juce::String message() const { return shownHint_; }

    /** Whether a button of the mouse is down now, also where no event tells it. */
    std::function<bool()> buttonIsDown = [] { return juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown(); };

private:
    class Thumbnail;
    class Switch;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    std::size_t row() const;        ///< of the knobs: the guitar's, the bass's or the macros
    float palmDepth() const;        ///< with what the macros add
    juce::RangedAudioParameter* find (const char* id) const;
    float valueOf (const juce::RangedAudioParameter*) const;
    void refresh();                 ///< what the parameters and the model say
    void takeInstrument (InstrumentKind);
    void chooseRoot (int note);
    void say (const juce::String&, double seconds);
    void showHint();
    juce::String describe (InstrumentKind) const;
    juce::Rectangle<int> strip() const { return getLocalBounds().removeFromBottom (stripHeight); }
    juce::Rectangle<int> hintArea() const { return strip().withY (strip().getY() - 34).withHeight (24).reduced (24, 0); }

    static constexpr int headerHeight = 78, stripHeight = 156, knobWidth = 78, knobHeight = 76;

    juce::AudioProcessor& processor_;
    PlayModel& model_;
    PresetModel* const presets_;
    InstrumentChoice own_;          ///< for a model that has none
    InstrumentChoice& choice_;
    InstrumentStage stage_;
    std::vector<std::unique_ptr<Thumbnail>> instruments_;
    std::vector<std::unique_ptr<TextButton>> roots_;
    std::unique_ptr<Switch> palm_, strumMode_, lightning_;
    std::array<std::vector<std::unique_ptr<Knob>>, 3> knobs_; ///< of a guitar, of a bass, and the macros
    TextButton macros_ { "Macros", TextButton::Kind::Pill }, hands_ { "Guitar", TextButton::Kind::Pill };
    juce::RangedAudioParameter *kill_ = nullptr, *palmDepth_ = nullptr, *pickup_ = nullptr, *hand_ = nullptr, *amp_ = nullptr;
    juce::String description_, chord_, preset_, message_, pointed_, shownHint_;
    double messageLeft_ = 0, due_ = 0, last_ = 0, unheld_ = 0;
    int root_ = -1, pictures_ = 0;
    juce::VBlankAttachment clock_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlayView)
};

} // namespace ui
