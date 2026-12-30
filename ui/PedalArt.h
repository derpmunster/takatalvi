#pragma once
#include "Look.h"
#include <tkt/Pedals.h>

namespace ui {

/** The picture on a pedal: what its Finnish name means, in white lines. The same one on the board and on the shelf. */
void drawPedalArt (juce::Graphics&, tkt::PedalType, juce::Rectangle<float> area, float brightness = 1.0f);

/** The paint of the case: one family of cold, dark colours, a little different for each type. */
juce::Colour caseColour (tkt::PedalType);

/** The cloth in front of the speakers. */
void drawAmpArt (juce::Graphics&, juce::Rectangle<float> area, bool bass);

} // namespace ui
