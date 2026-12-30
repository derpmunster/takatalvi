#pragma once
#include "Controls.h"
#include "Parts.h"
#include "TabStaff.h"
#include <functional>
#include <memory>
#include <vector>

namespace ui {

/** The riffs that come with the plugin: a list to choose from, the chosen one as tab, a button that plays it, and the
    way out as MIDI. What plays it here is the same as the riff key: it starts on its first beat and goes round until
    it is let go. */
class RiffsView final : public juce::Component,
                        private juce::ListBoxModel,
                        private juce::ChangeListener,
                        private juce::KeyListener
{
public:
    explicit RiffsView (RiffModel&);
    ~RiffsView() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void focusOfChildComponentChanged (FocusChangeType) override { repaint(); }

    /** Holds the riff, or lets it go. It goes on while the window shows another view. It is let go when the window is
        hidden or closed, and when somebody else has stopped the sound, or nobody plays it. */
    void play (bool);
    bool isPlaying() const noexcept { return holding_; }
    /** After each start and stop. */
    std::function<void()> onPlaying;
    /** The guitar's part, or the bass's if the riff has one. */
    void showBass (bool);
    /** Moves everything on by this much time. The screen's own clock calls it, and a test may. */
    void advance (double seconds);

    /** What a key does in the search field before it writes anything: Down and Return go on to the list, and Escape
        empties it. */
    bool searchKey (const juce::KeyPress&);

    /** Writes the part that is shown. */
    bool saveTo (const juce::File&);
    /** Puts the part that is shown into the host's piano roll, where there is a way. The second half of a double click
        does nothing, or every note would be there twice. */
    void toPianoRoll();
    /** Starts to drag the part that is shown out of the window. False if there is none, or if it cannot be written. */
    bool startDrag();
    /** What takes the file from there: the system's own dragging, or a test. */
    std::function<bool (const juce::File&)> dragOut;

    // For the tests.
    juce::TextEditor& search() noexcept { return search_; }
    juce::ListBox& list() noexcept { return list_; }
    TabStaff& staff() noexcept { return staff_; }
    juce::Viewport& sheet() noexcept { return sheet_; }
    const std::vector<int>& shown() const noexcept { return shown_; } ///< places in the model, row by row
    juce::Component& handle() const noexcept;
    TextButton& playButton() noexcept { return play_; }
    TextButton& guitarButton() noexcept { return guitar_; }
    TextButton& bassButton() noexcept { return bass_; }
    TextButton& saveButton() noexcept { return save_; }
    TextButton& rollButton() noexcept { return roll_; } ///< visible where the host has a way
    juce::String message() const { return message_; }

private:
    class Handle;
    /** Tells when anything that the view lies in is hidden. */
    struct Watch final : juce::ComponentMovementWatcher
    {
        explicit Watch (RiffsView& v) : ComponentMovementWatcher (&v), view (v) {}
        void componentMovedOrResized (bool, bool) override {}
        void componentPeerChanged() override {}
        void componentVisibilityChanged() override {}
        void componentVisibilityChanged (juce::Component&) override { view.letGoIfHidden(); }
        using ComponentMovementWatcher::componentMovedOrResized;
        RiffsView& view;
    };

    // juce::ListBoxModel
    int getNumRows() override { return static_cast<int> (shown_.size()); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    juce::String getNameForRow (int row) override;
    void selectedRowsChanged (int row) override;
    void returnKeyPressed (int) override { play (! holding_); }
    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { play (true); }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    bool keyPressed (const juce::KeyPress& key, juce::Component*) override { return searchKey (key); }
    using juce::Component::keyPressed;

    void filter();
    void refresh();                                    ///< from the model
    void fitStaff();
    void letGoIfHidden();
    const tkt::Riff* part() const;                     ///< that is shown, or nothing
    void say (const juce::String&);
    juce::String about (int index) const;              ///< "solo · 108 bpm · 4/4 · 8 bars · bass"
    static juce::String about (const tkt::Riff&);

    RiffModel& model_;
    std::vector<int> shown_;
    juce::TextEditor search_;
    juce::ListBox list_;
    juce::Viewport sheet_;
    TabStaff staff_;
    TextButton play_ { "Play", TextButton::Kind::Pill }, guitar_ { "Guitar", TextButton::Kind::Pill }, bass_ { "Bass", TextButton::Kind::Pill }, roll_ { "To piano roll", TextButton::Kind::Pill }, save_;
    std::unique_ptr<Handle> handle_;
    std::unique_ptr<juce::FileChooser> chooser_;
    juce::Rectangle<int> listArea_, sheetArea_, head_;
    bool quiet_ = false, bassWanted_ = false;

    bool holding_ = false, heard_ = false;
    double silence_ = 0;                               ///< seconds since a riff that is held was last heard
    int followed_ = -1;                                ///< the top of the bars that the view went to last
    double scrollTo_ = -1, scrollAt_ = 0;
    juce::String message_;
    double messageLeft_ = 0, lastTick_ = 0;
    double rollRests_ = 0;                             ///< seconds until the piano roll takes a riff again
    Watch watch_ { *this };
    juce::VBlankAttachment clock_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RiffsView)
};

} // namespace ui
