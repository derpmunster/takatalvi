#pragma once
#include "BoardEdit.h"
#include "BoardModel.h"
#include <vector>

namespace ui {

/** Boards that nobody plays: the orders and the parameters are kept here and go nowhere. For the tests of the
    window, and for a build whose processor has no boards of its own yet. */
class MemoryBoards final : public BoardModel
{
public:
    explicit MemoryBoards (bool hasBass) : hasBass_ (hasBass), state_ (processor_, nullptr, "memory", layout()) {}

    bool hasBoard (tkt::BoardKind k) const override { return k == tkt::BoardKind::Guitar || hasBass_; }
    tkt::BoardOrder order (tkt::BoardKind k) const override { return now_[at (k)]; }

    bool setOrder (tkt::BoardKind k, const tkt::BoardOrder& o) override
    {
        if (! hasBoard (k) || o.count < 0 || o.count > tkt::kMaxOnBoard || o.beforeAmp < 0 || o.beforeAmp > o.count)
            return false;
        for (int i = 0; i < o.count; ++i)
            for (int j = 0; j < i; ++j)
                if (o.pedals[static_cast<std::size_t> (i)] == o.pedals[static_cast<std::size_t> (j)]) return false;
        auto next = now_;
        next[at (k)] = o;
        for (int i = 0; i < o.count; ++i)
            next[1 - at (k)] = taken (next[1 - at (k)], o.pedals[static_cast<std::size_t> (i)]);
        ++commits;
        undo_.push_back (now_);
        redo_.clear();
        now_ = next;
        sendChangeMessage();
        return true;
    }

    bool canUndo() const override { return ! undo_.empty(); }
    bool canRedo() const override { return ! redo_.empty(); }
    void undo() override { step (undo_, redo_); }
    void redo() override { step (redo_, undo_); }
    juce::AudioProcessorValueTreeState& parameters() override { return state_; }

    int commits = 0; ///< how often an order came in

private:
    using Orders = std::array<tkt::BoardOrder, 2>;
    static std::size_t at (tkt::BoardKind k) { return static_cast<std::size_t> (k); }

    void step (std::vector<Orders>& from, std::vector<Orders>& to)
    {
        if (from.empty()) return;
        to.push_back (now_);
        now_ = from.back();
        from.pop_back();
        sendChangeMessage();
    }

    static juce::AudioProcessorValueTreeState::ParameterLayout layout()
    {
        using namespace juce;
        const auto str = [] (std::string_view s) { return String (s.data(), s.size()); };
        AudioProcessorValueTreeState::ParameterLayout l;
        for (const auto& info : tkt::pedalTable())
            for (int copy = 1; copy <= tkt::kPedalCopies; ++copy)
            {
                const auto id = "ped_" + str (info.id) + "_" + String (copy) + "_", name = str (info.name) + " " + String (copy) + " ";
                l.add (std::make_unique<AudioParameterBool> (ParameterID { id + "on", 1 }, name + "on", true));
                for (int i = 0; i < info.numKnobs; ++i)
                {
                    const auto& k = info.knobs[static_cast<std::size_t> (i)];
                    l.add (std::make_unique<AudioParameterFloat> (ParameterID { id + str (k.id), 1 }, name + str (k.name), NormalisableRange<float> (0.0f, 1.0f), k.def));
                }
                StringArray modes;
                for (int i = 0; i < info.numModes; ++i) modes.add (str (info.modes[static_cast<std::size_t> (i)]));
                if (! modes.isEmpty()) l.add (std::make_unique<AudioParameterChoice> (ParameterID { id + "mode", 1 }, name + "mode", modes, 0));
            }
        for (const char* id : { "amp_drive", "amp_tight", "amp_low", "amp_mid", "amp_high", "amp_level", "bass_drive", "bass_low", "bass_high", "bass_tone" })
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, id, NormalisableRange<float> (0.0f, 1.0f), 0.5f));
        return l;
    }

    struct Processor final : juce::AudioProcessor
    {
        const juce::String getName() const override { return "Boards"; }
        void prepareToPlay (double, int) override {}
        void releaseResources() override {}
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
        double getTailLengthSeconds() const override { return 0; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        bool hasEditor() const override { return false; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override {}
        void setStateInformation (const void*, int) override {}
    };

    const bool hasBass_;
    Processor processor_;
    juce::AudioProcessorValueTreeState state_;
    Orders now_ {};
    std::vector<Orders> undo_, redo_;
};

} // namespace ui
