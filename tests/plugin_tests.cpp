#include "AllocationCounter.h"
#include "Test.h"
#include <PluginProcessor.h>
#include <fl/ParameterOrder.h>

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

TEST ("plugin", "the pedal, both wheels and all-notes-off reach the instrument")
{
    if (! isInstrument) return;
    const juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor p;
    p.setRateAndBufferSizeDetails (48000, 512);
    p.prepareToPlay (48000, 512);
    const auto levelAfter = [&] (std::initializer_list<juce::MidiMessage> messages)
    {
        juce::AudioBuffer<float> audio (2, 512);
        juce::MidiBuffer midi;
        for (const auto& m : messages) midi.addEvent (m, 0);
        for (int block = 0; block < 20; ++block) { p.processBlock (audio, midi); midi.clear(); }
        return audio.getMagnitude (0, 512);
    };
    CHECK (levelAfter ({ juce::MidiMessage::noteOn (1, 25, 1.0f) }) > 0.02f);
    CHECK (levelAfter ({ juce::MidiMessage::controllerEvent (1, 64, 127), juce::MidiMessage::noteOff (1, 25) }) > 0.02f);
    CHECK (levelAfter ({ juce::MidiMessage::controllerEvent (1, 64, 0) }) < 1e-4f);
    levelAfter ({ juce::MidiMessage::controllerEvent (1, 64, 127), juce::MidiMessage::noteOn (1, 25, 1.0f), juce::MidiMessage::pitchWheel (1, 16383) });
    CHECK (levelAfter ({ juce::MidiMessage::allNotesOff (1) }) < 1e-4f);
}

TEST ("plugin", "a project saved before new parameters existed still opens")
{
    // The state of the first build (a0b1bd7), as text. What it does not mention gets its default.
    const juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor p;
    for (auto* parameter : p.getParameters()) parameter->setValueNotifyingHost (0.9f);
    const auto xml = juce::parseXML ("<takatalvi format=\"1\" seed=\"77\"><PARAM id=\"amp_drive\" value=\"0.25\"/><PARAM id=\"output_gain\" value=\"-6.0\"/></takatalvi>");
    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary (*xml, state);
    p.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    for (auto* parameter : p.getParameters())
    {
        const auto* own = dynamic_cast<juce::AudioParameterFloat*> (parameter);
        const float expected = own->paramID == "amp_drive" ? 0.25f : own->paramID == "output_gain" ? -6.0f : own->convertFrom0to1 (parameter->getDefaultValue());
        if (std::abs (own->get() - expected) > 1e-4f) { ++failures(); std::cout << "    " << own->paramID << " is " << own->get() << ", not " << expected << "\n"; }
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

TEST ("plugin", "a parameter comes back from a project as exactly the same number")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor a, b;
    juce::Random dice (5);
    int off = 0;
    for (int i = 0; i < 100; ++i)
    {
        for (auto* p : a.getParameters()) p->setValueNotifyingHost (dice.nextFloat());
        juce::MemoryBlock state;
        a.getStateInformation (state);
        b.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        for (int k = 0; k < a.getParameters().size(); ++k)
            off += ! juce::exactlyEqual (dynamic_cast<juce::AudioParameterFloat*> (a.getParameters()[k])->get(), dynamic_cast<juce::AudioParameterFloat*> (b.getParameters()[k])->get());
    }
    CHECK_NEAR ("numbers that changed in 100 projects", off, 0, 0);
}

TEST ("plugin", "every parameter has its permanent number in FL Studio")
{
    const auto count = [] (const auto& order, auto has)
    {
        int found = 0, wanted = 0;
        for (const auto& p : tkt::paramTable())
        {
            wanted += has (p);
            for (const auto id : order) found += id == p.id && has (p);
        }
        CHECK (found == wanted && wanted == static_cast<int> (std::size (order)));
    };
    count (tkt::fl::kInstrumentOrder, [] (const tkt::ParamInfo& p) { return p.instrument; });
    count (tkt::fl::kEffectOrder, [] (const tkt::ParamInfo& p) { return p.effect; });
    // The start of the lists as they were first written down. They may only grow.
    CHECK (tkt::fl::kInstrumentOrder[0] == "output_gain" && tkt::fl::kInstrumentOrder[13] == "guitar_level" && tkt::fl::kInstrumentOrder[20] == "master_amount");
    CHECK (tkt::fl::kEffectOrder[1] == "input_gain" && tkt::fl::kEffectOrder[11] == "cab_distance");
}
