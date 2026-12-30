#pragma once
#include "Controls.h"

namespace ui {

/** All the sound's knobs that are not on a pedal, in plain groups. A placeholder until the mixer is designed. */
class MixView final : public juce::Component
{
public:
    explicit MixView (juce::AudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Group
    {
        juce::String name;
        std::vector<std::unique_ptr<Knob>> knobs;
        juce::Rectangle<int> area;
    };
    std::vector<Group> groups_;
};

/** A view that is still to be made: its name, and what will be here. */
class ComingView final : public juce::Component
{
public:
    ComingView (const juce::String& name, const juce::String& line) : line_ (line) { setTitle (name); setDescription (line); }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::night);
        auto area = getLocalBounds().toFloat().withSizeKeepingCentre (700.0f, 80.0f);
        write (g, getTitle(), area.removeFromTop (44.0f), font (30.0f, true), colours::frost, juce::Justification::centred);
        write (g, line_, area, font (15.0f), colours::dim, juce::Justification::centredTop);
    }

private:
    const juce::String line_;
};

} // namespace ui
