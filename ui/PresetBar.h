#pragma once
#include "Look.h"
#include "Parts.h"

namespace ui {

class Knob;

/** What the eight macros are called now, where they rest, and which of them do nothing. `knobOf` gives the knob of a
    macro, or nullptr. */
void nameMacros (const PresetModel&, const std::function<Knob* (int)>& knobOf);
/** "Rhythm" for the group "rhythm". */
juce::String groupTitle (const juce::String& group);

/** In the bar at the top: the name of the preset, which opens and closes the list, and an arrow on each side for the
    one before and the one after. */
class PresetBar final : public juce::Component,
                        private juce::ChangeListener
{
public:
    explicit PresetBar (PresetModel&);
    ~PresetBar() override;

    void resized() override;
    void paint (juce::Graphics&) override;
    /** By so many places, round and round. Where nothing known is chosen it begins at an end. */
    void step (int by);
    void setOpen (bool);
    std::function<void()> onOpen;       ///< somebody wants the list, or has had enough of it

    juce::Button& nameButton() const noexcept { return *name_; }
    juce::Button& before() const noexcept { return *before_; }
    juce::Button& after() const noexcept { return *after_; }

private:
    class Name;
    class Arrow;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void refresh();

    PresetModel& model_;
    std::unique_ptr<juce::Button> before_, after_;
    std::unique_ptr<juce::Button> name_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetBar)
};

} // namespace ui
