#pragma once
#include "Controls.h"
#include "Parts.h"
#include <memory>
#include <vector>

namespace ui {

/** Everything of the sound that is not on a pedal, in groups in the order of the signal: choices as rows of names and
    the rest as knobs. What a plugin has no parameter for is not there. Names, ranges and units are the parameters' own.

    A knob that does nothing now, because of a choice beside it, looks dim. */
class MixView final : public juce::Component,
                      public juce::FileDragAndDropTarget,
                      private juce::ChangeListener
{
public:
    explicit MixView (juce::AudioProcessor&, const Parts& = {});
    ~MixView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // A recording of a cabinet may be dropped anywhere on the view.
    bool isInterestedInFileDrag (const juce::StringArray& files) override { return cabinetBox_ != nullptr && ! files.isEmpty(); }
    void fileDragEnter (const juce::StringArray&, int, int) override { setTarget (true); }
    void fileDragExit (const juce::StringArray&) override { setTarget (false); }
    void filesDropped (const juce::StringArray&, int, int) override;

    /** Loads it and chooses it. False if something is wrong with the file, and then cabinetText() says what. */
    bool loadCabinet (const juce::File&);
    void removeCabinet();
    juce::String cabinetText() const; ///< the line about the user's own cabinet

    /** All ties of the controllers, as a text file. False if that went wrong, and then controllersText() says how. */
    bool loadControllers (const juce::File&);
    bool saveControllers (const juce::File&);
    juce::String controllersText() const;

    /** nullptr if there is none on the view. */
    Knob* knob (juce::StringRef id) const;
    Choice* choice (juce::StringRef id) const;
    /** For the tests: the panels, which hold their controls. */
    int numGroups() const noexcept { return static_cast<int> (groups_.size()); }
    juce::Rectangle<int> groupBounds (int i) const { return groups_[static_cast<std::size_t> (i)].area; }
    juce::String groupName (int i) const { return groups_[static_cast<std::size_t> (i)].name; }

private:
    class FileBox;
    struct Group
    {
        juce::String name;
        std::vector<std::unique_ptr<Choice>> choices;
        std::vector<std::unique_ptr<Knob>> knobs;
        FileBox* box = nullptr;
        int row = 0;
        juce::Rectangle<int> area {};
        int cell() const;       ///< of a knob, at the least
        int idealWidth() const;
    };

    void add (int row, const juce::String& name, std::initializer_list<const char*> ids, FileBox* = nullptr);
    void layOut (Group&, juce::Rectangle<int>);
    void changeListenerCallback (juce::ChangeBroadcaster* who) override { if (who == presets_) changeMacros(); refresh(); }
    void changeMacros();
    void refresh();                    ///< what is dim, and the words in the boxes
    void setTarget (bool);
    void chooseFile (bool save, const juce::String& title, const juce::String& pattern, std::function<void (const juce::File&)>);
    juce::String waitingFor() const;

    juce::AudioProcessor& processor_;
    CabinetModel* const cabinet_;
    ControllerModel* const controllers_;
    PresetModel* presets_ = nullptr;   ///< where the macros are here, because there is no Play view
    std::vector<Group> groups_;
    std::unique_ptr<FileBox> cabinetBox_, controllersBox_;
    std::vector<std::unique_ptr<juce::ParameterAttachment>> watches_;
    std::unique_ptr<juce::FileChooser> chooser_;
    juce::String cabinetTrouble_, controllersTrouble_;
    bool target_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixView)
};

} // namespace ui
