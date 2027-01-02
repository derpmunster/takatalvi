#include "RiffsView.h"
#include "RiffFiles.h"
#include <tkt/Engine.h>
#include <algorithm>
#include <cmath>

namespace ui {

using juce::KeyPress;

/** What is taken hold of to drag the riff out of the window. */
class RiffsView::Handle final : public juce::Component
{
public:
    explicit Handle (RiffsView& v) : view_ (v)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setAccessible (false); // the button beside it does the same without a mouse
    }
    static int idealWidth() { return juce::GlyphArrangement::getStringWidthInt (font (13.0f, true), words()) + 42; }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat().reduced (0.5f);
        const bool on = isEnabled(), over = on && isMouseOver();
        g.setColour (colours::panel);
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (over ? colours::soft : colours::line);
        g.drawRoundedRectangle (area, 6.0f, 1.2f);
        const auto colour = ! on ? colours::edge : over ? colours::frost : colours::dim;
        g.setColour (colour);
        for (int i = 0; i < 6; ++i)
            g.fillEllipse (juce::Rectangle<float> (2.6f, 2.6f).withCentre ({ 14.0f + 5.0f * static_cast<float> (i % 2), area.getCentreY() + 5.0f * static_cast<float> (i / 2 - 1) }));
        write (g, words(), area.withTrimmedLeft (28.0f), font (13.0f, true), colour);
    }
    void enablementChanged() override { repaint(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override { gone_ = false; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (gone_ || ! isEnabled() || e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 5) return;
        gone_ = true; // once for each time that it is taken
        view_.startDrag();
    }

private:
    static juce::String words() { return "Drag MIDI"; }
    RiffsView& view_;
    bool gone_ = false;
};

//==============================================================================
RiffsView::RiffsView (RiffModel& m) : model_ (m), save_ (text (m.hasPianoRoll() ? "Save…" : "Save MIDI…"), TextButton::Kind::Pill), handle_ (std::make_unique<Handle> (*this))
{
    setOpaque (true);
    setTitle ("Riffs");

    search_.setTitle ("Search riffs");
    search_.setFont (font (14.0f));
    search_.setTextToShowWhenEmpty ("Name, kind, tempo or meter", colours::faint);
    search_.setIndents (10, 0);
    search_.setJustification (juce::Justification::centredLeft);
    search_.setColour (juce::TextEditor::textColourId, colours::frost);
    search_.setColour (juce::TextEditor::highlightColourId, colours::edge);
    search_.setColour (juce::TextEditor::highlightedTextColourId, colours::frost);
    for (const int id : { juce::TextEditor::backgroundColourId, juce::TextEditor::outlineColourId, juce::TextEditor::focusedOutlineColourId }) search_.setColour (id, juce::Colours::transparentBlack);
    search_.setColour (juce::CaretComponent::caretColourId, colours::frost);
    search_.onTextChange = [this] { filter(); };
    search_.addKeyListener (this);

    list_.setTitle ("Riffs");
    list_.setModel (this);
    list_.setRowHeight (46);
    for (const int id : { juce::ListBox::backgroundColourId, juce::ListBox::outlineColourId }) list_.setColour (id, juce::Colours::transparentBlack);

    sheet_.setTitle ("Tab");
    sheet_.setViewedComponent (&staff_, false);
    sheet_.setScrollBarsShown (true, false);
    sheet_.setWantsKeyboardFocus (true);
    for (auto* v : { static_cast<juce::Viewport*> (&sheet_), list_.getViewport() })
    {
        v->setScrollBarThickness (10);
        v->getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, colours::edge);
    }

    save_.setTitle ("Save as MIDI file");
    roll_.onClick = [this] { toPianoRoll(); };
    play_.onClick = [this] { play (! holding_); };
    guitar_.onClick = [this] { showBass (false); };
    bass_.onClick = [this] { showBass (true); };
    save_.onClick = [this]
    {
        const auto* riff = part();
        if (riff == nullptr) return;
        chooser_ = std::make_unique<juce::FileChooser> ("The riff as MIDI", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (riffFiles::nameOf (*riff)), "*.mid");
        chooser_->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                               [this] (const juce::FileChooser& c) { if (const auto f = c.getResult(); f != juce::File()) saveTo (f); });
    };
    dragOut = [this] (const juce::File& f) { return juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, handle_.get()); };

    int order = 1;
    for (auto* c : std::initializer_list<juce::Component*> { &search_, &list_, &play_, &guitar_, &bass_, &roll_, handle_.get(), &save_, &sheet_ })
    {
        if (c == &roll_ && ! model_.hasPianoRoll()) continue;
        addAndMakeVisible (*c);
        c->setExplicitFocusOrder (order++);
    }

    riffFiles::tidy();
    model_.addChangeListener (this);
    setSize (1180, 692);
    filter();
    refresh();
    clock_ = { this, [this] (double now) { const double passed = juce::jlimit (0.0, 0.1, now - lastTick_); lastTick_ = now; advance (passed); } };
}

RiffsView::~RiffsView()
{
    play (false);
    model_.removeChangeListener (this);
    search_.removeKeyListener (this);
    list_.setModel (nullptr);
}

juce::Component& RiffsView::handle() const noexcept { return *handle_; }

//============================================================================== playing
void RiffsView::play (bool on)
{
    if (on == holding_ || (on && part() == nullptr)) return;
    holding_ = on;
    heard_ = false;
    silence_ = 0;
    model_.hold (on);
    play_.setToggleState (on, juce::dontSendNotification);
    play_.setButtonText (on ? "Stop" : "Play");
    if (onPlaying) onPlaying();
}

/** A host may hide the window and keep it. The view itself hides whenever the window shows another one, and that stops
    nothing. */
void RiffsView::letGoIfHidden()
{
    for (const juce::Component* c = getParentComponent(); c != nullptr; c = c->getParentComponent())
        if (! c->isVisible()) { play (false); return; }
}

void RiffsView::advance (double seconds)
{
    const double place = model_.position();
    if (holding_)
    {
        // Somebody else let it go: all notes off, or a host that began anew. Or nobody plays at all.
        if (place >= 0) { heard_ = true; silence_ = 0; }
        else if ((silence_ += seconds) > (heard_ ? 0.3 : 2.0))
        {
            if (! heard_) say ("The host plays nothing now");
            play (false);
        }
    }
    if (part() != staff_.riff()) refresh(); // another guitar plays it on other strings
    staff_.setPlace (place);

    if (place < 0) followed_ = -1;
    else if (const auto bars = staff_.systemAt (place); bars.getY() != followed_)
    {
        // The next bars should be in sight before they come.
        followed_ = bars.getY();
        const auto wanted = bars.getUnion (bars.translated (0, bars.getHeight())).getIntersection (staff_.getLocalBounds());
        const auto seen = sheet_.getViewArea();
        if (wanted.getY() < seen.getY() || wanted.getBottom() > seen.getBottom())
        {
            scrollAt_ = sheet_.getViewPositionY();
            scrollTo_ = juce::jmin (bars.getY(), juce::jmax (0, staff_.getHeight() - sheet_.getMaximumVisibleHeight()));
        }
    }
    if (scrollTo_ >= 0)
    {
        scrollAt_ += (scrollTo_ - scrollAt_) * (1.0 - std::exp (-seconds * 12.0));
        if (std::abs (scrollTo_ - scrollAt_) < 0.6) scrollAt_ = std::exchange (scrollTo_, -1.0);
        sheet_.setViewPosition (0, juce::roundToInt (scrollAt_));
    }

    rollRests_ -= seconds;
    if (messageLeft_ > 0 && (messageLeft_ -= seconds) <= 0) { message_ = {}; repaint (head_); }
}

//============================================================================== the list
juce::String RiffsView::about (const tkt::Riff& r)
{
    const auto dot = text (" · ");
    const auto tempo = juce::String (r.bpm, std::abs (r.bpm - std::round (r.bpm)) < 0.05 ? 0 : 1) + " bpm";
    return tempo + dot + juce::String (r.beatsPerBar) + "/" + juce::String (r.beatUnit) + dot + juce::String (r.bars) + (r.bars == 1 ? " bar" : " bars");
}

juce::String RiffsView::about (int i) const
{
    const auto kind = model_.kind (i);
    return (kind.isNotEmpty() ? kind + text (" · ") : juce::String()) + about (model_.guitar (i)) + (model_.bass (i) != nullptr ? text (" · bass") : juce::String());
}

juce::String RiffsView::getNameForRow (int row)
{
    return juce::isPositiveAndBelow (row, getNumRows()) ? text (model_.guitar (shown_[static_cast<std::size_t> (row)]).name) + ", " + about (shown_[static_cast<std::size_t> (row)]) : juce::String();
}

/** Every word has to be there, in any order: "4/4 bass" or "172". */
void RiffsView::filter()
{
    const auto words = juce::StringArray::fromTokens (search_.getText(), " ", {});
    shown_.clear();
    for (int i = 0; i < model_.count(); ++i)
    {
        const auto all = text (model_.guitar (i).name) + " " + about (i);
        if (std::all_of (words.begin(), words.end(), [&] (const auto& w) { return all.containsIgnoreCase (w); })) shown_.push_back (i);
    }
    list_.updateContent();
    list_.repaint();
    repaint (listArea_);
    refresh();
}

void RiffsView::selectedRowsChanged (int row)
{
    if (quiet_ || ! juce::isPositiveAndBelow (row, getNumRows())) return;
    model_.choose (shown_[static_cast<std::size_t> (row)]);
    refresh();
}

bool RiffsView::searchKey (const KeyPress& key)
{
    if (key == KeyPress (KeyPress::escapeKey))
    {
        if (search_.isEmpty()) return false;
        search_.setText ({}, juce::dontSendNotification);
        filter();
        return true;
    }
    if (key == KeyPress (KeyPress::downKey) || key == KeyPress (KeyPress::returnKey))
    {
        if (shown_.empty()) return true;
        if (list_.getSelectedRow() < 0) list_.selectRow (0);
        if (list_.isShowing()) list_.grabKeyboardFocus();
        return true;
    }
    return false;
}

void RiffsView::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, getNumRows())) return;
    const int i = shown_[static_cast<std::size_t> (row)];
    auto area = juce::Rectangle<int> (w, h).toFloat().reduced (6.0f, 1.0f);
    if (selected)
    {
        g.setColour (colours::line);
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (colours::accent);
        g.fillRoundedRectangle (area.withWidth (3.0f).reduced (0.0f, 6.0f), 1.5f);
        if (list_.hasKeyboardFocus (false)) drawFocusRing (g, area, 6.0f);
    }
    area = area.withTrimmedLeft (14.0f).withTrimmedRight (6.0f).reduced (0.0f, 4.0f);
    write (g, text (model_.guitar (i).name), area.removeFromTop (20.0f), font (15.0f, true), selected ? colours::frost : colours::soft);
    write (g, about (i), area, font (12.0f), selected ? colours::soft : colours::dim);
}

//============================================================================== the riff
const tkt::Riff* RiffsView::part() const
{
    const int i = model_.chosen();
    if (! juce::isPositiveAndBelow (i, model_.count())) return nullptr;
    const auto* bass = bassWanted_ ? model_.bass (i) : nullptr;
    return bass != nullptr ? bass : &model_.guitar (i);
}

void RiffsView::showBass (bool on)
{
    bassWanted_ = on;
    refresh();
}

void RiffsView::refresh()
{
    const int chosen = model_.chosen();
    const auto row = std::find (shown_.begin(), shown_.end(), chosen);
    {
        const juce::ScopedValueSetter<bool> quiet (quiet_, true);
        if (chosen < 0 || row == shown_.end()) list_.deselectAllRows();
        else if (const int r = static_cast<int> (row - shown_.begin()); r != list_.getSelectedRow()) list_.selectRow (r);
    }

    const auto* riff = part();
    const bool hasBass = chosen >= 0 && model_.bass (chosen) != nullptr;
    guitar_.setEnabled (riff != nullptr);
    bass_.setEnabled (hasBass);
    guitar_.setToggleState (riff != nullptr && ! (bassWanted_ && hasBass), juce::dontSendNotification);
    bass_.setToggleState (bassWanted_ && hasBass, juce::dontSendNotification);
    play_.setEnabled (riff != nullptr);
    save_.setEnabled (riff != nullptr);
    roll_.setEnabled (riff != nullptr);
    handle_->setEnabled (riff != nullptr);
    if (riff == nullptr) play (false);

    if (riff != staff_.riff())
    {
        staff_.show (riff);
        fitStaff();
        sheet_.setViewPosition (0, 0);
        scrollTo_ = -1;
        followed_ = -1;
        repaint (head_);
        repaint (sheetArea_);
    }
    staff_.setVisible (riff != nullptr);
}

void RiffsView::fitStaff()
{
    const int w = sheet_.getWidth(), h = sheet_.getHeight();
    staff_.fit (w, h);
    if (staff_.getHeight() > h) staff_.fit (w - sheet_.getScrollBarThickness() - 2, h);
}

//============================================================================== out of the window
bool RiffsView::saveTo (const juce::File& f)
{
    const auto* riff = part();
    const bool ok = riff != nullptr && riffFiles::save (*riff, f);
    say (ok ? f.getFileName() + " is saved" : juce::String ("The file cannot be written there"));
    return ok;
}

void RiffsView::toPianoRoll()
{
    const auto* riff = part();
    if (riff == nullptr || ! model_.hasPianoRoll() || rollRests_ > 0) return;
    rollRests_ = 1;
    const auto where = "In the piano roll of this pattern. " + (riff->type == "bass" ? juce::String ("For these notes, choose a bass on the Play tab")
                                                                                     : "It was written at " + juce::String (juce::roundToInt (riff->bpm)) + " bpm");
    const SafePointer<RiffsView> self (this);
    model_.toPianoRoll (*riff);
    if (self != nullptr) say (where); // the host may do anything meanwhile, also close the window
}

bool RiffsView::startDrag()
{
    const auto* riff = part();
    if (riff == nullptr) return false;
    const auto file = riffFiles::forDragging (*riff);
    if (file == juce::File()) { say ("The MIDI file cannot be written"); return false; }
    if (riff->type == "bass") say ("The bass line goes out as plain notes, for any bass: notes that come into this plugin play its guitars");
    return dragOut (file);
}

void RiffsView::say (const juce::String& s)
{
    message_ = s;
    messageLeft_ = 5;
    repaint (head_);
    juce::AccessibilityHandler::postAnnouncement (s, juce::AccessibilityHandler::AnnouncementPriority::medium);
}

//============================================================================== the picture
void RiffsView::resized()
{
    auto area = getLocalBounds().reduced (24, 20);
    listArea_ = area.removeFromLeft (276);
    area.removeFromLeft (18);
    auto left = listArea_.reduced (10);
    search_.setBounds (left.removeFromTop (32));
    left.removeFromTop (26);
    list_.setBounds (left.expanded (6, 0).withTrimmedBottom (-4));

    head_ = area.removeFromTop (58);
    auto buttons = head_.withHeight (28);
    const auto place = [&] (juce::Component& c, int w, int space) { c.setBounds (buttons.removeFromRight (w)); buttons.removeFromRight (space); };
    place (save_, save_.idealWidth(), 8);
    place (*handle_, Handle::idealWidth(), roll_.isVisible() ? 8 : 22);
    if (roll_.isVisible()) place (roll_, roll_.idealWidth(), 18);
    place (bass_, bass_.idealWidth(), 8);
    place (guitar_, guitar_.idealWidth(), 22);
    place (play_, 64, 16);
    area.removeFromTop (10);
    sheetArea_ = area;
    sheet_.setBounds (area.reduced (8, 6));
    fitStaff();
}

void RiffsView::paint (juce::Graphics& g)
{
    g.fillAll (colours::night);
    for (const auto& r : { listArea_, sheetArea_ })
    {
        g.setColour (colours::dusk);
        g.fillRoundedRectangle (r.toFloat(), 8.0f);
        g.setColour (colours::line);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
    }
    g.setColour (juce::Colour (0xff0b111f));
    g.fillRoundedRectangle (search_.getBounds().toFloat(), 6.0f);
    g.setColour (search_.hasKeyboardFocus (false) ? colours::frost : colours::line);
    g.drawRoundedRectangle (search_.getBounds().toFloat().reduced (0.5f), 6.0f, 1.2f);
    const auto all = juce::String (model_.count()), some = juce::String (getNumRows());
    write (g, (all == some ? all : some + " of " + all) + (model_.count() == 1 ? " riff" : " riffs"), { static_cast<float> (search_.getX() + 8), static_cast<float> (search_.getBottom() + 5), 200.0f, 16.0f }, font (12.0f), colours::dim);

    const auto* riff = part();
    auto head = head_.toFloat();
    if (riff == nullptr)
    {
        write (g, "Choose a riff at the left", sheetArea_.toFloat(), font (18.0f, true), colours::faint, juce::Justification::centred);
        return;
    }
    auto top = head.removeFromTop (28.0f).withRight (static_cast<float> (play_.getX()) - 14.0f);
    const auto name = text (riff->name);
    const float w = juce::jmin (top.getWidth(), juce::GlyphArrangement::getStringWidth (font (22.0f, true), name) + 4.0f);
    write (g, name, top.removeFromLeft (w), font (22.0f, true), colours::frost);
    write (g, about (*riff), top.withTrimmedLeft (14.0f).translated (0.0f, 2.5f), font (13.0f), colours::dim);

    const juce::String home (tkt::Engine::kRiffHome), last (tkt::Engine::kRiffKeys - 1);
    write (g, message_.isNotEmpty() ? message_ + "." : "Hold MIDI note " + home + " to play it as written, or any note from 0 to " + last + " to play it lower or higher. It follows the song's tempo.",
           head.withTrimmedTop (6.0f).withHeight (18.0f), font (13.0f, message_.isNotEmpty()), message_.isNotEmpty() ? colours::frost : colours::soft);
}

void RiffsView::paintOverChildren (juce::Graphics& g)
{
    if (sheet_.hasKeyboardFocus (false)) drawFocusRing (g, sheetArea_.toFloat(), 8.0f);
}

} // namespace ui
