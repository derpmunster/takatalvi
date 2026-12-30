#pragma once
#include "Controls.h"
#include "Parts.h"

namespace ui {

/** All the sound's knobs that are not on a pedal, in plain groups. A placeholder until the mixer is designed. */
class MixView final : public juce::Component
{
public:
    explicit MixView (juce::AudioProcessor&, const Parts& = {});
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

} // namespace ui
