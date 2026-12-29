#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

/** PLACEHOLDER until the interface designer's window exists. Shows the name and nothing else. */
class PlaceholderEditor final : public juce::AudioProcessorEditor
{
public:
    explicit PlaceholderEditor (juce::AudioProcessor& p) : AudioProcessorEditor (p) { setSize (480, 240); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff0b1020));
        g.setColour (juce::Colour (0xffe6eef8));
        g.setFont (juce::FontOptions (32.0f));
        g.drawText (processor.getName(), getLocalBounds(), juce::Justification::centred);
    }
};
