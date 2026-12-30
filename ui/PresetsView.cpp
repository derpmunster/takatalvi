#include "PresetsView.h"
#include "PresetBar.h"
#include <algorithm>

namespace ui {

PresetsView::PresetsView (PresetModel& m) : model_ (m)
{
    setOpaque (true);
    setTitle ("Presets");

    list_.setTitle ("Presets");
    list_.setModel (this);
    list_.setRowHeight (46);
    for (const int id : { juce::ListBox::backgroundColourId, juce::ListBox::outlineColourId }) list_.setColour (id, juce::Colours::transparentBlack);
    list_.getViewport()->setScrollBarThickness (10);
    list_.getViewport()->getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, colours::edge);

    name_.setTitle ("Name of your own preset");
    name_.setFont (font (14.0f));
    name_.setTextToShowWhenEmpty ("Name", colours::faint);
    name_.setIndents (10, 0);
    name_.setJustification (juce::Justification::centredLeft);
    name_.setInputRestrictions (60);
    name_.setColour (juce::TextEditor::textColourId, colours::frost);
    name_.setColour (juce::TextEditor::highlightColourId, colours::edge);
    name_.setColour (juce::TextEditor::highlightedTextColourId, colours::frost);
    for (const int id : { juce::TextEditor::backgroundColourId, juce::TextEditor::outlineColourId, juce::TextEditor::focusedOutlineColourId }) name_.setColour (id, juce::Colours::transparentBlack);
    name_.setColour (juce::CaretComponent::caretColourId, colours::frost);
    name_.onTextChange = [this] { if (warned_.isNotEmpty()) { warned_ = {}; say ({}); refresh(); } };
    name_.onReturnKey = [this] { save(); };
    name_.onEscapeKey = [this] { close(); };

    save_.setTitle ("Save as your own preset");
    save_.onClick = [this] { save(); };
    back_.setDescription ("To the sound before the last choice, and there again");
    back_.onClick = [this] { goBack(); };
    folder_.onClick = [this]
    {
        const auto folder = model_.folder();
        if (folder.createDirectory()) folder.revealToUser();
        else say (folder.getFullPathName() + " cannot be made.");
    };

    int order = 100; // after the groups
    for (auto* c : std::initializer_list<juce::Component*> { &list_, &name_, &save_, &back_, &folder_ })
    {
        addAndMakeVisible (*c);
        c->setExplicitFocusOrder (order++);
    }
    model_.addChangeListener (this);
    refresh();
}

PresetsView::~PresetsView()
{
    model_.removeChangeListener (this);
    list_.setModel (nullptr);
}

juce::StringArray PresetsView::groups() const
{
    juce::StringArray all;
    for (int i = 0; i < model_.count(); ++i) all.addIfNotAlreadyThere (model_.entry (i).group);
    return all;
}

TextButton* PresetsView::groupButton (const juce::String& group) const
{
    for (const auto& [name, button] : buttons_) if (name == group) return button.get();
    return nullptr;
}

void PresetsView::showGroup (const juce::String& group)
{
    group_ = group;
    refresh();
}

void PresetsView::refresh()
{
    // One button for each group that there is.
    auto wanted = groups();
    if (group_.isNotEmpty() && ! wanted.contains (group_)) group_ = {};
    wanted.insert (0, {});
    juce::StringArray had;
    for (const auto& b : buttons_) had.add (b.first);
    if (wanted != had)
    {
        buttons_.clear();
        for (const auto& group : wanted)
        {
            auto b = std::make_unique<TextButton> (juce::String(), TextButton::Kind::Pill);
            b->onClick = [safe = juce::Component::SafePointer<PresetsView> (this), group] { if (safe != nullptr) safe->showGroup (group); };
            b->setExplicitFocusOrder (static_cast<int> (buttons_.size()) + 1);
            addAndMakeVisible (*b);
            buttons_.emplace_back (group, std::move (b));
        }
        resized();
    }

    shown_.clear();
    for (int i = 0; i < model_.count(); ++i)
        if (group_.isEmpty() || model_.entry (i).group == group_) shown_.push_back (i);
    for (auto& [group, b] : buttons_)
    {
        int n = 0;
        for (int i = 0; i < model_.count(); ++i) n += group.isEmpty() || model_.entry (i).group == group;
        const auto title = group.isEmpty() ? juce::String ("All") : groupTitle (group);
        b->setButtonText (title + "  " + juce::String (n));
        b->setTitle (title + ", " + juce::String (n));
        b->setToggleState (group == group_, juce::dontSendNotification);
    }

    const juce::ScopedValueSetter<bool> scope (quiet_, true);
    list_.updateContent();
    const auto it = std::find (shown_.begin(), shown_.end(), model_.chosen());
    if (it != shown_.end()) list_.selectRow (static_cast<int> (it - shown_.begin()));
    else                    list_.deselectAllRows();
    list_.repaint();

    back_.setEnabled (model_.canGoBack());
    save_.setButtonText (warned_.isEmpty() ? "Save" : "Replace");
    repaint();
}

void PresetsView::visibilityChanged()
{
    if (! isVisible()) return;
    warned_ = {};
    message_ = {};
    model_.refresh();
    refresh();
}

void PresetsView::selectedRowsChanged (int row)
{
    if (quiet_ || ! juce::isPositiveAndBelow (row, getNumRows())) return;
    model_.choose (shown_[static_cast<std::size_t> (row)]);
    say ({});
    refresh();
}

void PresetsView::goBack()
{
    if (! model_.canGoBack()) return;
    model_.goBack();
    say ({});
    refresh();
}

void PresetsView::save()
{
    const auto name = name_.getText().trim();
    if (name.isNotEmpty() && warned_ != name && model_.exists (name))
    {
        warned_ = name;
        say ("You already have one called " + name + ".");
        refresh();
        return;
    }
    warned_ = {};
    const auto wrong = model_.save (name, {});
    say (wrong.isNotEmpty() ? wrong : "Saved.");
    if (wrong.isEmpty())
    {
        if (group_.isNotEmpty()) group_ = "own";
        name_.setText ({}, juce::dontSendNotification);
    }
    refresh();
}

void PresetsView::say (const juce::String& s)
{
    if (std::exchange (message_, s) == s) return;
    if (s.isNotEmpty()) juce::AccessibilityHandler::postAnnouncement (s, juce::AccessibilityHandler::AnnouncementPriority::medium);
    repaint (strip());
}

juce::String PresetsView::getNameForRow (int row)
{
    if (! juce::isPositiveAndBelow (row, getNumRows())) return {};
    const auto& e = model_.entry (shown_[static_cast<std::size_t> (row)]);
    return e.name + ", " + groupTitle (e.group) + (e.use.isNotEmpty() ? ". " + e.use : juce::String());
}

//============================================================================== the picture
void PresetsView::resized()
{
    auto area = getLocalBounds().withTrimmedBottom (strip().getHeight()).reduced (24, 20);
    auto left = area.removeFromLeft (196);
    for (auto& [group, b] : buttons_)
    {
        b->setBounds (left.removeFromTop (36));
        left.removeFromTop (8);
    }
    area.removeFromLeft (20);
    listArea_ = area;
    list_.setBounds (area.reduced (4, 6));

    auto row = strip().reduced (24, 20);
    folder_.setBounds (row.removeFromRight (folder_.idealWidth()));
    row.removeFromRight (8);
    back_.setBounds (row.removeFromRight (back_.idealWidth()));
    row.removeFromLeft (196 + 20 - 14);
    name_.setBounds (row.removeFromLeft (260));
    row.removeFromLeft (8);
    save_.setBounds (row.removeFromLeft (84));
}

void PresetsView::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, getNumRows())) return;
    const auto& e = model_.entry (shown_[static_cast<std::size_t> (row)]);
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
    if (group_.isEmpty()) write (g, groupTitle (e.group), area, font (12.0f), colours::faint, juce::Justification::centredRight);
    area.removeFromRight (120.0f);
    const auto name = font (15.0f, true);
    write (g, e.name, e.use.isEmpty() ? area : area.removeFromTop (20.0f), name, selected ? colours::frost : colours::soft);
    if (e.use.isNotEmpty()) write (g, e.use, area, font (12.0f), selected ? colours::soft : colours::dim);
}

void PresetsView::paint (juce::Graphics& g)
{
    g.fillAll (colours::night);
    g.setColour (colours::dusk);
    g.fillRoundedRectangle (listArea_.toFloat(), 8.0f);
    g.setColour (colours::line);
    g.drawRoundedRectangle (listArea_.toFloat().reduced (0.5f), 8.0f, 1.0f);

    const auto s = strip().toFloat();
    g.setColour (colours::dusk);
    g.fillRect (s);
    g.setColour (colours::line);
    g.fillRect (s.withHeight (1.0f));
    write (g, "Save what plays now", s.reduced (24.0f, 0.0f).withWidth (190.0f), font (13.0f, true), colours::soft);
    const auto field = name_.getBounds().toFloat();
    g.setColour (colours::night);
    g.fillRoundedRectangle (field, 6.0f);
    g.setColour (name_.hasKeyboardFocus (true) ? colours::edge : colours::line);
    g.drawRoundedRectangle (field.reduced (0.5f), 6.0f, 1.2f);
    write (g, message_, s.withLeft (static_cast<float> (save_.getRight()) + 14.0f).withRight (static_cast<float> (back_.getX()) - 14.0f), font (13.0f), colours::soft);
}

} // namespace ui
