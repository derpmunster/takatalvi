#include "Controls.h"

namespace ui {

using juce::MathConstants;

void showParameterMenu (juce::Component& control, const juce::MouseEvent& e, juce::RangedAudioParameter& parameter, std::function<void()> reset)
{
    if (auto* editor = control.findParentComponentOfClass<juce::AudioProcessorEditor>())
        if (auto* host = editor->getHostContext())
            if (const auto menu = host->getContextMenuForParameter (&parameter))
            {
                menu->showNativeMenu (e.getEventRelativeTo (editor).getPosition());
                return;
            }

    juce::PopupMenu menu;
    menu.addSectionHeader (parameter.getName (64));
    menu.addItem ("Reset to " + shownValue (parameter, parameter.convertFrom0to1 (parameter.getDefaultValue())), std::move (reset));
    menu.setLookAndFeel (&control.getLookAndFeel());
    menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (control).withMousePosition());
}

juce::String shownValue (const juce::RangedAudioParameter& p, double value)
{
    const auto& range = p.getNormalisableRange();
    if (! p.isDiscrete() && juce::exactlyEqual (range.start, 0.0f) && juce::exactlyEqual (range.end, 1.0f))
        return value > 0.9949 ? juce::String ("10") : juce::String (value * 10.0, 1);
    return (static_cast<const juce::AudioProcessorParameter&> (p).getText (p.convertTo0to1 (static_cast<float> (value)), 32) + " " + p.getLabel()).trim();
}

//==============================================================================
Knob::Knob (juce::RangedAudioParameter& p, const juce::String& name, const juce::String& spokenName, float nameHeight)
    : Slider (RotaryVerticalDrag, NoTextBox), parameter_ (p), name_ (name), nameHeight_ (nameHeight)
{
    setTitle (spokenName);
    setPopupMenuEnabled (false);
    setMouseClickGrabsKeyboardFocus (false);
    setRepaintsOnMouseActivity (false);
    attachment_ = std::make_unique<juce::SliderParameterAttachment> (p, *this);
    textFromValueFunction = [&p] (double v) { return shownValue (p, v); };
}

juce::Rectangle<float> Knob::ring() const
{
    auto area = getLocalBounds().toFloat();
    area.removeFromBottom (nameHeight_ + 3.0f);
    const float d = juce::jmin (area.getWidth(), area.getHeight(), 46.0f);
    return area.withSizeKeepingCentre (d, d);
}

void Knob::paint (juce::Graphics& g)
{
    const auto r = ring();
    const auto c = r.getCentre();
    const float radius = r.getWidth() * 0.5f - 3.2f; // the tip of the arc stays inside
    const float from = MathConstants<float>::pi * 1.25f, all = MathConstants<float>::pi * 1.5f;
    const auto part = static_cast<float> (valueToProportionOfLength (getValue()));
    const bool busy = isMouseOver (true) || isMouseButtonDown (true) || hasKeyboardFocus (false);

    g.setColour (juce::Colour (0xff0b111f));
    g.fillEllipse (r.reduced (4.0f));
    juce::Path track, lit;
    track.addCentredArc (c.x, c.y, radius, radius, 0.0f, from, from + all, true);
    g.setColour (colours::edge.withAlpha (0.75f));
    g.strokePath (track, { 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });

    // A knob with its rest in the middle fills from there.
    const float rest = parameter_.getNormalisableRange().start < 0.0f && parameter_.getNormalisableRange().end > 0.0f
                         ? static_cast<float> (valueToProportionOfLength (0.0)) : 0.0f;
    lit.addCentredArc (c.x, c.y, radius, radius, 0.0f, from + all * juce::jmin (rest, part), from + all * juce::jmax (rest, part) + 0.001f, true);
    g.setColour (busy ? colours::accent : dim_ ? colours::faint : colours::soft);
    g.strokePath (lit, { 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    const auto tip = c.getPointOnCircumference (radius, from + all * part);
    const auto light = dim_ && ! busy ? colours::dim : colours::frost;
    g.setColour (light);
    g.fillEllipse (juce::Rectangle<float> (5.6f, 5.6f).withCentre (tip));

    const float size = juce::jlimit (11.0f, 14.0f, r.getWidth() * 0.32f);
    write (g, shownValue (parameter_, getValue()).upToFirstOccurrenceOf (" ", false, false), r.expanded (4.0f, 0.0f), font (size, true), light, juce::Justification::centred);
    write (g, name_, getLocalBounds().toFloat().removeFromBottom (nameHeight_ + 4.0f), font (nameHeight_), busy ? colours::frost : dim_ ? colours::faint : colours::dim, juce::Justification::centred);
    if (hasKeyboardFocus (false))
        drawFocusRing (g, getLocalBounds().toFloat(), 5.0f);
}

void Knob::reset()
{
    const ScopedDragNotification gesture (*this);
    setValue (parameter_.convertFrom0to1 (parameter_.getDefaultValue()), juce::sendNotificationSync);
}

void Knob::moveBy (double part)
{
    const ScopedDragNotification gesture (*this);
    setValue (proportionOfLengthToValue (juce::jlimit (0.0, 1.0, valueToProportionOfLength (getValue()) + part)), juce::sendNotificationSync);
}

void Knob::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        showParameterMenu (*this, e, parameter_, [this] { reset(); });
        return;
    }
    held_ = std::make_unique<ScopedDragNotification> (*this);
    last_ = e.position;
    exact_ = valueToProportionOfLength (getValue());
    repaint();
}

void Knob::mouseDrag (const juce::MouseEvent& e)
{
    if (held_ == nullptr)
        return;
    const auto moved = e.position - last_;
    last_ = e.position;
    const bool fine = e.mods.isShiftDown() || e.mods.isCommandDown();
    exact_ = juce::jlimit (0.0, 1.0, exact_ + (moved.x - moved.y) / (fine ? 2000.0 : 200.0));
    setValue (proportionOfLengthToValue (exact_), juce::sendNotificationSync);
}

void Knob::mouseUp (const juce::MouseEvent&)
{
    held_ = nullptr;
    repaint();
}

void Knob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (held_ != nullptr || wheel.isInertial)
        return;
    const float turn = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? -wheel.deltaX : wheel.deltaY;
    if (juce::exactlyEqual (turn, 0.0f))
        return;
    const bool fine = e.mods.isShiftDown() || e.mods.isCommandDown();
    // A notch of a wheel is a fixed step. A touchpad moves as far as the fingers do.
    const double step = wheel.isSmooth ? turn * 0.25 : (turn > 0 ? 0.02 : -0.02);
    moveBy ((wheel.isReversed ? -step : step) * (fine ? 0.1 : 1.0));
}

bool Knob::keyPressed (const juce::KeyPress& key)
{
    using juce::KeyPress;
    if (key.getModifiers().isCommandDown() || key.getModifiers().isAltDown())
        return false;
    const double step = key.getModifiers().isShiftDown() ? 0.01 : 0.05;
    const int k = key.getKeyCode();
    if (k == KeyPress::upKey || k == KeyPress::rightKey) moveBy (step);
    else if (k == KeyPress::downKey || k == KeyPress::leftKey) moveBy (-step);
    else if (k == KeyPress::pageUpKey) moveBy (0.1);
    else if (k == KeyPress::pageDownKey) moveBy (-0.1);
    else if (k == KeyPress::homeKey) moveBy (-1);
    else if (k == KeyPress::endKey) moveBy (1);
    else if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) reset();
    else return false;
    return true;
}

//==============================================================================
Lamp::Lamp (juce::RangedAudioParameter& p, const juce::String& spokenName)
    : Button (spokenName), parameter_ (p), attachment_ (p, *this)
{
    setTitle (spokenName);
    setClickingTogglesState (true);
    setMouseClickGrabsKeyboardFocus (false);
}

void Lamp::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    const auto disc = [&] (float d) { return juce::Rectangle<float> (d, d).withCentre (c); };
    if (getToggleState())
    {
        juce::ColourGradient glow (colours::accent.withAlpha (0.45f), c.x, c.y, colours::accent.withAlpha (0.0f), c.x + 13.0f, c.y, true);
        g.setGradientFill (glow);
        g.fillEllipse (disc (26.0f));
    }
    g.setColour (juce::Colour (0xff060910));
    g.fillEllipse (disc (15.0f));
    g.setColour (getToggleState() ? colours::accent : over ? colours::faint : colours::line);
    g.fillEllipse (disc (9.0f));
    g.setColour (over ? colours::frost : colours::faint);
    g.drawEllipse (disc (15.0f), 1.3f);
    if (hasKeyboardFocus (false))
        drawFocusRing (g, getLocalBounds().toFloat(), 5.0f);
}

void Lamp::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showParameterMenu (*this, e, parameter_, [this] { setToggleState (parameter_.getDefaultValue() > 0.5f, juce::sendNotificationSync); });
    else
        Button::mouseDown (e);
}

void Lamp::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) Button::mouseUp (e);
}

//==============================================================================
ModeSwitch::ModeSwitch (juce::RangedAudioParameter& p, const juce::StringArray& modes, const juce::String& spokenName)
    : Button (spokenName), parameter_ (p), modes_ (modes), spoken_ (spokenName),
      attachment_ (p, [this] (float v)
      {
          mode_ = juce::jlimit (0, modes_.size() - 1, juce::roundToInt (parameter_.convertTo0to1 (v) * static_cast<float> (modes_.size() - 1)));
          setTitle (spoken_ + ": " + modes_[mode_]);
          repaint();
      })
{
    setMouseClickGrabsKeyboardFocus (false);
    attachment_.sendInitialUpdate();
}

void ModeSwitch::set (int mode)
{
    attachment_.setValueAsCompleteGesture (parameter_.convertFrom0to1 (static_cast<float> (mode) / static_cast<float> (modes_.size() - 1)));
}

void ModeSwitch::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto area = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (down ? colours::line : juce::Colour (0xff0b111f));
    g.fillRoundedRectangle (area, 5.0f);
    g.setColour (over ? colours::faint : colours::edge.withAlpha (0.8f));
    g.drawRoundedRectangle (area, 5.0f, 1.0f);
    const float n = static_cast<float> (modes_.size()), w = 9.0f, gap = 4.0f;
    float x = area.getCentreX() - (n * w + (n - 1) * gap) * 0.5f;
    for (int i = 0; i < modes_.size(); ++i, x += w + gap)
    {
        g.setColour (i == mode_ ? colours::frost : colours::edge);
        g.fillRoundedRectangle (x, area.getBottom() - 4.5f, w, 2.0f, 1.0f);
    }
    write (g, modes_[mode_], area.withTrimmedBottom (4.0f), font (12.0f), colours::frost, juce::Justification::centred);
    if (hasKeyboardFocus (false))
        drawFocusRing (g, getLocalBounds().toFloat(), 5.0f);
}

void ModeSwitch::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showParameterMenu (*this, e, parameter_, [this] { attachment_.setValueAsCompleteGesture (parameter_.convertFrom0to1 (parameter_.getDefaultValue())); });
    else
        Button::mouseDown (e);
}

void ModeSwitch::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) Button::mouseUp (e);
}

//==============================================================================
int TextButton::idealWidth() const
{
    return juce::GlyphArrangement::getStringWidthInt (font (kind_ == Kind::Tab ? 15.0f : 13.0f, true), getButtonText()) + (kind_ == Kind::Tab ? 28 : 24);
}

void TextButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto area = getLocalBounds().toFloat();
    const bool on = getToggleState();
    const auto colour = ! isEnabled() ? colours::edge : on || over ? colours::frost : colours::dim;
    if (kind_ == Kind::Tab)
    {
        write (g, getButtonText(), area, font (15.0f, on), colour, juce::Justification::centred);
        if (on)
        {
            g.setColour (colours::accent);
            g.fillRoundedRectangle (area.withTrimmedTop (area.getHeight() - 3.0f).reduced (12.0f, 0.0f), 1.5f);
        }
    }
    else
    {
        g.setColour (on ? colours::line : down ? colours::line : colours::panel);
        g.fillRoundedRectangle (area.reduced (0.5f), 6.0f);
        g.setColour (on ? colours::accent : colours::line);
        g.drawRoundedRectangle (area.reduced (0.5f), 6.0f, 1.2f);
        write (g, getButtonText(), area, font (13.0f, true), colour, juce::Justification::centred);
    }
    if (hasKeyboardFocus (false))
        drawFocusRing (g, area, 6.0f);
}

//==============================================================================
LevelBar::LevelBar (juce::RangedAudioParameter& p) : Slider (LinearHorizontal, NoTextBox), parameter_ (p)
{
    setTitle (p.getName (64));
    setPopupMenuEnabled (false);
    setMouseClickGrabsKeyboardFocus (false);
    setSliderSnapsToMousePosition (false);
    attachment_ = std::make_unique<juce::SliderParameterAttachment> (p, *this);
}

juce::Rectangle<float> LevelBar::track() const
{
    const auto area = getLocalBounds().toFloat().withTrimmedLeft (52.0f).withTrimmedRight (62.0f).reduced (4.0f, 0.0f);
    return area.withSizeKeepingCentre (area.getWidth(), 4.0f);
}

void LevelBar::resized()
{
    Slider::resized();
    setMouseDragSensitivity (juce::jmax (1, juce::roundToInt (track().getWidth()))); // the handle stays under the finger
}

void LevelBar::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) showParameterMenu (*this, e, parameter_, [this] { setValue (parameter_.convertFrom0to1 (parameter_.getDefaultValue()), juce::sendNotificationSync); });
    else Slider::mouseDown (e);
}

void LevelBar::mouseDoubleClick (const juce::MouseEvent&)
{
    const ScopedDragNotification gesture (*this);
    setValue (parameter_.convertFrom0to1 (parameter_.getDefaultValue()), juce::sendNotificationSync);
}

void LevelBar::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    write (g, parameter_.getName (64), area.removeFromLeft (52.0f), font (13.0f), colours::dim);
    write (g, shownValue (parameter_, getValue()), area.removeFromRight (62.0f), font (13.0f), colours::frost, juce::Justification::centredRight);
    const auto bar = track();
    g.setColour (colours::line);
    g.fillRoundedRectangle (bar, 2.0f);
    const float x = bar.getX() + bar.getWidth() * static_cast<float> (valueToProportionOfLength (getValue()));
    g.setColour (colours::soft);
    g.fillRoundedRectangle (bar.withRight (x), 2.0f);
    g.setColour (isMouseOverOrDragging() ? colours::accent : colours::frost);
    g.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre ({ x, bar.getCentreY() }));
    if (hasKeyboardFocus (false))
        drawFocusRing (g, getLocalBounds().toFloat(), 5.0f);
}

} // namespace ui
