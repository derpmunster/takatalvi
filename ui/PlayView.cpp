#include "PlayView.h"

namespace ui {

PlayView::PlayView (juce::AudioProcessor&, PlayModel&) { setTitle ("Play"); }

void PlayView::paint (juce::Graphics& g)
{
    g.fillAll (colours::night);
    write (g, getTitle(), getLocalBounds().toFloat().withSizeKeepingCentre (700.0f, 80.0f), font (30.0f, true), colours::frost, juce::Justification::centred);
}

} // namespace ui
