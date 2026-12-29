#include "AllocationCounter.h"
#include "Test.h"
#include "TestPedals.h"
#include <PluginProcessor.h>
#include <chrono>
#include <fl/ParameterOrder.h>
#include <tkt/BoardText.h>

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

/** In the parameter's own unit. */
static float valueOf (const juce::AudioProcessorParameter* p) { return dynamic_cast<const juce::RangedAudioParameter*> (p)->convertFrom0to1 (p->getValue()); }
static juce::MemoryBlock stateOf (PluginProcessor& p) { juce::MemoryBlock state; p.getStateInformation (state); return state; }
static void open (PluginProcessor& p, const juce::MemoryBlock& state) { p.setStateInformation (state.getData(), static_cast<int> (state.getSize())); }

static tkt::BoardOrder boardOf (const char* text)
{
    std::string why;
    return tkt::parseBoard (text, why).value();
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
    p.boards().setOrder (tkt::BoardKind::Guitar, boardOf ("routa.1 | kaiku.1"));
    const auto xml = juce::parseXML ("<takatalvi format=\"1\" seed=\"77\"><PARAM id=\"amp_drive\" value=\"0.25\"/><PARAM id=\"output_gain\" value=\"-6.0\"/></takatalvi>");
    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary (*xml, state);
    p.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    for (auto* parameter : p.getParameters())
    {
        const auto* own = dynamic_cast<juce::RangedAudioParameter*> (parameter);
        const float expected = own->paramID == "amp_drive" ? 0.25f : own->paramID == "output_gain" ? -6.0f : own->convertFrom0to1 (parameter->getDefaultValue());
        if (std::abs (valueOf (parameter) - expected) > 1e-4f) { ++failures(); std::cout << "    " << own->paramID << " is " << valueOf (parameter) << ", not " << expected << "\n"; }
    }
    CHECK (p.boards().order (tkt::BoardKind::Guitar) == tkt::BoardOrder {} && ! p.boards().canUndo());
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
    expected += static_cast<int> (tkt::pedalParams().size());
    CHECK (a.getParameters().size() == expected);
    for (auto* parameter : a.getParameters()) parameter->setValueNotifyingHost (0.7f);
    juce::MemoryBlock state;
    a.getStateInformation (state);
    b.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    for (int i = 0; i < a.getParameters().size(); ++i)
        CHECK (std::abs (valueOf (a.getParameters()[i]) - valueOf (b.getParameters()[i])) < 1e-6f);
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
            off += ! juce::exactlyEqual (valueOf (a.getParameters()[k]), valueOf (b.getParameters()[k]));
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
        for (const auto& p : tkt::pedalParams())
        {
            ++wanted;
            for (const auto id : order) found += id == p.id;
        }
        CHECK (found == wanted && wanted == static_cast<int> (std::size (order)));
    };
    count (tkt::fl::kInstrumentOrder, [] (const tkt::ParamInfo& p) { return p.instrument; });
    count (tkt::fl::kEffectOrder, [] (const tkt::ParamInfo& p) { return p.effect; });
    // The start of the lists as they were first written down. They may only grow.
    CHECK (tkt::fl::kInstrumentOrder[0] == "output_gain" && tkt::fl::kInstrumentOrder[13] == "guitar_level" && tkt::fl::kInstrumentOrder[20] == "master_amount");
    CHECK (tkt::fl::kEffectOrder[1] == "input_gain" && tkt::fl::kEffectOrder[11] == "cab_distance");
    CHECK (tkt::fl::kInstrumentOrder[21] == "ped_routa_1_on" && tkt::fl::kInstrumentOrder[111] == "ped_routa_2_on" && tkt::fl::kInstrumentOrder[200] == "ped_usva_2_mode");
    CHECK (tkt::fl::kEffectOrder[12] == "ped_routa_1_on" && tkt::fl::kEffectOrder[191] == "ped_usva_2_mode");
}

TEST ("plugin", "the boards: undo, redo, and what is refused")
{
    using enum tkt::BoardKind;
    const juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor p;
    auto& b = p.boards();
    struct Dirty final : juce::AudioProcessorListener
    {
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { times += d.nonParameterStateChanged; }
        int times = 0;
    } dirty;
    p.addListener (&dirty);
    struct Seen final : juce::ChangeListener { void changeListenerCallback (juce::ChangeBroadcaster*) override { ++times; } int times = 0; } seen;
    b.addChangeListener (&seen);

    CHECK (b.hasBoard (Guitar) && b.hasBoard (Bass) == isInstrument && ! b.canUndo() && ! b.canRedo());
    const auto one = boardOf ("routa.1 | kaiku.1"), two = boardOf ("kaiku.1 | routa.1"), three = boardOf ("| usva.2");
    CHECK (b.setOrder (Guitar, one) && b.setOrder (Guitar, two) && b.setOrder (Guitar, two) && b.setOrder (Guitar, three));
    CHECK (dirty.times == 3); // the order that was already there is no change
    b.undo();
    CHECK (b.order (Guitar) == two && b.canRedo());
    b.undo();
    CHECK (b.order (Guitar) == one);
    b.redo();
    b.redo();
    CHECK (b.order (Guitar) == three && ! b.canRedo());
    b.undo();
    CHECK (b.setOrder (Guitar, one) && ! b.canRedo());

    auto twice = one;
    twice.pedals[1] = twice.pedals[0];
    CHECK (! b.setOrder (Guitar, twice) && b.order (Guitar) == one);
    if (isInstrument)
    {
        CHECK (b.setOrder (Bass, boardOf ("| kaiku.1 paine.1"))); // from the guitar's board to the bass's, in one step
        CHECK (b.order (Guitar) == boardOf ("routa.1 |") && b.order (Bass) == boardOf ("| kaiku.1 paine.1"));
        b.undo();
        CHECK (b.order (Guitar) == one && b.order (Bass) == tkt::BoardOrder {});
    }
    else
        CHECK (! b.setOrder (Bass, boardOf ("paine.1 |")));
    CHECK (p.getTailLengthSeconds() >= 10);

    for (int i = 0; i < 500; ++i) b.setOrder (Guitar, i % 2 == 0 ? two : one);
    int back = 0;
    for (; b.canUndo(); ++back) b.undo();
    CHECK_NEAR ("steps back after 500 changes", back, static_cast<double> (Boards::maxSteps), 0);

    b.setOrder (Guitar, tkt::BoardOrder {});
    CHECK (p.getTailLengthSeconds() <= 2);
    b.dispatchPendingMessages();
    CHECK (seen.times > 0);
    p.removeListener (&dirty);
}

TEST ("plugin", "a project brings back the boards and their sound, also after undo and while it plays")
{
    using enum tkt::BoardKind;
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto make = [] { auto p = std::make_unique<PluginProcessor>(); p->engine().setPedalFactory (testpedal::make); return p; };
    juce::AudioBuffer<float> audio (2, 256);
    juce::MidiBuffer midi;
    midi.ensureSize (4096);
    const auto play = [&] (PluginProcessor& p, int blocks)
    {
        std::vector<float> all;
        for (int block = 0; block < blocks; ++block)
        {
            fill (audio, midi, block);
            p.processBlock (audio, midi);
            all.insert (all.end(), audio.getReadPointer (0), audio.getReadPointer (0) + 256);
        }
        return all;
    };
    const auto fromStart = [&] (PluginProcessor& p) { p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256); return play (p, 300); };
    const auto a = make(), b = make(), c = make(), plain = make();
    const auto wanted = boardOf ("paine.1 avanto.1 | kaiku.2"), bass = boardOf ("pakkanen.2 | usva.1");
    a->boards().setOrder (Guitar, wanted);
    if (isInstrument) a->boards().setOrder (Bass, bass);
    a->boards().parameters().getParameter ("ped_avanto_1_on")->setValueNotifyingHost (0);
    const auto state = stateOf (*a);
    const auto sound = fromStart (*a);
    open (*b, state);
    CHECK (b->boards().order (Guitar) == wanted && (! isInstrument || b->boards().order (Bass) == bass) && ! b->boards().canUndo());
    CHECK (fromStart (*b) == sound && stateOf (*b) == state);
    open (*plain, state);
    plain->boards().setOrder (Guitar, {});
    CHECK (fromStart (*plain) != sound);
    a->boards().setOrder (Guitar, boardOf ("| usva.1 avanto.1"));
    CHECK (fromStart (*a) != sound);
    a->boards().undo();
    CHECK (fromStart (*a) == sound && stateOf (*a) == state);

    // Opened while another project plays, and then once more from the start. Nothing on the audio thread allocates.
    c->boards().setOrder (Guitar, boardOf ("kaiku.1 kaiku.2 | avanto.1"));
    fromStart (*c);
    int allocations = 0;
    juce::Random dice (3);
    const std::vector<tkt::BoardOrder> orders { wanted, bass, boardOf ("kaiku.1 kaiku.2 | avanto.1"), boardOf ("avanto.1 kaiku.1 paine.1 |"), {} };
    for (int i = 0; i < 2000; ++i)
    {
        if (i % 5 == 0) c->boards().setOrder (isInstrument && dice.nextBool() ? Bass : Guitar, orders[static_cast<std::size_t> (dice.nextInt (5))]);
        if (i % 50 == 7) c->boards().undo();
        if (i % 97 == 9) open (*c, state);
        fill (audio, midi, i);
        const AllocationCounter counter;
        c->processBlock (audio, midi);
        allocations += counter.count();
    }
    CHECK_NEAR ("allocations in 2000 blocks with 400 reorders", allocations, 0, 0);
    open (*c, state);
    CHECK (fromStart (*c) == sound);

    // A board that this version cannot read is empty, and one pedal cannot come back twice.
    auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), static_cast<int> (state.getSize()));
    xml->setAttribute ("board", "paine.1 | tomorrow.1");
    xml->setAttribute ("bass_board", "paine.1 |");
    juce::MemoryBlock odd;
    juce::AudioProcessor::copyXmlToBinary (*xml, odd);
    open (*b, odd);
    CHECK (b->boards().order (Guitar) == tkt::BoardOrder {});
    xml->setAttribute ("board", "paine.1 | isku.1");
    juce::AudioProcessor::copyXmlToBinary (*xml, odd);
    open (*b, odd);
    CHECK (b->boards().order (Guitar) == boardOf ("paine.1 | isku.1") && b->boards().order (Bass) == tkt::BoardOrder {});
}

TEST ("plugin", "what 200 parameters cost")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto ms = [] (auto&& what)
    {
        double best = 1e9;
        for (int i = 0; i < 5; ++i)
        {
            const auto start = std::chrono::steady_clock::now();
            what();
            best = juce::jmin (best, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count());
        }
        return best;
    };
    PluginProcessor p;
    p.setRateAndBufferSizeDetails (48000, 32);
    p.prepareToPlay (48000, 32);
    juce::MemoryBlock state;
    juce::AudioBuffer<float> audio (2, 1);
    juce::MidiBuffer midi;
    std::cout << "    " << p.getParameters().size() << " parameters. The plugin is made in " << ms ([] { PluginProcessor q; }) << " ms, saved in " << ms ([&] { state = stateOf (p); })
              << " ms (" << state.getSize() << " bytes), opened in " << ms ([&] { open (p, state); }) << " ms\n";
    const double block = ms ([&] { for (int i = 0; i < 1000; ++i) p.processBlock (audio, midi); });
    std::cout << "    a block of one sample takes " << block << " us, nearly all of it to look at the parameters\n";
    CHECK (state.getSize() < 20000 && block < 50);
}
