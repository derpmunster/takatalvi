#pragma once
#include "Controls.h"
#include "Parts.h"

namespace ui {

/** The instrument itself, to be seen and to be played with the mouse. A placeholder until it is made. */
class PlayView final : public juce::Component
{
public:
    PlayView (juce::AudioProcessor&, PlayModel&);
    void paint (juce::Graphics&) override;
};

} // namespace ui
