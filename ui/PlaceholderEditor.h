#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

/** PLACEHOLDER until the interface designer's window exists. The name, and one plain slider with the
    host's own menu on it, so that the shells have a window to test: it draws, it can be dragged larger,
    and it moves a parameter. */
class PlaceholderEditor final : public juce::AudioProcessorEditor
{
public:
    explicit PlaceholderEditor (juce::AudioProcessor& p) : AudioProcessorEditor (p)
    {
        auto& parameter = *dynamic_cast<juce::RangedAudioParameter*> (p.getParameters().getFirst());
        slider_.setSliderStyle (juce::Slider::LinearHorizontal);
        slider_.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        slider_.setTitle (parameter.getName (100));
        slider_.setPopupMenuEnabled (false);
        slider_.onRightClick = [this, &parameter]
        {
            if (auto* host = getHostContext())
                if (const auto menu = host->getContextMenuForParameter (&parameter))
                    menu->showNativeMenu (getMouseXYRelative());
        };
        attachment_ = std::make_unique<juce::SliderParameterAttachment> (parameter, slider_);
        addAndMakeVisible (slider_);
        setResizable (true, true);
        setResizeLimits (320, 160, 1920, 960);
        setSize (480, 240);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff0b1020));
        g.setColour (juce::Colour (0xffe6eef8));
        g.setFont (juce::FontOptions (32.0f));
        g.drawText (processor.getName(), getLocalBounds(), juce::Justification::centred);
    }

    void resized() override { slider_.setBounds (getLocalBounds().removeFromBottom (60).reduced (20, 10)); }

private:
    struct Slider final : juce::Slider
    {
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); }
            else juce::Slider::mouseDown (e);
        }
        std::function<void()> onRightClick;
    };

    Slider slider_;
    std::unique_ptr<juce::SliderParameterAttachment> attachment_;
};
