#pragma once
#include "Controls.h"
#include "Parts.h"
#include <memory>
#include <vector>

namespace ui {

/** The list of the presets, over whatever view is open. A click or an arrow key chooses, so that it is heard at once;
    a double click or Return also closes the list. Below it, what is set now can be saved as one of the user's own. */
class PresetsView final : public juce::Component,
                          private juce::ListBoxModel,
                          private juce::ChangeListener
{
public:
    explicit PresetsView (PresetModel&);
    ~PresetsView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    std::function<void()> onClose;
    /** "" for all. */
    void showGroup (const juce::String&);
    /** Under the name in the field. The first time it only warns if there is one already. */
    void save();
    void goBack();

    // For the tests.
    juce::ListBox& list() noexcept { return list_; }
    const std::vector<int>& shown() const noexcept { return shown_; } ///< places in the model, row by row
    juce::StringArray groups() const;
    TextButton* groupButton (const juce::String& group) const;
    juce::TextEditor& nameField() noexcept { return name_; }
    TextButton& saveButton() noexcept { return save_; }
    TextButton& backButton() noexcept { return back_; }
    TextButton& folderButton() noexcept { return folder_; }
    juce::String message() const { return message_; }

private:
    int getNumRows() override { return static_cast<int> (shown_.size()); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    juce::String getNameForRow (int row) override;
    void selectedRowsChanged (int row) override;
    void returnKeyPressed (int) override { close(); }
    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { close(); }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

    void refresh();                 ///< from the model
    void close() { if (onClose != nullptr) onClose(); }
    void say (const juce::String&);
    juce::Rectangle<int> strip() const { return getLocalBounds().removeFromBottom (76); }

    PresetModel& model_;
    juce::String group_;
    std::vector<std::pair<juce::String, std::unique_ptr<TextButton>>> buttons_; ///< by group, all of them first
    std::vector<int> shown_;
    juce::ListBox list_;
    juce::TextEditor name_;
    TextButton save_ { "Save", TextButton::Kind::Pill }, back_ { "Back to before", TextButton::Kind::Pill }, folder_ { "Show my presets", TextButton::Kind::Pill };
    juce::Rectangle<int> listArea_;
    juce::String message_, warned_; ///< the name that would be replaced
    bool quiet_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetsView)
};

} // namespace ui
