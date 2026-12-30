#pragma once
#include <ControllerModel.h>
#include <array>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>
#include <tkt/Handover.h>

/** Which controller moves which parameter: what the window shows, what the project keeps, and what the audio thread
    goes by. The audio thread writes the parameters at once, so that a knob is heard in the block in which it turns;
    the host, the window and the saved state hear of it a moment later, from publish(). */
class Controllers final : public ControllerModel,
                          private juce::Timer
{
public:
    Controllers (juce::AudioProcessor&, juce::AudioProcessorValueTreeState&, bool available);
    ~Controllers() override { stopTimer(); }

    bool available() const override { return available_; }
    std::vector<tkt::ControllerTie> ties() const override;
    bool tie (const tkt::ControllerTie&) override;
    void untie (const juce::String& parameterID) override;
    void learn (const juce::String& parameterID) override;
    void stopLearning() override { learn ({}); }
    juce::String learning() const override;
    juce::String text (const juce::String& name) const override;
    juce::String setText (const juce::String&) override;

    // Audio thread.
    /** Moves what is tied to it. `value` is 0 to 127. False if nothing is, and nobody waits for a controller to learn. */
    bool moved (int controller, int value) noexcept;
    bool isTied (int controller) const noexcept
    {
        return table_ != nullptr && controller >= 0 && controller <= tkt::kLastController
            && table_->first[static_cast<std::size_t> (controller)] != table_->first[static_cast<std::size_t> (controller) + 1];
    }

    /** Any thread but that one: tells everyone else what has moved. */
    void publish();

    void save (juce::ValueTree&) const;
    /** What is not there, or cannot be read, is no tie. */
    void load (const juce::ValueTree&);

private:
    struct Move { std::size_t index; float from, to; }; // which parameter, and what the ends give, 0 to 1
    struct Table
    {
        std::vector<Move> moves;                        // by controller
        std::array<std::uint16_t, tkt::kLastController + 2> first {}; // where each controller's begin
    };

    juce::RangedAudioParameter* find (const std::string& id) const { return parameters_.getParameter (juce::String (id)); }
    void use (std::vector<tkt::ControllerTie>);
    void timerCallback() override;

    juce::AudioProcessor& processor_;
    juce::AudioProcessorValueTreeState& parameters_;
    const bool available_;

    mutable std::mutex lock_;
    std::vector<tkt::ControllerTie> ties_;
    juce::String learning_;
    tkt::Handover<Table> tables_;

    std::atomic<bool> listening_ { false };             // the next controller that moves is wanted
    std::atomic<int> caught_ { -1 };                    // and this was it
    std::vector<std::atomic<bool>> touched_;            // by the parameter's index: moved, and nobody told yet

    // Audio thread only.
    Table* table_ = nullptr;
    std::array<int, tkt::kLastController + 1> last_;    // where each controller was, or -1

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Controllers)
};
