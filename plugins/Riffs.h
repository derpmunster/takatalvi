#pragma once
#include "EngineKeeper.h"
#include "WindowHands.h"
#include <Parts.h>
#include <atomic>
#include <functional>
#include <optional>
#include <vector>

/** The riffs that come with the plugin, and the one that the riff keys play. The choice is saved with the project,
    but it is no parameter: a riff is a piece of text, and to change it is work for a thread that may wait.

    Not for the audio thread, except place(). Sends a change message when another riff is chosen. */
class Riffs final : public ui::RiffModel,
                    private juce::Timer
{
public:
    struct Entry
    {
        juce::String id;                 ///< saved in projects: the file's name, and before it the folder if that is not content/riffs
        juce::String kind;               ///< "pattern", "chords", "lick", "solo", or nothing for a whole riff
        tkt::Riff guitar;
        std::optional<tkt::Riff> bass;
    };
    /** The riffs, the patterns, the chords, the licks and the solos of content/, each by name. */
    static const std::vector<Entry>& all();

    Riffs (EngineKeeper& e, juce::AudioProcessor& p, WindowHands& h, bool available) : engine_ (e), processor_ (p), hands_ (h), available_ (available) {}
    ~Riffs() override { stopTimer(); }

    /** False in the effect. */
    bool available() const noexcept { return available_; }
    /** The place in all(), or -1 for none. */
    int chosen() const noexcept override { return chosen_; }
    void choose (int) override;
    int count() const override { return available_ ? static_cast<int> (all().size()) : 0; }
    const tkt::Riff& guitar (int i) const override; ///< as the chosen guitar plays it: for six strings it is another riff
    juce::String kind (int i) const override { return all()[static_cast<std::size_t> (i)].kind; }
    const tkt::Riff* bass (int i) const override { const auto& b = all()[static_cast<std::size_t> (i)].bass; return b ? &*b : nullptr; }
    /** If the audio thread has not come for so long that there is no room for the key, it is pressed or let go as soon as
        there is. So nothing can hang. */
    void hold (bool down) override;

    /** How far the riff is that a key holds, in beats of its metre, or negative. Any thread. */
    double position() const noexcept override { return position_; }
    /** What puts a riff into the host's piano roll, where there is a way. Set it before there is a window. */
    std::function<void (const tkt::Riff&)> pianoRoll;
    bool hasPianoRoll() const override { return available_ && pianoRoll != nullptr; }
    void toPianoRoll (const tkt::Riff& r) override { if (hasPianoRoll()) pianoRoll (r); }

    /** From the audio thread. */
    void place (double beats) noexcept { position_.store (beats, std::memory_order_relaxed); }

    void save (juce::ValueTree&) const;
    /** What is not there, or is no riff of this version, is no riff. */
    void load (const juce::ValueTree&);

private:
    void play (int);
    void tellHands();
    void timerCallback() override { tellHands(); }

    EngineKeeper& engine_;
    juce::AudioProcessor& processor_;
    WindowHands& hands_;
    const bool available_;
    mutable juce::RangedAudioParameter* six_ = nullptr; ///< which guitar plays
    bool wanted_ = false, told_ = false; ///< the key in the window, and what the hands know of it
    std::atomic<int> chosen_ { -1 };
    std::atomic<double> position_ { -1.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Riffs)
};
