#include "InstrumentStage.h"
#include <cmath>
#include <utility>

namespace ui {

using P = juce::Point<float>;

juce::String noteName (int note, bool withOctave)
{
    static constexpr std::array<const char*, 12> names { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[static_cast<std::size_t> ((note % 12 + 12) % 12)]) + (withOctave ? juce::String (note / 12 - 1) : juce::String());
}

InstrumentStage::InstrumentStage (PlayModel& m) : model_ (m), instrument_ (&Instrument::of (InstrumentKind::Rhythm))
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false); // the typing keyboard is the host's while somebody plays with the mouse
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    show (InstrumentKind::Rhythm);
}

InstrumentStage::~InstrumentStage() { letGo(); }

void InstrumentStage::show (InstrumentKind kind)
{
    letGo();
    instrument_ = &Instrument::of (kind);
    catchUp();
    pointedString_ = -1;
    image_ = {};
    setTitle (instrument_->name);
    setDescription ("Down and up strike the chord, left and right choose it, 1 to 6 choose the instrument, Shift mutes, Escape damps");
    resized();
}

void InstrumentStage::catchUp()
{
    strings_.use (*instrument_);
    lightning_.use (*instrument_);
    eyes_ = 0;
    killed_ = instrument_->kill.radius > 0 && model_.isKilled();
    for (int s = 0; s < instrument_->strings; ++s) strings_.set (s, model_.sounding (part(), s));
    labelLit_.fill (false);
    repaint();
}

void InstrumentStage::resized()
{
    // The longest and the widest of them fit, so that all are drawn at one size.
    const auto w = static_cast<float> (getWidth()), h = static_cast<float> (getHeight());
    k_ = juce::jmax (0.01f, juce::jmin ((w - 32.0f) / 1222.0f, (h - 24.0f) / 408.0f));
    ox_ = (w - 1222.0f * k_) * 0.5f + 230.0f * k_;
    oy_ = h * 0.5f;
    lightning_.setView ({ fromScreen ({ 0, 0 }), fromScreen ({ w, h }) });
}

void InstrumentStage::setLightning (bool on)
{
    lightning_.setOn (on);
    repaint();
}

/** 0 on the lowest string and 1 on the highest. */
float InstrumentStage::across (P mm) const noexcept
{
    return 0.5f - mm.y / instrument_->spacing (mm.x) / static_cast<float> (instrument_->strings - 1);
}

//============================================================================== the hand
void InstrumentStage::hold (const juce::MouseEvent& e, bool strikes)
{
    const P mm = fromScreen (e.position);
    Held h;
    h.source = e.source.getIndex();
    h.touch = e.source.isTouch();
    h.last = mm;
    h.turn.start (across (mm), static_cast<double> (e.eventTime.toMilliseconds()) * 0.001);

    if (const int string = instrument_->stringAt (mm); strikes && string >= 0 && mm.x > -6.0f && mm.x < instrument_->scale + 10.0f)
    {
        const bool onBoard = mm.x < instrument_->boardEnd();
        tkt::Stroke s;
        s.string = static_cast<std::uint8_t> (string);
        s.fret = static_cast<std::uint8_t> (onBoard ? instrument_->fretAt (mm.x) : asFingered);
        s.velocity = 0.85f;
        s.position = onBoard ? -1.0f : instrument_->pickPlace (mm.x); // a finger on the board says nothing of the pick
        s.palm = palm();
        h.struck = true; // also if nobody plays: then it was no click beside them
        if (model_.strike (s)) h.string = string;
        else if (refused != nullptr) refused();
    }
    held_ = h;
}

void InstrumentStage::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || held_) return;
    setShift (e.mods.isShiftDown());
    point (-1, 0);
    if (isOnSwitch (fromScreen (e.position)))
    {
        held_ = Held {};
        held_->source = e.source.getIndex();
        held_->touch = e.source.isTouch();
        held_->kills = held_->struck = true;
        if (kill != nullptr) kill (true);
        return;
    }
    hold (e, true);
}

void InstrumentStage::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    if (! held_) hold (e, false); // it had been given up for lost
    auto& h = *held_;
    if (h.source != e.source.getIndex() || h.kills) return;
    setShift (e.mods.isShiftDown());

    const P mm = fromScreen (e.position);
    const auto& i = *instrument_;
    const auto crossed = [&] (float from, float to)
    {
        if (mm.x < -6.0f || mm.x > i.scale + 10.0f) return false;
        const float gaps = static_cast<float> (i.strings - 1), low = juce::jmin (from, to) * gaps, high = juce::jmax (from, to) * gaps;
        for (int s = 0; s < i.strings; ++s)
            if (s != h.string && static_cast<float> (s) >= low && static_cast<float> (s) <= high) return true;
        return false;
    };
    if (const auto speed = h.turn.move (across (mm), static_cast<double> (e.eventTime.toMilliseconds()) * 0.001, crossed))
    {
        if (h.string >= 0) model_.letGo (std::exchange (h.string, -1)); // the strum takes it over
        h.struck = true;
        if (model_.strum (h.turn.isUp(), *speed, StrumTurn::force (*speed), i.pickPlace (mm.x), palm())) h.strums = true;
        else if (refused != nullptr) refused();
    }
    h.last = mm;
}

void InstrumentStage::mouseUp (const juce::MouseEvent& e)
{
    if (! held_ || held_->source != e.source.getIndex()) return;
    const bool struck = held_->struck;
    letGo();
    if (! struck) damp();
}

void InstrumentStage::letGo()
{
    if (! held_) return;
    const auto h = *std::exchange (held_, std::nullopt);
    if (h.string >= 0) model_.letGo (h.string);
    if (h.strums) model_.endStrum();
    if (h.kills && kill != nullptr) kill (false);
}

/** To let go of what has been let go is to damp it. */
void InstrumentStage::damp()
{
    model_.endStrum();
    for (int s = 0; s < instrument_->strings; ++s) model_.letGo (s);
}

void InstrumentStage::strum (bool up, float speed, float position)
{
    if (model_.strum (up, speed, StrumTurn::force (speed), position, palm())) model_.endStrum(); // it rings on by itself
    else if (refused != nullptr) refused();
}

bool InstrumentStage::keyPressed (const juce::KeyPress& key)
{
    using juce::KeyPress;
    if (key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown() || key.getModifiers().isAltDown()) // two keys on a Mac, one elsewhere
        return false;
    setShift (key.getModifiers().isShiftDown());
    const int k = key.getKeyCode();
    if (k == KeyPress::downKey)       strum (false, 0.75f);
    else if (k == KeyPress::upKey)    strum (true, 0.75f);
    else if (k == KeyPress::leftKey)  { if (stepRoot != nullptr) stepRoot (-1); }
    else if (k == KeyPress::rightKey) { if (stepRoot != nullptr) stepRoot (1); }
    else if (k == KeyPress::escapeKey) { letGo(); damp(); }
    else if (k >= '1' && k < '1' + kNumInstruments) { if (chooseInstrument != nullptr) chooseInstrument (k - '1'); }
    else return false; // the space bar and all else are the host's
    return true;
}

void InstrumentStage::setMuted (bool m)
{
    if (std::exchange (muted_, m) != m) drawAgain ({ instrument_->scale - 70, -80, 70, 160 });
}

void InstrumentStage::setShift (bool s)
{
    if (std::exchange (shift_, s) != s) drawAgain ({ instrument_->scale - 70, -80, 70, 160 });
}

void InstrumentStage::mouseMove (const juce::MouseEvent& e)
{
    const P mm = fromScreen (e.position);
    setShift (e.mods.isShiftDown());
    if (const bool over = isOnSwitch (mm); std::exchange (overSwitch_, over) != over)
    {
        point (-1, 0);
        if (pointedAt != nullptr) pointedAt (over ? "Kill switch: cuts the guitar off while you hold it" : juce::String());
    }
    if (overSwitch_) return;
    const int string = mm.x > -6.0f && mm.x < instrument_->scale + 10.0f ? instrument_->stringAt (mm) : -1;
    point (string, string >= 0 ? instrument_->fretAt (mm.x) : 0);
}

void InstrumentStage::point (int string, int fret)
{
    if (string == pointedString_ && fret == pointedFret_) return;
    const auto spot = [this] { if (pointedString_ >= 0 && pointedFret_ > 0) drawAgain (juce::Rectangle<float> (20, 20).withCentre (fromScreen (placeOf (pointedString_, static_cast<float> (pointedFret_))))); };
    spot();
    pointedString_ = string;
    pointedFret_ = fret;
    spot();
    if (pointedAt != nullptr) pointedAt (string < 0 ? juce::String() : noteName (model_.tuning (part()).midi[static_cast<std::size_t> (string)] + fret, true));
}

//============================================================================== the picture
bool InstrumentStage::advance (double seconds)
{
    strings_.advance (seconds);
    bool any = false, sounds = false;
    for (int s = 0; s < instrument_->strings; ++s)
    {
        strings_.set (s, model_.sounding (part(), s));
        if (const auto change = strings_.takeChange (s); ! change.isEmpty())
        {
            drawAgain (change);
            any = true;
        }
        sounds = sounds || strings_.isLit (s);
        if (const float force = strings_.takeStroke (s); force > 0)
        {
            const float x = isMuted() ? instrument_->scale - 30.0f : 640.0f;
            lightning_.strike (s, { x, instrument_->stringY (s, x) }, force, strings_.palm (s));
        }
        if (std::exchange (labelLit_[static_cast<std::size_t> (s)], strings_.isLit (s)) != strings_.isLit (s))
            for (const auto& t : instrument_->tuners)
                if (t.string == s) repaint (labelOf (t).getSmallestIntegerContainer());
    }
    if (const float now = juce::jlimit (0.0f, 1.0f, eyes_ + static_cast<float> (seconds) * (sounds ? 14.0f : -2.0f)); ! juce::exactlyEqual (std::exchange (eyes_, now), now) && ! instrument_->eyes.empty())
    {
        for (const auto& e : instrument_->eyes) drawAgain (pathOf (e).getBounds().expanded (2.0f));
        any = true;
    }
    if (const bool now = instrument_->kill.radius > 0 && model_.isKilled(); std::exchange (killed_, now) != now)
    {
        drawAgain (switchArea());
        any = true;
    }
    lightning_.advance (seconds, strings_);
    if (lightning_.takeChange())
    {
        repaint();
        any = true;
    }
    return any;
}

void InstrumentStage::drawAgain (juce::Rectangle<float> mm)
{
    repaint (juce::Rectangle<float> (toScreen (mm.getTopLeft()), toScreen (mm.getBottomRight())).getSmallestIntegerContainer().expanded (1));
}

juce::Rectangle<float> InstrumentStage::labelOf (const Instrument::Tuner& t) const
{
    return juce::Rectangle<float> (34.0f, 14.0f).withCentre (toScreen ({ t.peg.x, t.peg.y + static_cast<float> (t.side) * 13.5f }));
}

void InstrumentStage::drawStill (juce::Graphics& g) const
{
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.addTransform (juce::AffineTransform::scale (k_).translated (ox_, oy_));
        pictures_[static_cast<std::size_t> (instrument_->kind)]->draw (g);
        strings_.drawBed (g);
    }
    for (const int n : { 3, 5, 7, 9, 12, 15, 17, 19, 21 })
    {
        const float x = instrument_->fingerX (static_cast<float> (n)), y = instrument_->half (x) + 11.0f;
        bool covered = false; // some bodies reach far up below the board
        for (const float side : { -8.0f, 8.0f })
            for (const float end : { -5.0f, 6.0f }) covered = covered || ui::contains (instrument_->body, { x + side, y + end });
        if (covered) continue;
        write (g, juce::String (n), juce::Rectangle<float> (24, 14).withCentre (toScreen ({ x, y })), font (11.0f), colours::dim, juce::Justification::centred);
    }
}

/** They burn for as long as something sounds. */
void InstrumentStage::drawEyes (juce::Graphics& g) const
{
    if (eyes_ <= 0) return;
    for (const auto& e : instrument_->eyes)
    {
        const auto iris = pathOf (e);
        const auto box = iris.getBounds();
        g.setColour (colours::accent.withAlpha (eyes_));
        g.fillPath (iris);
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (iris);
        const auto middle = box.getCentre() + P (box.getWidth() * 0.06f, 0);
        const auto round = [&] (float r, juce::Colour c) { g.setColour (c.withAlpha (eyes_)); g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (middle)); };
        round (13.0f, colours::night);
        round (10.0f, colours::accent);
        round (4.5f, colours::frost);
    }
}

/** A button under the thumb. It sinks and lights up while the guitar is cut off, whoever holds it. */
void InstrumentStage::drawSwitch (juce::Graphics& g) const
{
    const auto& d = instrument_->kill;
    if (d.radius <= 0) return;
    const auto round = [&] (float r, juce::Colour c) { g.setColour (c); g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (d.place)); };
    if (killed_)
        for (const float glow : { 8.0f, 5.5f }) round (d.radius + glow, colours::accent.withAlpha (0.22f));
    round (d.radius + 3.0f, colours::night);
    round (d.radius + 1.8f, colours::frost);
    round (d.radius + 0.4f, colours::night);
    round (d.radius * (killed_ ? 0.66f : 0.78f), killed_ ? colours::accent : colours::frost);
    juce::Path cross; // what it does to the sound
    const float a = d.radius * 0.3f;
    cross.addLineSegment ({ d.place.translated (-a, -a), d.place.translated (a, a) }, d.radius * 0.17f);
    cross.addLineSegment ({ d.place.translated (-a, a), d.place.translated (a, -a) }, d.radius * 0.17f);
    g.setColour (colours::night);
    g.fillPath (cross);
}

void InstrumentStage::drawLabels (juce::Graphics& g) const
{
    const auto tuning = model_.tuning (part());
    for (const auto& t : instrument_->tuners)
        if (const auto area = labelOf (t); g.getClipBounds().toFloat().intersects (area))
            write (g, noteName (tuning.midi[static_cast<std::size_t> (t.string)], true), area, font (11.0f), strings_.isLit (t.string) ? colours::accent : colours::dim, juce::Justification::centred);
}

void InstrumentStage::paint (juce::Graphics& g)
{
    auto& picture = pictures_[static_cast<std::size_t> (instrument_->kind)];
    if (picture == nullptr) picture = std::make_unique<InstrumentPicture> (*instrument_);

    // Where this lies on the screen, in its pixels. In a window of any size that is seldom at a whole one.
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto* top = getTopLevelComponent();
    const P corner = top->getLocalPoint (this, P()), beside = top->getLocalPoint (this, P (100, 0));
    const P origin = corner * (scale * 100.0f / juce::jmax (1.0f, beside.x - corner.x)), whole { std::round (origin.x), std::round (origin.y) }, shift = origin - whole;

    // Hundreds of lines, drawn once for each size of the window, on the pixels on which they will be seen.
    const int w = juce::jmax (1, juce::roundToInt (std::ceil (static_cast<float> (getWidth()) * scale + shift.x))), h = juce::jmax (1, juce::roundToInt (std::ceil (static_cast<float> (getHeight()) * scale + shift.y)));
    if (image_.getWidth() != w || image_.getHeight() != h || ! juce::approximatelyEqual (scale, imageScale_) || shift.getDistanceFrom (imageShift_) > 0.05f)
    {
        image_ = juce::Image (juce::Image::ARGB, w, h, true);
        imageScale_ = scale;
        imageShift_ = shift;
        juce::Graphics own (image_);
        own.addTransform (juce::AffineTransform::scale (scale).translated (shift));
        drawStill (own);
    }
    const auto inMillimetres = juce::AffineTransform::scale (k_).translated (ox_, oy_);
    g.fillAll (colours::night);
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.addTransform (inMillimetres);
        lightning_.drawBehind (g);
    }
    g.setOpacity (1.0f);
    g.drawImageTransformed (image_, juce::AffineTransform::translation (-shift).scaled (1.0f / scale));

    const auto clip = g.getClipBounds().toFloat();
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.addTransform (inMillimetres);
        lightning_.drawFire (g, eyes_);
        drawEyes (g);
        drawSwitch (g);
        strings_.draw (g, juce::Rectangle<float> (fromScreen (clip.getTopLeft()), fromScreen (clip.getBottomRight())), { scale * k_, origin + P (ox_, oy_) * scale });
        if (isMuted()) // the palm waits before the bridge
        {
            juce::Path hand;
            for (int n = 0; n < 7; ++n)
            {
                const float x = instrument_->scale - 14.0f - 6.5f * static_cast<float> (n), y = instrument_->half (x) - instrument_->margin * 0.4f;
                hand.addLineSegment ({ x + 6.0f, -y, x - 6.0f, y }, 0.8f);
            }
            g.setColour (colours::soft);
            g.fillPath (hand);
        }
        if (pointedString_ >= 0 && pointedFret_ > 0)
        {
            const auto c = fromScreen (placeOf (pointedString_, static_cast<float> (pointedFret_)));
            g.setColour (colours::frost.withAlpha (0.8f));
            g.drawEllipse (juce::Rectangle<float> (9, 9).withCentre (c), 1.2f);
        }
        lightning_.draw (g);
    }
    drawLabels (g);
    if (hasKeyboardFocus (false))
        drawFocusRing (g, getLocalBounds().toFloat().reduced (6.0f, 2.0f), 6.0f);
}

std::unique_ptr<juce::AccessibilityHandler> InstrumentStage::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::button,
        juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { strum (false, 0.75f); }));
}

} // namespace ui
