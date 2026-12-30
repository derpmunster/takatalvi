#pragma once
#include "Boards.h"
#include "Controllers.h"
#include "OwnCabinet.h"
#include "Playing.h"
#include "Presets.h"
#include "Riffs.h"
#include "WindowHands.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <tkt/Engine.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

/** The shell between a host and tkt::Engine. Both plugins are this class; TKT_ENGINE_MODE, set in
    CMake, says which one. It holds no sound code.

    Every format goes through it, also the native FL Studio one (plugins/fl), so parameters, saved state,
    window and sound are the same in all of them. */
class PluginProcessor final : public juce::AudioProcessor
{
public:
    PluginProcessor();

    void prepareToPlay (double sampleRate, int maxBlock) override;
    void releaseResources() override { playing_.stop(); }
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return isInstrument; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return (isInstrument ? 2.0 : 0.0) + boards_.tailSeconds(); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    /** For a shell with more to say than MIDI can. Audio thread, right before processBlock. */
    tkt::Engine& engine() noexcept { return *engine_; }
    /** What processBlock begins with: the parameters as they stand, what the window plays, and MIDI. A shell that then
        plays its own notes with engine() does this first, so that they meet the sound that is chosen now. */
    void takeIn (const juce::MidiBuffer&, int numSamples) noexcept;

    // For the window, on its thread.
    BoardModel& boards() noexcept { return boards_; }
    ControllerModel& controllers() noexcept { return controllers_; }
    Riffs& riffs() noexcept { return riffs_; }
    OwnCabinet& ownCabinet() noexcept { return ownCabinet_; }
    Presets& presets() noexcept { return presets_; }
    WindowHands& hands() noexcept { return hands_; }
    Playing& playing() noexcept { return playing_; }
    ui::Parts parts() noexcept { return { isInstrument ? &playing_ : nullptr, isInstrument ? &riffs_ : nullptr, &ownCabinet_, &controllers_, &presets_ }; }

private:
    static constexpr auto mode = tkt::Engine::Mode::TKT_ENGINE_MODE;
    static constexpr bool isInstrument = mode == tkt::Engine::Mode::Instrument;

    static BusesProperties createBuses();
    void passParameters() noexcept;
    void moveTied (const juce::MidiBuffer&) noexcept;
    void handleMidi (const juce::MidiBuffer&, int numSamples) noexcept;
    void play (int offset, int controller, int value) noexcept;
    void startOver() noexcept;

    std::unique_ptr<tkt::Engine> engine_;
    EngineKeeper keeper_;
    juce::AudioProcessorValueTreeState parameters_;
    // One of the two for each parameter, and neither where this plugin has none.
    std::array<juce::AudioParameterFloat*, tkt::kNumParams> knobs_ {};
    std::array<juce::AudioParameterChoice*, tkt::kNumParams> choices_ {};
    std::vector<juce::AudioProcessorParameter*> pedals_;                // as in tkt::pedalParams()
    Boards boards_;
    Presets presets_;
    Riffs riffs_;
    OwnCabinet ownCabinet_;
    Controllers controllers_;
    WindowHands hands_;
    Playing playing_;
    std::array<int, 128> standing_;     // where the wheel and the pedals that stay put are, or -1. Audio thread
    std::vector<float> spare_; // right channel when the host gives only one

    /** Saved with the project, so that it plays back the same. New copies differ, so that two of
        them on two tracks are two performances. */
    std::atomic<juce::uint32> seed_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
