#pragma once
#include "Boards.h"
#include <Parts.h>
#include <tkt/Handover.h>
#include <tkt/PresetText.h>
#include <functional>
#include <mutex>
#include <optional>
#include <vector>

/** The presets that come with the plugin and the user's own, and what the eight macros of the one that is chosen do.

    A preset sets everything that makes the sound: parameters, both boards and the macros. What belongs to the player
    stays: the input's level, the strum mode, the riff, the controllers and the own cabinet. The project keeps the sound
    itself, so it opens the same when a preset has been changed or is gone; the preset's name is only shown.

    The window's thread, except where it says otherwise. Sends a change message when another one is chosen, or when the
    list is another. */
class Presets final : public ui::PresetModel
{
public:
    Presets (juce::AudioProcessor&, juce::AudioProcessorValueTreeState&, Boards&, bool isInstrument);

    int count() const override { return static_cast<int> (entries_.size()); }
    const Entry& entry (int i) const override { return entries_[static_cast<std::size_t> (i)].shown; }
    int chosen() const override;
    juce::String chosenName() const override;
    bool choose (int) override;
    bool canGoBack() const override { return before_.has_value(); }
    void goBack() override;
    tkt::Macros macros() const override;
    bool exists (const juce::String& name) const override;
    juce::String save (const juce::String& name, const juce::String& use) override;
    juce::File folder() const override { return folder_; }
    void refresh() override;

    /** For the tests, which must not touch anyone's documents. */
    void setFolder (const juce::File& f) { folder_ = f; }
    /** What is set now, as a preset. */
    tkt::Preset now() const;

    /** A plugin that is new. */
    void begin();
    // Any thread but the audio thread.
    void save (juce::ValueTree&) const;
    /** After the parameters. What is not there is what a new plugin has. */
    void load (const juce::ValueTree&);

    // Audio thread.
    /** Before the parameters are passed on: takes new macros and looks where they stand. */
    void follow() noexcept;
    /** What the macros add, by ParamId and as in tkt::pedalParams(). 0 while they rest. */
    const std::vector<float>& toParams() const noexcept { return params_; }
    const std::vector<float>& toPedals() const noexcept { return pedals_; }

private:
    struct Own { Entry shown; juce::String id; tkt::Preset preset; };
    struct Table { tkt::MacroTable adds; };
    struct State { tkt::Preset preset; juce::String id, name; };

    static const std::vector<Own>& factory (bool instrument);
    juce::RangedAudioParameter* find (std::string_view id) const { return parameters_.getParameter (juce::String (id.data(), id.size())); }
    void apply (const tkt::Preset&);
    void use (const tkt::Macros&, const juce::String& id, const juce::String& name);
    void changed();

    juce::AudioProcessor& processor_;
    juce::AudioProcessorValueTreeState& parameters_;
    Boards& boards_;
    const bool isInstrument_;
    juce::File folder_;
    std::vector<Own> entries_;          // the plugin's own first
    std::optional<State> before_;       // what the last choice has replaced

    mutable std::mutex lock_;
    tkt::Macros macros_;
    juce::String id_, name_;            // of the preset that was chosen last, whatever has been turned since
    tkt::Handover<Table> tables_;

    // Audio thread only.
    Table* table_ = nullptr;
    std::array<std::atomic<float>*, tkt::kNumMacros> places_ {};
    tkt::MacroTable::Places last_ {};
    std::vector<float> params_, pedals_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Presets)
};
