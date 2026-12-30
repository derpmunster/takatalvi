#pragma once
#include "Controls.h"
#include "Parts.h"

namespace ui {

/** The riffs that come with the plugin: which one the riff keys play. A placeholder until it is made. */
class RiffsView final : public juce::Component
{
public:
    explicit RiffsView (RiffModel&);
    void paint (juce::Graphics&) override;
};

} // namespace ui
