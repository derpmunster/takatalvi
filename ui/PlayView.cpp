#include "PlayView.h"
#include "PresetBar.h"
#include <tkt/Models.h>
#include <utility>

namespace ui {

/** One of the instruments, as the shadow it throws. */
class PlayView::Thumbnail final : public juce::Button
{
public:
    explicit Thumbnail (InstrumentKind k) : Button (Instrument::of (k).name), shape_ (Instrument::of (k).silhouette())
    {
        setTitle (getName());
        setMouseClickGrabsKeyboardFocus (false);
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto area = getLocalBounds().toFloat().reduced (0.5f);
        const bool on = getToggleState();
        g.setColour (on || down ? colours::panel : colours::night);
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (on ? colours::accent : over ? colours::edge : colours::line);
        g.drawRoundedRectangle (area, 6.0f, 1.2f);
        g.setColour (on ? colours::frost : over ? colours::dim : colours::faint);
        g.fillPath (shape_, juce::AffineTransform::scale (0.063f).translated (20.0f, area.getCentreY()));
        if (hasKeyboardFocus (false))
            drawFocusRing (g, getLocalBounds().toFloat(), 6.0f);
    }

private:
    const juce::Path shape_;
};

/** A switch with its name beside it, and a word on what it does. With a parameter, it is that parameter's. */
class PlayView::Switch final : public juce::Button
{
public:
    Switch (const juce::String& name, const juce::String& help, juce::RangedAudioParameter* p) : Button (name), help_ (help), parameter_ (p)
    {
        setTitle (name);
        setDescription (help);
        setClickingTogglesState (true);
        setMouseClickGrabsKeyboardFocus (false);
        if (p != nullptr) attachment_ = std::make_unique<juce::ButtonParameterAttachment> (*p, *this);
    }

    /** It is on for as long as something else says so, whatever its own state. */
    void setLit (bool l) { if (std::exchange (lit_, l) != l) repaint(); }

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto area = getLocalBounds().toFloat();
        const bool on = getToggleState() || lit_;
        const auto track = juce::Rectangle<float> (0.0f, area.getCentreY() - 8.0f, 30.0f, 16.0f).translated (2.0f, 0.0f);
        g.setColour (on ? colours::line : juce::Colour (0xff0b111f));
        g.fillRoundedRectangle (track, 8.0f);
        g.setColour (on ? colours::accent : over ? colours::faint : colours::edge);
        g.drawRoundedRectangle (track.reduced (0.5f), 7.5f, 1.0f);
        g.setColour (on ? colours::accent : over ? colours::soft : colours::dim);
        g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ on ? track.getRight() - 8.0f : track.getX() + 8.0f, track.getCentreY() }));
        const auto name = font (13.0f, true);
        const auto words = area.withTrimmedLeft (40.0f);
        write (g, getName(), words, name, on || over ? colours::frost : colours::soft);
        write (g, help_, words.withTrimmedLeft (juce::GlyphArrangement::getStringWidth (name, getName()) + 8.0f), font (12.0f), colours::dim);
        if (hasKeyboardFocus (false))
            drawFocusRing (g, area, 5.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu()) Button::mouseDown (e);
        else if (parameter_ != nullptr)
            showParameterMenu (*this, e, *parameter_, [this] { setToggleState (parameter_->getDefaultValue() > 0.5f, juce::sendNotificationSync); });
    }
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) Button::mouseUp (e); }

private:
    const juce::String help_;
    juce::RangedAudioParameter* const parameter_;
    bool lit_ = false;
    std::unique_ptr<juce::ButtonParameterAttachment> attachment_;
};

//==============================================================================
static InstrumentChoice& choiceOf (PlayModel& model, InstrumentChoice& otherwise)
{
    auto* has = dynamic_cast<HasInstrument*> (&model);
    return has != nullptr ? has->instrument() : otherwise;
}

/** Stays while the host runs. */
static bool& lightningWanted() { static bool wanted = true; return wanted; }
static bool& macrosWanted() { static bool wanted = true; return wanted; }

PlayView::PlayView (juce::AudioProcessor& p, PlayModel& m, PresetModel* presets)
    : processor_ (p), model_ (m), presets_ (presets), own_ (p), choice_ (choiceOf (m, own_)), stage_ (m)
{
    setOpaque (true);
    setTitle ("Play");

    // In the order in which the Tab key goes through them.
    addAndMakeVisible (stage_);
    for (int i = 0; i < kNumInstruments; ++i)
    {
        const auto kind = static_cast<InstrumentKind> (i);
        instruments_.push_back (std::make_unique<Thumbnail> (kind));
        instruments_.back()->onClick = [this, kind] { takeInstrument (kind); };
        addAndMakeVisible (*instruments_.back());
    }
    for (int i = 0; i < 12; ++i)
    {
        roots_.push_back (std::make_unique<TextButton> (juce::String(), TextButton::Kind::Pill));
        roots_.back()->onClick = [this, i] { chooseRoot (model_.tuning (isBass (stage_.shown()) ? tkt::Part::Bass : tkt::Part::GuitarLeft).midi[0] + i); };
        addAndMakeVisible (*roots_.back());
    }
    palm_ = std::make_unique<Switch> ("Palm mute", "or hold Shift", nullptr);
    palm_->onClick = [this] { stage_.setMuted (palm_->getToggleState()); };
    addAndMakeVisible (*palm_);
    if (auto* parameter = find ("strum_mode"))
    {
        strumMode_ = std::make_unique<Switch> ("Strum mode", "keys finger, a strum strikes", parameter);
        addAndMakeVisible (*strumMode_);
    }

    lightning_ = std::make_unique<Switch> ("Lightning", juce::String(), nullptr);
    lightning_->setDescription ("Lightning and lines of speed around the instrument while it plays");
    lightning_->setToggleState (lightningWanted(), juce::dontSendNotification);
    lightning_->onClick = [this] { stage_.setLightning (lightningWanted() = lightning_->getToggleState()); };
    stage_.setLightning (lightningWanted());
    addAndMakeVisible (*lightning_);

    kill_ = find ("guitar_kill");
    palmDepth_ = find ("palm_depth");
    pickup_ = find ("guitar_pickup");
    hand_ = find ("bass_hand");
    amp_ = find ("bass_amp");
    using Row = std::vector<std::pair<const char*, const char*>>;
    const auto fill = [this] (std::vector<std::unique_ptr<Knob>>& knobs, const juce::String& whose, const Row& row)
    {
        for (const auto& [id, name] : row)
            if (auto* parameter = find (id))
            {
                knobs.push_back (std::make_unique<Knob> (*parameter, name, whose + name, 13.0f));
                addChildComponent (*knobs.back());
            }
    };
    fill (knobs_[0], "Guitar ", { { "palm_depth", "Palm mute" }, { "pick_position", "Pick place" }, { "amp_drive", "Drive" }, { "amp_tight", "Tight" }, { "amp_low", "Low" }, { "amp_high", "High" }, { "machine_level", "Machine" }, { "guitar_width", "Width" } });
    // The guitar's amp does nothing for a bass, which has its own.
    fill (knobs_[1], "Bass ", { { "palm_depth", "Palm mute" }, { "pick_position", "Pick place" }, { "bass_drive", "Drive" }, { "bass_low", "Low part" }, { "bass_high", "High part" }, { "bass_tone", "Tone" } });

    if (presets_ != nullptr)
    {
        const Row row { { "macro_1", "1" }, { "macro_2", "2" }, { "macro_3", "3" }, { "macro_4", "4" }, { "macro_5", "5" }, { "macro_6", "6" }, { "macro_7", "7" }, { "macro_8", "8" } };
        fill (knobs_[2], "Macro ", row);
        macros_.setDescription ("The eight knobs of the preset");
        macros_.onClick = [this] { showMacros (true); };
        hands_.onClick = [this] { showMacros (false); };
        addAndMakeVisible (macros_);
        addAndMakeVisible (hands_);
        presets_->addChangeListener (this);
        preset_ = presets_->chosenName();
        nameMacros (*presets_, [this] (int i) { return knobs_[2][static_cast<std::size_t> (i)].get(); });
    }

    stage_.palmDepth = [this] { return palmDepth(); };
    stage_.kill = [this] (bool down) // the host can write down what the thumb does
    {
        if (kill_ == nullptr) return;
        if (down) kill_->beginChangeGesture();
        kill_->setValueNotifyingHost (down ? 1.0f : 0.0f);
        if (! down) kill_->endChangeGesture();
    };
    stage_.stepRoot = [this] (int by)
    {
        const int low = model_.tuning (isBass (stage_.shown()) ? tkt::Part::Bass : tkt::Part::GuitarLeft).midi[0];
        chooseRoot (low + ((model_.root() - low + by) % 12 + 12) % 12);
    };
    stage_.chooseInstrument = [this] (int n) { takeInstrument (static_cast<InstrumentKind> (n)); };
    stage_.refused = [this] { say ("The host is not playing any sound", 3.0); };
    stage_.keysMoved = [this] { showHint(); };
    stage_.pointedAt = [this] (const juce::String& note) { pointed_ = note; showHint(); };

    stage_.show (choice_.shown());
    refresh();
    showHint();
    clock_ = { this, [this] (double now) { if (isShowing()) tick (now); } };
}

PlayView::~PlayView()
{
    if (presets_ != nullptr) presets_->removeChangeListener (this);
}

void PlayView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    nameMacros (*presets_, [this] (int i) { return knobs_[2][static_cast<std::size_t> (i)].get(); });
    if (const auto name = presets_->chosenName(); std::exchange (preset_, name) != name) showMacros (true);
}

void PlayView::showMacros (bool macros)
{
    macrosWanted() = macros;
    refresh();
}

std::size_t PlayView::row() const { return presets_ != nullptr && macrosWanted() ? 2 : isBass (stage_.shown()) ? 1 : 0; }

float PlayView::palmDepth() const
{
    float depth = palmDepth_ != nullptr ? valueOf (palmDepth_) : 1.0f;
    if (presets_ != nullptr)
    {
        const auto macros = presets_->macros();
        for (std::size_t i = 0; i < macros.size(); ++i)
            for (const auto& t : macros[i].targets)
                if (t.parameter == "palm_depth") depth += (valueOf (&knobs_[2][i]->parameter()) - macros[i].rest) * t.amount;
    }
    return juce::jlimit (0.0f, 1.0f, depth);
}

juce::Button& PlayView::instrumentButton (InstrumentKind k) const { return *instruments_[static_cast<std::size_t> (k)]; }
juce::Button& PlayView::palmSwitch() const { return *palm_; }
juce::Button& PlayView::lightningSwitch() const { return *lightning_; }
juce::Button* PlayView::strumSwitch() const { return strumMode_.get(); }

juce::RangedAudioParameter* PlayView::find (const char* id) const
{
    for (auto* each : processor_.getParameters())
        if (auto* own = dynamic_cast<juce::RangedAudioParameter*> (each); own != nullptr && own->paramID == id) return own;
    return nullptr;
}

float PlayView::valueOf (const juce::RangedAudioParameter* p) const { return p != nullptr ? p->convertFrom0to1 (p->getValue()) : 0.0f; }

Knob* PlayView::knob (const juce::String& id) const
{
    for (const auto& k : knobs_[row()])
        if (k->parameter().paramID == id) return k.get();
    return nullptr;
}

//============================================================================== what is chosen
void PlayView::takeInstrument (InstrumentKind kind)
{
    stage_.letGo(); // on the instrument that it was struck on
    choice_.choose (kind);
    showMacros (false); // they are the preset's, which may have been for another instrument
}

void PlayView::chooseRoot (int note)
{
    model_.setRoot (note);
    refresh();
}

/** What makes this sound, as it is now and not as the button once set it. */
juce::String PlayView::describe (InstrumentKind kind) const
{
    const auto number = [this] (const juce::RangedAudioParameter* p) { return juce::roundToInt (valueOf (p)); };
    juce::String s;
    if (isBass (kind))
    {
        const auto hand = static_cast<tkt::BassHand> (number (hand_));
        s = hand == tkt::BassHand::Pick ? "Played with a pick" : hand == tkt::BassHand::Slap ? "Slapped" : "Played with the fingers";
        s << (static_cast<tkt::BassRigKind> (number (amp_)) == tkt::BassRigKind::Driven ? ", driven amp" : ", clean amp");
    }
    else
    {
        const auto pickup = static_cast<tkt::PickupKind> (number (pickup_));
        s = pickup == tkt::PickupKind::ThickHumbucker ? "Thick humbucker" : pickup == tkt::PickupKind::Clear ? "Clear pickup" : "Tight modern humbucker";
        if (kind == InstrumentKind::SixString)
            return juce::String (pickup == tkt::PickupKind::ThickHumbucker ? "Humbucker at the neck" : pickup == tkt::PickupKind::Clear ? "One coil at the bridge" : "Humbucker at the bridge") + ". Six strings, tuned down to C#";
        if (kind == InstrumentKind::Industrial) s << ", with the machine layer";
    }
    return s + ". Standard tuning";
}

void PlayView::refresh()
{
    const auto kind = choice_.shown();
    const bool bass = isBass (kind);
    if (kind != stage_.shown())
    {
        stage_.show (kind);
        root_ = -1;
        pointed_ = {};
        showHint();
    }
    if (const auto d = describe (kind); d != description_)
    {
        description_ = d;
        repaint (getLocalBounds().removeFromTop (headerHeight));
    }
    for (int i = 0; i < kNumInstruments; ++i)
        instruments_[static_cast<std::size_t> (i)]->setToggleState (i == static_cast<int> (kind), juce::dontSendNotification);
    const auto now = row();
    for (std::size_t r = 0; r < knobs_.size(); ++r)
        for (auto& k : knobs_[r]) k->setVisible (r == now);
    macros_.setToggleState (now == 2, juce::dontSendNotification);
    hands_.setToggleState (now != 2, juce::dontSendNotification);
    hands_.setButtonText (bass ? "Bass" : "Guitar");
    hands_.setDescription (bass ? "The bass's own knobs" : "The guitar's own knobs");

    if (const int root = model_.root(); root != root_)
    {
        root_ = root;
        const int low = model_.tuning (bass ? tkt::Part::Bass : tkt::Part::GuitarLeft).midi[0];
        for (int i = 0; i < 12; ++i)
        {
            auto& b = *roots_[static_cast<std::size_t> (i)];
            const auto chord = noteName (low + i, false) + "5";
            b.setButtonText (chord);
            b.setTitle ("Power chord " + chord);
            b.setToggleState ((root - low - i) % 12 == 0, juce::dontSendNotification);
        }
    }
    palm_->setLit (stage_.isMuted());
}

//============================================================================== time
void PlayView::tick (double now)
{
    if (now + 0.001 < due_ && now > due_ - 1.0) return; // a clock that jumped back begins again
    due_ = juce::jmax (due_ + 1.0 / 60.0, now);
    if (due_ > now + 1.0) due_ = now;
    const double passed = juce::jlimit (0.0, 0.05, now - last_);
    last_ = now;
    advance (passed);
}

void PlayView::advance (double seconds)
{
    // The host may take the mouse away in the middle of a strum, and then nobody says that the button came up.
    unheld_ = stage_.isHeld() && ! stage_.isTouched() && buttonIsDown != nullptr && ! buttonIsDown() ? unheld_ + seconds : 0.0;
    if (unheld_ > 0.25)
    {
        stage_.letGo();
        unheld_ = 0;
    }
    refresh();
    if (stage_.advance (seconds)) ++pictures_;
    if (messageLeft_ > 0 && (messageLeft_ -= seconds) <= 0) showHint();
}

void PlayView::visibilityChanged()
{
    if (! isVisible())
    {
        stage_.letGo();
        return;
    }
    stage_.catchUp();
    refresh();
}

void PlayView::say (const juce::String& s, double seconds)
{
    message_ = s;
    messageLeft_ = seconds;
    showHint();
}

void PlayView::showHint()
{
    const auto s = messageLeft_ > 0 ? message_ : pointed_.isNotEmpty() ? pointed_
                 : juce::String (stage_.hasKeyboardFocus (false) ? "Down and up strum, left and right choose the chord, 1 to 7 the instrument. Shift mutes, Escape damps"
                                                                 : "Click a string to pick it, on a fret to play that note. Drag across the strings to strum");
    if (std::exchange (shownHint_, s) != s) repaint (hintArea());
}

//============================================================================== the picture
void PlayView::resized()
{
    for (int i = 0; i < kNumInstruments; ++i)
        instruments_[static_cast<std::size_t> (i)]->setBounds (getWidth() - 24 - (kNumInstruments - i) * 92 + 8, 18, 84, 44);
    const auto s = strip();
    stage_.setBounds (getLocalBounds().withTrimmedTop (headerHeight).withBottom (hintArea().getY()));

    int x = 24;
    for (auto& b : roots_)
    {
        b->setBounds (x, s.getY() + 40, 38, 32);
        x += 42;
    }
    palm_->setBounds (22, s.getBottom() - 56, 190, 24);
    lightning_->setBounds (getWidth() - 24 - 104, hintArea().getY(), 104, 24);
    if (strumMode_ != nullptr) strumMode_->setBounds (220, s.getBottom() - 56, 290, 24);

    const int y = presets_ != nullptr ? s.getBottom() - 16 - knobHeight : s.getCentreY() - knobHeight / 2;
    for (auto& row : knobs_)
        for (std::size_t i = 0; i < row.size(); ++i)
            row[i]->setBounds (getWidth() - 16 - static_cast<int> (row.size() - i) * knobWidth, y, knobWidth, knobHeight);
    hands_.setBounds (getWidth() - 24 - 76, s.getY() + 14, 76, 28);
    macros_.setBounds (hands_.getX() - 6 - 76, s.getY() + 14, 76, 28);
}

void PlayView::paint (juce::Graphics& g)
{
    g.fillAll (colours::night);
    write (g, stage_.instrument().name, { 24.0f, 14.0f, 500.0f, 28.0f }, font (21.0f, true), colours::frost);
    write (g, description_, { 24.0f, 42.0f, 560.0f, 20.0f }, font (13.5f), colours::dim);
    write (g, shownHint_, hintArea().toFloat(), font (13.0f), messageLeft_ > 0 || pointed_.isNotEmpty() ? colours::soft : colours::dim, juce::Justification::centred);

    const auto s = strip().toFloat();
    g.setColour (colours::dusk);
    g.fillRect (s);
    g.setColour (colours::line);
    g.fillRect (s.withHeight (1.0f));
    const auto name = font (13.0f, true);
    write (g, "A strum plays", { 24.0f, s.getY() + 14.0f, 200.0f, 20.0f }, name, colours::soft);
    write (g, "this power chord, or what you hold on the keys", { 24.0f + juce::GlyphArrangement::getStringWidth (name, "A strum plays") + 6.0f, s.getY() + 14.0f, 400.0f, 20.0f }, font (13.0f), colours::dim);
}

} // namespace ui
