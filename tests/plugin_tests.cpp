#include "AllocationCounter.h"
#include "Test.h"
#include <PluginProcessor.h>

// The shell around the engine: MIDI in, state, channel layouts. pluginval covers the formats.

static constexpr bool isInstrument = tkt::Engine::Mode::TKT_ENGINE_MODE == tkt::Engine::Mode::Instrument;

static void fill (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi, int block)
{
    for (int c = 0; c < audio.getNumChannels(); ++c)
        for (int i = 0; i < audio.getNumSamples(); ++i)
            audio.setSample (c, i, 0.1f * std::sin (0.05f * static_cast<float> (block * audio.getNumSamples() + i)));
    midi.clear();
    if (block % 20 == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 25, 1.0f), 5);
    if (block % 20 == 10) midi.addEvent (juce::MidiMessage::noteOff (1, 25), 9);
}

TEST ("plugin", "processBlock does not allocate and makes sound, in mono and in stereo")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    for (const auto& set : { juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono() })
    {
        PluginProcessor p;
        juce::AudioProcessor::BusesLayout layout;
        if (! isInstrument) layout.inputBuses.add (set);
        layout.outputBuses.add (set);
        CHECK (p.setBusesLayout (layout));
        p.setRateAndBufferSizeDetails (48000, 256);
        p.prepareToPlay (48000, 256);

        juce::AudioBuffer<float> audio (set.size(), 256);
        juce::MidiBuffer midi;
        midi.ensureSize (4096);
        const juce::uint8 sysex[] = { 0xf0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 0xf7 };
        float loudest = 0;
        int allocations = 0;
        for (int block = 0; block < 200; ++block)
        {
            fill (audio, midi, block);
            midi.addEvent (sysex, static_cast<int> (sizeof sysex), 3);
            {
                const AllocationCounter counter;
                p.processBlock (audio, midi);
                allocations += counter.count();
            }
            loudest = juce::jmax (loudest, audio.getMagnitude (0, 256));
        }
        CHECK_NEAR (std::to_string (set.size()) + " channels, allocations in 200 blocks", allocations, 0, 0);
        CHECK (loudest > 0.05f && loudest < 1.0f);
    }
}

TEST ("plugin", "saved state brings back the parameters and the same performance")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto play = [] (PluginProcessor& p)
    {
        p.setRateAndBufferSizeDetails (48000, 256);
        p.prepareToPlay (48000, 256);
        std::vector<float> all;
        juce::AudioBuffer<float> audio (2, 256);
        juce::MidiBuffer midi;
        for (int block = 0; block < 100; ++block)
        {
            fill (audio, midi, block);
            p.processBlock (audio, midi);
            all.insert (all.end(), audio.getReadPointer (0), audio.getReadPointer (0) + 256);
        }
        return all;
    };

    PluginProcessor a, b, fresh;
    int expected = 0;
    for (const auto& info : tkt::paramTable()) expected += (isInstrument ? info.instrument : info.effect) ? 1 : 0;
    CHECK (a.getParameters().size() == expected);
    for (auto* parameter : a.getParameters()) parameter->setValueNotifyingHost (0.7f);
    juce::MemoryBlock state;
    a.getStateInformation (state);
    b.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    for (int i = 0; i < a.getParameters().size(); ++i)
        CHECK (std::abs (a.getParameters()[i]->getValue() - b.getParameters()[i]->getValue()) < 1e-6f);
    const auto first = play (a);
    CHECK (first == play (b));
    if (isInstrument) CHECK (first != play (fresh));

    b.setStateInformation ("rubbish", 7); // must be ignored, not crash
    CHECK (first == play (b));
}
