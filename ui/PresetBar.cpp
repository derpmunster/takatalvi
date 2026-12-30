#include "PresetBar.h"
#include "Controls.h"

namespace ui {

void nameMacros (const PresetModel& model, const std::function<Knob* (int)>& knobOf)
{
    const auto macros = model.macros();
    for (int i = 0; i < tkt::kNumMacros; ++i)
        if (auto* k = knobOf (i))
        {
            const auto& m = macros[static_cast<std::size_t> (i)];
            const bool any = ! m.name.empty();
            k->rename (any ? text (m.name) : text ("–"), "Macro " + juce::String (i + 1) + (any ? ", " + text (m.name) : juce::String (", unused")));
            k->setRest (m.rest);
            k->setDim (! any);
        }
}

juce::String groupTitle (const juce::String& group)
{
    if (group == "own") return "Your own";
    if (group == "effect") return "Guitar and bass";
    if (group == "wall") return "Full wall";
    return group.substring (0, 1).toUpperCase() + group.substring (1);
}

//==============================================================================
class PresetBar::Name final : public juce::Button
{
public:
    Name() : Button ("Presets") { setMouseClickGrabsKeyboardFocus (false); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto area = getLocalBounds().toFloat();
        const bool on = getToggleState();
        write (g, getButtonText(), area.withTrimmedLeft (10.0f).withTrimmedRight (30.0f), font (14.0f, true), on || over ? colours::frost : colours::soft, juce::Justification::centred);
        juce::Path arrow;
        const juce::Point<float> c (area.getRight() - 16.0f, area.getCentreY());
        const float up = on ? -1.0f : 1.0f;
        arrow.startNewSubPath (c + juce::Point<float> (-4.0f, -2.0f * up));
        arrow.lineTo (c + juce::Point<float> (0.0f, 2.0f * up));
        arrow.lineTo (c + juce::Point<float> (4.0f, -2.0f * up));
        g.setColour (on ? colours::accent : over ? colours::soft : colours::dim);
        g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (hasKeyboardFocus (false)) drawFocusRing (g, area, 5.0f);
    }
};

class PresetBar::Arrow final : public juce::Button
{
public:
    explicit Arrow (bool forward) : Button (forward ? "Next preset" : "Previous preset"), forward_ (forward) { setMouseClickGrabsKeyboardFocus (false); }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto area = getLocalBounds().toFloat();
        const auto c = area.getCentre();
        const float way = forward_ ? 1.0f : -1.0f;
        juce::Path p;
        p.startNewSubPath (c + juce::Point<float> (-2.0f * way, -5.0f));
        p.lineTo (c + juce::Point<float> (3.0f * way, 0.0f));
        p.lineTo (c + juce::Point<float> (-2.0f * way, 5.0f));
        g.setColour (! isEnabled() ? colours::edge : down ? colours::accent : over ? colours::frost : colours::dim);
        g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (hasKeyboardFocus (false)) drawFocusRing (g, area, 5.0f);
    }

private:
    const bool forward_;
};

//==============================================================================
PresetBar::PresetBar (PresetModel& m) : model_ (m), before_ (std::make_unique<Arrow> (false)), after_ (std::make_unique<Arrow> (true)), name_ (std::make_unique<Name>())
{
    setTitle ("Preset");
    before_->onClick = [this] { step (-1); };
    after_->onClick = [this] { step (1); };
    name_->onClick = [this] { if (onOpen != nullptr) onOpen(); };
    for (auto* b : { before_.get(), name_.get(), after_.get() }) addAndMakeVisible (*b);
    model_.addChangeListener (this);
    refresh();
}

PresetBar::~PresetBar() { model_.removeChangeListener (this); }

void PresetBar::step (int by)
{
    const int n = model_.count(), now = model_.chosen();
    if (n > 0) model_.choose (now < 0 ? (by > 0 ? 0 : n - 1) : ((now + by) % n + n) % n);
    refresh();
}

void PresetBar::setOpen (bool open)
{
    name_->setToggleState (open, juce::dontSendNotification);
    name_->setDescription (open ? "Closes the list" : "Opens the list");
    repaint();
}

void PresetBar::refresh()
{
    const auto name = model_.chosenName().isNotEmpty() ? model_.chosenName() : juce::String ("Presets");
    name_->setButtonText (name);
    name_->setTitle ("Preset " + name);
    for (auto* b : { before_.get(), after_.get() }) b->setEnabled (model_.count() > 1);
}

void PresetBar::resized()
{
    auto area = getLocalBounds();
    before_->setBounds (area.removeFromLeft (32));
    after_->setBounds (area.removeFromRight (32));
    name_->setBounds (area);
}

void PresetBar::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (name_->getToggleState() ? colours::accent : colours::line);
    g.drawRoundedRectangle (area, 6.0f, 1.2f);
}

} // namespace ui
