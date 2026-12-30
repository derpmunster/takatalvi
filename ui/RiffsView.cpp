#include "RiffsView.h"

namespace ui {

RiffsView::RiffsView (RiffModel&) { setTitle ("Riffs"); }

void RiffsView::paint (juce::Graphics& g)
{
    g.fillAll (colours::night);
    write (g, getTitle(), getLocalBounds().toFloat().withSizeKeepingCentre (700.0f, 80.0f), font (30.0f, true), colours::frost, juce::Justification::centred);
}

} // namespace ui
