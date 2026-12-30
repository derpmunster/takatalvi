#pragma once
#include "EngineKeeper.h"
#include <atomic>
#include <optional>
#include <vector>

/** The riffs that come with the plugin, and the one that the riff keys play. The choice is saved with the project,
    but it is no parameter: a riff is a piece of text, and to change it is work for a thread that may wait.

    Not for the audio thread, except place(). Sends a change message when another riff is chosen. */
class Riffs final : public juce::ChangeBroadcaster
{
public:
    struct Entry
    {
        juce::String id;                 ///< the file's name, saved in projects
        tkt::Riff guitar;
        std::optional<tkt::Riff> bass;   ///< the file of the same name in content/bass
    };
    /** By name, as they are in content/riffs. */
    static const std::vector<Entry>& all();

    Riffs (EngineKeeper& e, juce::AudioProcessor& p, bool available) : engine_ (e), processor_ (p), available_ (available) {}

    /** False in the effect. */
    bool available() const noexcept { return available_; }
    /** The place in all(), or -1 for none. */
    int chosen() const noexcept { return chosen_; }
    void choose (int);

    /** How far the riff is that a key holds, in beats of its metre, or negative. Any thread. */
    double position() const noexcept { return position_; }
    /** From the audio thread. */
    void place (double beats) noexcept { position_.store (beats, std::memory_order_relaxed); }

    void save (juce::ValueTree&) const;
    /** What is not there, or is no riff of this version, is no riff. */
    void load (const juce::ValueTree&);

private:
    void play (int);

    EngineKeeper& engine_;
    juce::AudioProcessor& processor_;
    const bool available_;
    std::atomic<int> chosen_ { -1 };
    std::atomic<double> position_ { -1.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Riffs)
};
