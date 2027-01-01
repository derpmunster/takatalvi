#include "Controls.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>

namespace ui {

using juce::MathConstants;

juce::RangedAudioParameter* findParameter (const juce::AudioProcessor& p, juce::StringRef id)
{
    for (auto* each : p.getParameters())
        if (auto* own = dynamic_cast<juce::RangedAudioParameter*> (each); own != nullptr && own->paramID == id) return own;
    return nullptr;
}

//============================================================================== learning a controller
namespace {

const juce::Identifier controllersProperty { "controllers" };

/** Lies on the control that waits for its controller, and says so. Gone when the waiting is over, which is also when
    nobody can see it any more. */
class WaitingMark final : public juce::Component
{
public:
    explicit WaitingMark (std::function<void()> giveUp) : giveUp_ (std::move (giveUp))
    {
        setInterceptsMouseClicks (false, false);
        setWantsKeyboardFocus (true);
        setTitle ("Waits for a controller");
        setDescription ("Move a controller, or press Escape");
    }
    /** From when it is in its place. */
    void watch() { watch_ = std::make_unique<Watch> (*this); }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat().reduced (1.0f);
        const float corner = juce::jmin (6.0f, area.getHeight() * 0.25f);
        g.setColour (colours::night.withAlpha (0.88f));
        g.fillRoundedRectangle (area, corner);
        g.setColour (colours::accent);
        g.drawRoundedRectangle (area, corner, 1.6f);
        const bool small = getWidth() < 60;
        g.setColour (colours::frost);
        g.setFont (font (small ? 11.0f : 12.0f, true));
        g.drawFittedText (small ? "CC" : "Move a controller", getLocalBounds().reduced (3, 1), juce::Justification::centred, getHeight() > 40 ? 2 : 1, 0.8f);
    }
    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key != juce::KeyPress (juce::KeyPress::escapeKey)) return false;
        end();
        return true;
    }
    void parentHierarchyChanged() override { if (getParentComponent() == nullptr) end(); } // its control has gone
    void parentSizeChanged() override { setBounds (getParentComponent()->getLocalBounds()); }

private:
    struct Watch final : juce::ComponentMovementWatcher
    {
        explicit Watch (WaitingMark& m) : ComponentMovementWatcher (&m), mark (m) {}
        void componentMovedOrResized (bool, bool) override {}
        void componentPeerChanged() override {}
        void componentVisibilityChanged() override {}
        void componentVisibilityChanged (juce::Component&) override
        {
            for (const juce::Component* c = &mark; c != nullptr; c = c->getParentComponent())
                if (! c->isVisible()) { mark.end(); return; }
        }
        using ComponentMovementWatcher::componentMovedOrResized;
        WaitingMark& mark;
    };

    void end() { const auto f = giveUp_; f(); } // which deletes this

    const std::function<void()> giveUp_;
    std::unique_ptr<Watch> watch_;
};

/** What a parent holds for the controls in it: the controllers, and which control waits for one. */
class Learning final : public juce::ReferenceCountedObject,
                       private juce::ChangeListener,
                       private juce::KeyListener
{
public:
    Learning (juce::Component& parent, ControllerModel& m) : model (m), parent_ (&parent)
    {
        model.addChangeListener (this);
        parent.addKeyListener (this); // for Escape, wherever the keys go by then
    }
    ~Learning() override
    {
        model.removeChangeListener (this);
        if (parent_ != nullptr) parent_->removeKeyListener (this);
        stop();
    }

    void wait (juce::Component& control, const juce::RangedAudioParameter& parameter)
    {
        drop();
        parameter_ = parameter.paramID;
        model.learn (parameter_);
        mark_ = std::make_unique<WaitingMark> ([this] { stop(); });
        control.addAndMakeVisible (*mark_);
        mark_->setBounds (control.getLocalBounds());
        mark_->watch();
        if (mark_->isShowing()) mark_->grabKeyboardFocus();
        juce::AccessibilityHandler::postAnnouncement (parameter.getName (64) + " waits for a controller. Move one, or press Escape", juce::AccessibilityHandler::AnnouncementPriority::high);
    }
    void stop()
    {
        if (mark_ != nullptr && model.learning() == parameter_) model.stopLearning();
        drop();
    }
    juce::Component* control() const { return mark_ != nullptr ? mark_->getParentComponent() : nullptr; }

    ControllerModel& model;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        if (mark_ != nullptr && model.learning() != parameter_) drop();
    }
    bool keyPressed (const juce::KeyPress& key, juce::Component*) override { return mark_ != nullptr && mark_->keyPressed (key); }

    void drop()
    {
        const auto gone = std::move (mark_); // it tells of its own end
        if (gone == nullptr) return;
        auto* was = gone->getParentComponent();
        const bool hadKeys = gone->hasKeyboardFocus (false);
        if (was != nullptr) was->removeChildComponent (gone.get());
        if (hadKeys && was != nullptr && was->getWantsKeyboardFocus()) was->grabKeyboardFocus();
    }

    juce::Component::SafePointer<juce::Component> parent_;
    juce::String parameter_;
    std::unique_ptr<WaitingMark> mark_;
};

juce::ReferenceCountedObjectPtr<Learning> learningFor (const juce::Component& c)
{
    for (const auto* p = &c; p != nullptr; p = p->getParentComponent())
        if (auto* found = dynamic_cast<Learning*> (p->getProperties()[controllersProperty].getObject()))
            return found;
    return {};
}

void addControllers (juce::PopupMenu& menu, juce::Component& control, juce::RangedAudioParameter& parameter)
{
    const auto learning = learningFor (control);
    if (learning == nullptr || ! learning->model.available())
        return;
    auto& model = learning->model;
    menu.addSeparator();
    const auto ties = model.ties();
    const auto tie = std::find_if (ties.begin(), ties.end(), [&] (const auto& t) { return parameter.paramID == juce::String (t.parameter); });
    if (tie != ties.end())
        menu.addItem (tieText (*tie, parameter), false, true, [] {});
    // A menu may stay open longer than the window.
    const auto later = [safe = juce::Component::SafePointer<juce::Component> (&control)] (auto what)
    {
        return [safe, what] { if (safe != nullptr) if (const auto l = learningFor (*safe)) what (*l, *safe); };
    };
    if (model.learning() == parameter.paramID)
        menu.addItem ("Stop waiting for a controller", later ([] (Learning& l, juce::Component&) { l.stop(); }));
    else
        menu.addItem ("Learn controller", later ([&parameter] (Learning& l, juce::Component& c) { l.wait (c, parameter); }));
    if (tie != ties.end())
        menu.addItem ("Forget controller", later ([&parameter] (Learning& l, juce::Component&) { l.model.untie (parameter.paramID); }));
}

/** At the mouse, or at the control if the keyboard asked for it. */
void showMenu (juce::Component& control, std::optional<juce::Point<int>> mouse, juce::RangedAudioParameter& parameter, std::function<void()> reset)
{
    std::unique_ptr<juce::HostProvidedContextMenu> hosts;
    auto* editor = control.findParentComponentOfClass<juce::AudioProcessorEditor>();
    if (editor != nullptr)
        if (auto* host = editor->getHostContext())
            hosts = host->getContextMenuForParameter (&parameter);

    if (const auto learning = learningFor (control); hosts != nullptr && (learning == nullptr || ! learning->model.available()))
    {
        hosts->showNativeMenu (editor->getLocalPoint (&control, mouse.value_or (control.getLocalBounds().getCentre())));
        return;
    }
    auto menu = parameterMenu (control, parameter, std::move (reset), hosts.get());
    menu.setLookAndFeel (&control.getLookAndFeel());
    const auto options = juce::PopupMenu::Options().withDeletionCheck (control);
    menu.showMenuAsync (mouse ? options.withMousePosition() : options.withTargetComponent (control));
}

} // namespace

void offerControllers (juce::Component& parent, ControllerModel& model)
{
    const auto* now = dynamic_cast<Learning*> (parent.getProperties()[controllersProperty].getObject());
    if (model.available() && (now == nullptr || &now->model != &model))
        parent.getProperties().set (controllersProperty, new Learning (parent, model));
}

juce::Component* learningControl (const juce::Component& anywhere)
{
    const auto learning = learningFor (anywhere);
    return learning != nullptr ? learning->control() : nullptr;
}

juce::String tieText (const tkt::ControllerTie& tie, const juce::RangedAudioParameter& p)
{
    const auto whole = tkt::tieFor (tie.controller, tie.parameter);
    const auto name = "CC " + juce::String (tie.controller);
    return tie == whole ? name : name + ", " + shownValue (p, tie.from) + " to " + shownValue (p, tie.to);
}

juce::PopupMenu parameterMenu (juce::Component& control, juce::RangedAudioParameter& parameter, std::function<void()> reset, const juce::HostProvidedContextMenu* host)
{
    juce::PopupMenu menu;
    if (host != nullptr)
        menu = host->getEquivalentPopupMenu();
    else
    {
        menu.addSectionHeader (parameter.getName (64));
        menu.addItem ("Reset to " + shownValue (parameter, parameter.convertFrom0to1 (parameter.getDefaultValue())), std::move (reset));
    }
    addControllers (menu, control, parameter);
    return menu;
}

void showParameterMenu (juce::Component& control, const juce::MouseEvent& e, juce::RangedAudioParameter& parameter, std::function<void()> reset)
{
    showMenu (control, e.getEventRelativeTo (&control).getPosition(), parameter, std::move (reset));
}

bool showParameterMenu (juce::Component& control, const juce::KeyPress& key, juce::RangedAudioParameter& parameter, std::function<void()> reset)
{
    if (key != juce::KeyPress (juce::KeyPress::F10Key, juce::ModifierKeys::shiftModifier, 0))
        return false;
    showMenu (control, {}, parameter, std::move (reset));
    return true;
}

//==============================================================================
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

int Knob::idealWidth() const { return juce::GlyphArrangement::getStringWidthInt (font (nameHeight_), name_) + 8; }

void Knob::rename (const juce::String& name, const juce::String& spokenName)
{
    setTitle (spokenName);
    if (std::exchange (name_, name) != name) repaint();
}

void Knob::setRest (float rest)
{
    if (std::exchange (rest_, std::optional<float> (rest)) != rest) repaint();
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
    const float rest = rest_ ? *rest_ : parameter_.getNormalisableRange().start < 0.0f && parameter_.getNormalisableRange().end > 0.0f
                         ? static_cast<float> (valueToProportionOfLength (0.0)) : 0.0f;
    lit.addCentredArc (c.x, c.y, radius, radius, 0.0f, from + all * juce::jmin (rest, part), from + all * juce::jmax (rest, part) + 0.001f, true);
    g.setColour (busy ? colours::accent : dim_ ? colours::faint : colours::soft);
    g.strokePath (lit, { 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    if (rest_)
    {
        g.setColour (dim_ && ! busy ? colours::faint : colours::dim);
        g.drawLine ({ c.getPointOnCircumference (radius + 2.6f, from + all * rest), c.getPointOnCircumference (radius - 3.6f, from + all * rest) }, 1.6f);
    }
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
    setValue (parameter_.convertFrom0to1 (rest_.value_or (parameter_.getDefaultValue())), juce::sendNotificationSync);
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
    if (showParameterMenu (*this, key, parameter_, [this] { reset(); }))
        return true;
    if (key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown() || key.getModifiers().isAltDown())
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
        showParameterMenu (*this, e, parameter_, [this] { reset(); });
    else
        Button::mouseDown (e);
}

void Lamp::reset() { setToggleState (parameter_.getDefaultValue() > 0.5f, juce::sendNotificationSync); }
bool Lamp::keyPressed (const juce::KeyPress& key) { return showParameterMenu (*this, key, parameter_, [this] { reset(); }) || Button::keyPressed (key); }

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
        showParameterMenu (*this, e, parameter_, [this] { reset(); });
    else
        Button::mouseDown (e);
}

void ModeSwitch::reset() { attachment_.setValueAsCompleteGesture (parameter_.convertFrom0to1 (parameter_.getDefaultValue())); }
bool ModeSwitch::keyPressed (const juce::KeyPress& key) { return showParameterMenu (*this, key, parameter_, [this] { reset(); }) || Button::keyPressed (key); }

void ModeSwitch::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) Button::mouseUp (e);
}

//==============================================================================
/** What a screen reader hears of a choice: the name that is lit, and the way to the others. */
class ChoiceValue final : public juce::AccessibilityValueInterface
{
public:
    explicit ChoiceValue (Choice& c) : choice_ (c) {}
    bool isReadOnly() const override { return false; }
    double getCurrentValue() const override { return choice_.chosen(); }
    juce::String getCurrentValueAsString() const override { return choice_.names()[choice_.chosen()]; }
    void setValue (double v) override { choice_.set (juce::roundToInt (v)); }
    void setValueAsString (const juce::String& s) override { if (const int i = choice_.names().indexOf (s, true); i >= 0) choice_.set (i); }
    AccessibleValueRange getRange() const override { return { { 0.0, static_cast<double> (choice_.names().size() - 1) }, 1.0 }; }

private:
    Choice& choice_;
};

Choice::Choice (juce::RangedAudioParameter& p, const juce::String& caption, const juce::String& spokenName, int offered)
    : parameter_ (p), name_ (caption), last_ (p.getAllValueStrings().size() - 1), names_ (p.getAllValueStrings()),
      attachment_ (p, [this] (float v)
      {
          const auto place = [this] (float normalized) { return juce::roundToInt (normalized * static_cast<float> (last_)); };
          const int now = place (parameter_.convertTo0to1 (v));
          chosen_ = now < names_.size() ? now : place (parameter_.getDefaultValue());
          if (auto* handler = getAccessibilityHandler()) handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
          repaint();
      })
{
    names_.removeRange (offered, names_.size());
    jassert (names_.size() >= 2);
    for (const auto& n : names_) widths_.push_back (juce::GlyphArrangement::getStringWidthInt (font (13.0f, true), n) + 18);
    caption_ = captionWidth();
    setTitle (spokenName);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
    attachment_.sendInitialUpdate();
}

Choice::~Choice() = default;

std::unique_ptr<juce::AccessibilityHandler> Choice::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider, juce::AccessibilityActions(),
                                                         juce::AccessibilityHandler::Interfaces { std::make_unique<ChoiceValue> (*this) });
}

int Choice::captionWidth() const { return name_.isEmpty() ? 0 : juce::GlyphArrangement::getStringWidthInt (font (13.0f), name_) + 10; }
int Choice::idealWidth (int caption) const { return std::accumulate (widths_.begin(), widths_.end(), caption); }

juce::Rectangle<int> Choice::place (int i) const
{
    int x = caption_;
    for (int k = 0; k < i; ++k) x += widths_[static_cast<std::size_t> (k)];
    return { x, 0, widths_[static_cast<std::size_t> (i)], getHeight() };
}

int Choice::at (juce::Point<int> p) const
{
    for (int i = 0; i < names_.size(); ++i)
        if (place (i).contains (p)) return i;
    return -1;
}

void Choice::hover (int i) { if (std::exchange (over_, i) != i) repaint(); }
void Choice::set (int i) { attachment_.setValueAsCompleteGesture (parameter_.convertFrom0to1 (static_cast<float> (juce::jlimit (0, names_.size() - 1, i)) / static_cast<float> (last_))); }
void Choice::reset() { attachment_.setValueAsCompleteGesture (parameter_.convertFrom0to1 (parameter_.getDefaultValue())); }

void Choice::paint (juce::Graphics& g)
{
    write (g, name_, getLocalBounds().toFloat().withWidth (static_cast<float> (caption_)), font (13.0f), dim_ ? colours::faint : colours::dim);
    const auto row = place (0).getUnion (place (names_.size() - 1)).toFloat().reduced (0.5f);
    g.setColour (juce::Colour (0xff0b111f));
    g.fillRoundedRectangle (row, 6.0f);
    const auto lit = place (chosen_).toFloat().reduced (0.5f);
    g.setColour (colours::line);
    g.fillRoundedRectangle (lit, 6.0f);
    g.setColour (colours::edge.withAlpha (0.8f));
    g.drawRoundedRectangle (row, 6.0f, 1.0f);
    g.setColour (dim_ ? colours::faint : colours::soft);
    g.drawRoundedRectangle (lit, 6.0f, 1.2f);
    for (int i = 0; i < names_.size(); ++i)
    {
        const bool on = i == chosen_, over = i == over_;
        write (g, names_[i], place (i).toFloat(), font (13.0f, true), over ? colours::frost : dim_ ? on ? colours::dim : colours::faint : on ? colours::frost : colours::dim, juce::Justification::centred);
    }
    if (hasKeyboardFocus (false))
        drawFocusRing (g, row, 6.0f);
}

void Choice::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) showParameterMenu (*this, e, parameter_, [this] { reset(); });
    else if (const int i = at (e.getPosition()); i >= 0) set (i);
}

bool Choice::keyPressed (const juce::KeyPress& key)
{
    using juce::KeyPress;
    if (showParameterMenu (*this, key, parameter_, [this] { reset(); }))
        return true;
    if (key.getModifiers().isAnyModifierKeyDown())
        return false;
    const int k = key.getKeyCode();
    if (k == KeyPress::rightKey || k == KeyPress::upKey) set (chosen_ + 1);
    else if (k == KeyPress::leftKey || k == KeyPress::downKey) set (chosen_ - 1);
    else if (k == KeyPress::homeKey) set (0);
    else if (k == KeyPress::endKey) set (names_.size() - 1);
    else if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) reset();
    else return false;
    return true;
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
    if (e.mods.isPopupMenu()) showParameterMenu (*this, e, parameter_, [this] { reset(); });
    else Slider::mouseDown (e);
}

bool LevelBar::keyPressed (const juce::KeyPress& key) { return showParameterMenu (*this, key, parameter_, [this] { reset(); }) || Slider::keyPressed (key); }

void LevelBar::reset()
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
