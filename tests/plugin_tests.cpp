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
    CHECK (tkt::fl::kInstrumentOrder[201] == "guitar_pickup" && tkt::fl::kInstrumentOrder[215] == "machine_tone" && tkt::fl::kInstrumentOrder[216] == "keys_play");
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

//============================================================================== the whole instrument
namespace {
/** A plugin that plays, block by block. */
struct Player
{
    Player() { midi.ensureSize (4096); prepare(); }
    void prepare() { p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256); }
    /** What comes out on the left. The messages lie at the start. */
    std::vector<float> run (int blocks, std::initializer_list<juce::MidiMessage> messages = {})
    {
        std::vector<float> all;
        for (const auto& m : messages) midi.addEvent (m, 0);
        for (int i = 0; i < blocks; ++i)
        {
            audio.clear();
            {
                const AllocationCounter counter;
                p.processBlock (audio, midi);
                allocations += counter.count();
            }
            midi.clear();
            all.insert (all.end(), audio.getReadPointer (0), audio.getReadPointer (0) + 256);
        }
        return all;
    }
    juce::RangedAudioParameter& parameter (const char* id) { return *p.boards().parameters().getParameter (id); }
    float value (const char* id) { return valueOf (&parameter (id)); }
    void set (const char* id, float v) { auto& x = parameter (id); x.setValueNotifyingHost (x.convertTo0to1 (v)); }
    PluginProcessor p;
    juce::AudioBuffer<float> audio { 2, 256 };
    juce::MidiBuffer midi;
    int allocations = 0;
};

double level (const std::vector<float>& x, std::size_t from = 0)
{
    double e = 0;
    for (std::size_t i = from; i < x.size(); ++i) e += static_cast<double> (x[i]) * static_cast<double> (x[i]);
    return 10 * std::log10 (e / static_cast<double> (x.size() - from) + 1e-20);
}

juce::MidiMessage cc (int number, int value) { return juce::MidiMessage::controllerEvent (1, number, value); }

/** Every stroke of the left guitar and of the bass. */
struct Strokes : tkt::PerformanceObserver
{
    void played (tkt::Part p, std::int64_t, const tkt::Stroke& s) noexcept override { (p == tkt::Part::Bass ? bass : guitar) += p == tkt::Part::Bass || p == tkt::Part::GuitarLeft; last = s; }
    void released (tkt::Part, std::int64_t, const tkt::Release&) noexcept override {}
    int guitar = 0, bass = 0;
    tkt::Stroke last {};
};

/** A WAV file in memory. */
std::unique_ptr<juce::InputStream> wav (const juce::AudioBuffer<float>& audio, double rate = 48000, int bits = 24)
{
    juce::MemoryBlock block;
    {
        std::unique_ptr<juce::OutputStream> out (std::make_unique<juce::MemoryOutputStream> (block, false));
        const auto writer = juce::WavAudioFormat().createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (audio.getNumChannels()).withBitsPerSample (bits));
        writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    }
    return std::make_unique<juce::MemoryInputStream> (block, true);
}

/** Silence, a knock and its tail, on one channel or two that differ. */
juce::AudioBuffer<float> recording (int channels, int length, int start, int seed = 1)
{
    juce::AudioBuffer<float> a (channels, length);
    a.clear();
    juce::Random dice (seed);
    for (int c = 0; c < channels; ++c)
        for (int i = start; i < length; ++i)
            a.setSample (c, i, 0.4f * std::exp (static_cast<float> (start - i) / 300.0f) * (i == start ? 1.0f : 0.5f * (2 * dice.nextFloat() - 1)));
    return a;
}
}

TEST ("plugin", "a choice shows its names, and everything new is there for hosts that know the old plugin")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor p;
    int choices = 0;
    for (const auto& info : tkt::paramTable())
    {
        const auto* x = p.boards().parameters().getParameter (juce::String (std::string (info.id)));
        CHECK ((x != nullptr) == (isInstrument ? info.instrument : info.effect));
        if (x == nullptr) continue;
        CHECK (x->getVersionHint() == info.since);
        if (info.steps == 0) continue;
        ++choices;
        const auto* c = dynamic_cast<const juce::AudioParameterChoice*> (x);
        CHECK (c != nullptr && c->choices.size() == info.steps && c->getIndex() == static_cast<int> (info.def));
        for (int i = 0; i < info.steps; ++i)
            CHECK (x->getText (x->convertTo0to1 (static_cast<float> (i)), 100) == juce::String (std::string (info.choices[static_cast<std::size_t> (i)])));
    }
    CHECK_NEAR ("choices", choices, isInstrument ? 10 : 2, 0);
    // A host that knows a parameter by its place finds the old ones where they were.
    CHECK (dynamic_cast<juce::RangedAudioParameter*> (p.getParameters()[0])->paramID == "output_gain");
}

TEST ("plugin", "pressure, volume, picking place and the strum controller, and all of them back to rest")
{
    if (! isInstrument) return;
    const juce::ScopedJuceInitialiser_GUI gui;
    Player a, b;
    Strokes strokes;
    a.p.engine().setObserver (&strokes);
    const auto usual = a.run (100, { juce::MidiMessage::noteOn (1, 25, 1.0f) });
    CHECK (b.run (100, { juce::MidiMessage::noteOn (1, 25, 1.0f), juce::MidiMessage::channelPressureChange (1, 0), cc (11, 127) }).size() == usual.size());
    const auto picked = strokes.last.position;
    a.run (10, { cc (2, 127) });
    a.run (10, { juce::MidiMessage::noteOn (1, 32, 1.0f) });
    CHECK (strokes.last.position > 0.9f && picked < 0.4f);
    a.run (10, { cc (74, 0) });
    a.run (10, { juce::MidiMessage::noteOn (1, 37, 1.0f) });
    CHECK (strokes.last.position < 0.1f);
    a.run (10, { cc (121, 0) });
    a.run (10, { juce::MidiMessage::noteOn (1, 42, 1.0f) });
    CHECK_NEAR ("picking place after the controllers have been put to rest", static_cast<double> (strokes.last.position), static_cast<double> (picked), 0.1);
    a.run (100, { juce::MidiMessage::allNotesOff (1) });

    // Volume at 0 silences, and the reset brings it back.
    a.run (20, { juce::MidiMessage::noteOn (1, 25, 1.0f), cc (11, 0) });
    CHECK (level (a.run (60), 7680) < -80);
    a.run (20, { cc (121, 0), juce::MidiMessage::noteOn (1, 25, 1.0f) });
    CHECK (level (a.run (40)) > -40);
    a.run (100, { juce::MidiMessage::allNotesOff (1) });

    // The song starts again: the wheel and the pedals stay where they are, because no host sends them again.
    a.run (1, { cc (1, 127), cc (74, 127), cc (11, 0) });
    a.p.reset();
    CHECK (level (a.run (60, { juce::MidiMessage::noteOn (1, 25, 1.0f) }), 7680) < -80);
    CHECK (strokes.last.position > 0.9f && strokes.last.palm > 0.9f);
    a.run (1, { cc (121, 0), juce::MidiMessage::allNotesOff (1) });
    a.p.reset();
    CHECK (level (a.run (40, { juce::MidiMessage::noteOn (1, 25, 1.0f) })) > -40);
    CHECK (strokes.last.position < 0.4f && strokes.last.palm < 0.9f);
    a.run (100, { juce::MidiMessage::allNotesOff (1) });

    // A pad on controller 16: a power chord down and one up.
    strokes.guitar = 0;
    a.run (40, { cc (16, 127) });
    CHECK (strokes.guitar == 3);
    a.run (40, { cc (16, 0) });
    CHECK (strokes.guitar == 6);

    // The window's hands.
    strokes.guitar = 0;
    CHECK (a.p.hands().strum (false, 0.8f, 1.0f));
    a.run (20);
    tkt::Stroke s;
    s.string = 3;
    s.fret = 7;
    CHECK (a.p.hands().strike (s));
    a.run (40);
    CHECK (strokes.guitar == 4 && strokes.last.string == 3 && strokes.last.fret == 7);
    a.p.hands().letGo (3);
    a.p.hands().endStrum();
    a.run (60);
    CHECK (level (a.run (100), 12800) < -80);
    int taken = 0;
    while (taken < 1000 && a.p.hands().endStrum (0.1f)) ++taken; // of the kind that may take the last place // nobody plays: the queue says so
    CHECK (taken > 50 && taken < 1000);
    CHECK_NEAR ("allocations", a.allocations + b.allocations, 0, 0);
}

TEST ("plugin", "the window's hand and what it sees: every string of the guitar and the bass, whoever plays it")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Player a;
    CHECK ((a.p.parts().play != nullptr) == isInstrument);
    if (! isInstrument) return;
    auto& play = a.p.playing();
    using tkt::Part;
    const auto now = [&] (Part part, int string) { return play.sounding (part, string); };
    const auto rings = [&] (Part part) { std::string s; for (int i = 0; i < 9; ++i) if (now (part, i).rings) s += std::to_string (i) + ":" + std::to_string (now (part, i).fret) + " "; return s; };

    // Nobody has called yet, or nobody calls any more: then a stroke is refused, and does not come later.
    PluginProcessor asleep;
    CHECK (! asleep.playing().strum (false, 1, 1) && ! asleep.playing().strike ({}));

    a.run (10, { juce::MidiMessage::noteOn (1, 27, 0.9f) });
    CHECK (rings (Part::GuitarLeft) == "0:2 " && rings (Part::Bass).empty());
    CHECK (std::abs (now (Part::GuitarLeft, 0).velocity - 0.9f) < 0.1f && now (Part::GuitarLeft, 0).palm < 0.01f);
    const auto strokes = now (Part::GuitarLeft, 0).strokes;
    a.run (10, { juce::MidiMessage::noteOff (1, 27) });
    CHECK (rings (Part::GuitarLeft).empty() && now (Part::GuitarLeft, 0).strokes == strokes);
    a.run (10, { cc (1, 127), juce::MidiMessage::noteOn (1, 27, 0.9f) });
    CHECK (now (Part::GuitarLeft, 0).strokes == strokes + 1 && now (Part::GuitarLeft, 0).palm > 0.99f);
    a.p.engine().bend (0, 27, -150);
    a.run (10);
    CHECK (std::abs (now (Part::GuitarLeft, 0).bendCents + 150) < 0.3f);
    a.run (10, { cc (1, 0), juce::MidiMessage::noteOff (1, 27) });
    a.p.riffs().choose (0);
    a.run (30, { juce::MidiMessage::noteOn (1, 12, 1.0f) });
    CHECK (! rings (Part::GuitarLeft).empty() && ! rings (Part::Bass).empty());
    a.run (30, { juce::MidiMessage::noteOff (1, 12) });
    CHECK (rings (Part::GuitarLeft).empty() && rings (Part::Bass).empty());

    // The pedal holds what the window has struck, on both, and lets it go.
    tkt::Stroke one;
    one.string = 2;
    one.fret = 5;
    for (const auto part : { Part::GuitarLeft, Part::Bass })
    {
        a.set ("keys_play", part == Part::Bass ? 1.0f : 0.0f);
        a.run (4, { cc (64, 127) });
        CHECK (play.strike (one));
        a.run (4);
        play.letGo (2);
        a.run (500);
        CHECK (rings (part) == "2:5 ");
        a.run (10, { cc (64, 0) });
        CHECK (rings (part).empty());
        CHECK (play.root() == (part == Part::Bass ? 25 : 27)); // the last key, until another is chosen
        play.setRoot (25);
        CHECK (play.strum (false, 0.9f, 1));
        play.endStrum();
        a.run (20);
        CHECK (rings (part) == (part == Part::Bass ? "0:2 1:4 " : "0:0 1:2 2:2 ")); // C#5 on each, two strings of a bass
        play.endStrum(); // once more is to damp
        a.run (10);
        CHECK (rings (part).empty());
    }
    a.set ("keys_play", 0);

    // A fret past the last one is what is fingered there, or the open string.
    one.fret = 255;
    a.run (10, { juce::MidiMessage::noteOn (1, 42, 1.0f) }); // F#2, the fourth string or its neighbour
    const int held = now (Part::GuitarLeft, 3).rings ? 3 : 2;
    const int fret = now (Part::GuitarLeft, held).fret;
    CHECK (now (Part::GuitarLeft, held).rings && fret > 0);
    for (const int s : { held, 6 })
    {
        one.string = static_cast<std::uint8_t> (s);
        CHECK (play.strike (one));
        a.run (10);
        CHECK (now (Part::GuitarLeft, s).rings && now (Part::GuitarLeft, s).fret == (s == held ? fret : 0));
        play.letGo (s);
    }
    a.run (500);
    CHECK (now (Part::GuitarLeft, held).rings && ! now (Part::GuitarLeft, 6).rings); // the key still holds its own
    a.run (10, { juce::MidiMessage::noteOff (1, 42) });
    CHECK (rings (Part::GuitarLeft).empty());

    // A chord that the strum controller left ringing is taken over by the window's strum, and ends with it.
    a.run (10, { cc (16, 127) });
    CHECK (! rings (Part::GuitarLeft).empty());
    CHECK (play.strum (true, 0.9f, 1));
    a.run (4);
    play.endStrum();
    a.run (500);
    CHECK (rings (Part::GuitarLeft).empty());
    CHECK_NEAR ("allocations", a.allocations, 0, 0);
}

TEST ("plugin", "with the bass chosen every key, wheel, pedal, strum and note of another shell plays the bass, also in a project")
{
    if (! isInstrument) return;
    const juce::ScopedJuceInitialiser_GUI gui;
    Player a;
    using tkt::Part;
    const auto rings = [] (Player& x, Part part) { std::string s; for (int i = 0; i < 9; ++i) if (const auto n = x.p.playing().sounding (part, i); n.rings) s += std::to_string (i) + ":" + std::to_string (n.fret) + " "; return s; };
    const auto bass = [&] { return rings (a, Part::Bass); };
    const auto guitar = [&] { return rings (a, Part::GuitarLeft); };
    using M = juce::MidiMessage;

    a.p.playing().instrument().choose (ui::InstrumentKind::FingerBass);
    CHECK (a.value ("keys_play") == 1.0f && a.p.playing().instrument().showsBass());
    a.run (10, { M::noteOn (1, 23, 1.0f) }); // B0, lower than any string of the guitars
    CHECK (bass() == "0:0 " && guitar().empty());
    a.run (10, { M::noteOff (1, 23) });
    CHECK (bass().empty());
    a.run (10, { M::noteOn (1, 88, 1.0f) }); // the guitars have it, a bass has not
    CHECK (bass().empty() && guitar().empty());
    a.run (10, { M::noteOff (1, 88), M::noteOn (1, 35, 1.0f), cc (64, 127) });
    a.run (10, { M::noteOff (1, 35) });
    CHECK (bass() == "2:2 ");
    a.run (10, { cc (64, 0) });
    CHECK (bass().empty());
    a.run (10, { cc (16, 127) });
    CHECK (bass() == "2:2 3:4 " && guitar().empty()); // root and fifth of the last key
    a.run (10, { M::allNotesOff (1) });
    CHECK (bass().empty());

    // As the native FL Studio shell plays: parameters and MIDI first, and then notes with ids and touches of their own.
    const auto shell = [&] (auto&& notes)
    {
        a.p.takeIn (a.midi, 1);
        notes (a.p.engine());
        a.run (10);
    };
    shell ([] (tkt::Engine& e) { e.noteOn (0, 28, 1.0f, { 1000, 1.0f, 0.5f, 30 }); });
    const auto touched = a.p.playing().sounding (Part::Bass, 1);
    CHECK (bass() == "1:0 " && touched.palm > 0.99f && std::abs (touched.bendCents - 30) < 0.3f);
    shell ([] (tkt::Engine& e) { e.bend (0, 1000, 250); });
    CHECK (std::abs (a.p.playing().sounding (Part::Bass, 1).bendCents - 250) < 0.3f);
    a.set ("keys_play", 0); // in the middle of the note, whose end comes later
    shell ([] (tkt::Engine& e) { e.noteOn (0, 28, 1.0f, { 1001, 0, 0, 0 }); });
    CHECK (bass().empty() && guitar() == "0:3 ");
    shell ([] (tkt::Engine& e) { e.bend (0, 1000, 100); e.noteOff (0, 1000); });
    CHECK (guitar() == "0:3 " && std::abs (a.p.playing().sounding (Part::GuitarLeft, 0).bendCents) < 0.3f);
    shell ([] (tkt::Engine& e) { e.noteOff (0, 1001); });
    CHECK (guitar().empty());
    CHECK_NEAR ("allocations", a.allocations, 0, 0);

    a.set ("keys_play", 1);
    const auto project = stateOf (a.p);
    Player b;
    CHECK (! b.p.playing().instrument().showsBass());
    open (b.p, project);
    b.run (10, { M::noteOn (1, 30, 1.0f) });
    CHECK (b.p.playing().instrument().showsBass() && rings (b, Part::Bass) == "1:2 " && rings (b, Part::GuitarLeft).empty());
}

TEST ("plugin", "a controller learns its parameter, moves it at once, and the project keeps the tie")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Player a, b;
    auto& ties = a.p.controllers();
    CHECK (ties.available() == isInstrument);
    if (! isInstrument)
    {
        ties.learn ("amp_drive");
        CHECK (ties.learning().isEmpty() && ! ties.tie (tkt::tieFor (21, "amp_drive")) && ties.setText ("cc 21: amp_drive").isNotEmpty());
        return;
    }
    struct Told final : juce::AudioProcessorListener
    {
        void audioProcessorParameterChanged (juce::AudioProcessor*, int index, float v) override { ++moves; lastIndex = index; last = v; }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { dirty += d.nonParameterStateChanged; }
        int moves = 0, dirty = 0, lastIndex = -1;
        float last = 0;
    } host;
    a.p.addListener (&host);
    // Until a timer that started now, slower than the plugin's 30 a second, has come twice. On a busy computer no fixed
    // time is enough, because a thread of JUCE's counts it.
    const auto messages = []
    {
        struct Witness final : juce::Timer
        {
            void timerCallback() override { ++times; }
            int times = 0;
        } witness;
        witness.startTimer (40);
        for (int i = 0; i < 1000 && witness.times < 2; ++i)
        {
            juce::Thread::sleep (5);
            juce::Timer::callPendingTimersSynchronously();
        }
        CHECK (witness.times == 2);
    };

    a.run (1, { cc (21, 64), cc (22, 5) });
    ties.learn ("amp_drive");
    CHECK (ties.learning() == "amp_drive");
    a.run (2, { cc (22, 5) });               // says where it stands, but does not move
    messages();
    CHECK (ties.ties().empty() && ties.learning() == "amp_drive");
    const float before = a.value ("amp_drive");
    a.run (2, { cc (21, 65) });
    messages();
    CHECK (ties.learning().isEmpty() && ties.ties() == std::vector { tkt::tieFor (21, "amp_drive") } && host.dirty == 1);
    CHECK (juce::exactlyEqual (a.value ("amp_drive"), before));

    a.run (1, { cc (21, 127) });
    CHECK (a.value ("amp_drive") == 1.0f && host.moves == 0); // at once, and the host is told by the window's thread
    messages();
    CHECK (host.moves == 1 && host.last == 1.0f && host.lastIndex == a.parameter ("amp_drive").getParameterIndex());

    // Part of a range the wrong way round, a choice, and one controller for two parameters.
    CHECK (ties.setText ("cc 21: guitar_level 0 -24\ncc 21: amp_model\ncc 1: amp_drive").isEmpty());
    a.run (1, { cc (21, 127) });
    a.run (1, { cc (21, 0) });
    CHECK (std::abs (a.value ("guitar_level")) < 1e-4f && juce::exactlyEqual (a.value ("amp_model"), 0.0f));
    a.run (1, { cc (21, 127) });
    CHECK (std::abs (a.value ("guitar_level") + 24.0f) < 1e-4f && juce::exactlyEqual (a.value ("amp_model"), 3.0f));
    a.run (1, { cc (21, 40) });
    CHECK (juce::exactlyEqual (a.value ("amp_model"), 1.0f));

    // The mod wheel is tied to the drive now, and no palm any more.
    Strokes strokes;
    a.p.engine().setObserver (&strokes);
    a.run (1, { cc (1, 127), juce::MidiMessage::noteOn (1, 25, 1.0f) });
    a.run (10);
    CHECK (strokes.last.palm == 0.0f && a.value ("amp_drive") == 1.0f);

    // What is wrong with a text, and that nothing changes then.
    const auto kept = ties.ties();
    const auto wrong = ties.setText ("cc 21: amp_drive\ncc 300: amp_low\ncc 3: input_gain");
    CHECK (wrong.contains ("Line 2") && ties.ties() == kept);
    CHECK (ties.setText ("cc 3: input_gain").contains ("input_gain") && ties.ties() == kept); // that one is the effect's
    CHECK (! ties.tie ({ 130, "amp_drive", 0, 1 }) && ! ties.tie ({ 3, "nothing", 0, 1 }));
    std::cout << "    " << wrong.replace ("\n", "\n    ") << "\n";

    // The project: the ties, and also what a controller moved a moment ago.
    open (b.p, stateOf (a.p));
    CHECK (b.p.controllers().ties() == kept && b.value ("amp_drive") == 1.0f && juce::exactlyEqual (b.value ("amp_model"), 1.0f));
    CHECK (b.p.controllers().text ("Mine") == "format: 1\nname: Mine\ncc 1: amp_drive\ncc 21: guitar_level 0 -24\ncc 21: amp_model\n");
    b.run (1, { cc (1, 0) });
    CHECK (b.value ("amp_drive") == 0.0f);
    open (b.p, stateOf (a.p)); // right away, before anyone could tell the host of the move
    CHECK (b.value ("amp_drive") == 1.0f);
    ties.untie ("amp_drive");
    a.run (1, { cc (1, 0) });
    CHECK (ties.ties().size() == 2 && a.value ("amp_drive") == 1.0f);
    const auto plain = juce::parseXML ("<takatalvi format=\"1\" seed=\"77\"/>");
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary (*plain, old);
    open (b.p, old);
    CHECK (b.p.controllers().ties().empty());

    // Learning, tying and playing at the same time.
    for (int i = 0; i < 200; ++i)
    {
        if (i % 3 == 0) ties.tie ({ i % 120, i % 2 == 0 ? "amp_low" : "ped_routa_1_threshold", 0, 1 });
        if (i % 7 == 0) ties.untie ("amp_low");
        a.run (1, { cc (i % 120, i % 128) });
    }
    CHECK_NEAR ("allocations", a.allocations + b.allocations, 0, 0);
    a.p.removeListener (&host);
}

TEST ("plugin", "the riffs that come along, chosen, played by a key below the guitar and kept in the project")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    CHECK (Riffs::all().size() >= 3);
    for (const auto& e : Riffs::all())
    {
        std::cout << "    " << e.id << ": " << e.guitar.name << ", " << e.guitar.events.size() << " notes, bass " << (e.bass ? static_cast<int> (e.bass->events.size()) : 0) << "\n";
        CHECK (e.bass.has_value() && ! e.guitar.events.empty());
    }
    Player a, b;
    auto& riffs = a.p.riffs();
    CHECK (riffs.available() == isInstrument && riffs.chosen() == -1);
    riffs.choose (1);
    if (! isInstrument) { CHECK (riffs.chosen() == -1); return; }
    CHECK (riffs.chosen() == 1);
    riffs.choose (99);
    CHECK (riffs.chosen() == 1);
    Strokes strokes;
    a.p.engine().setObserver (&strokes);
    a.run (400, { juce::MidiMessage::noteOn (1, tkt::Engine::kRiffHome, 1.0f) });
    std::cout << "    strokes in 2 s of " << Riffs::all()[1].id << ": " << strokes.guitar << " of the guitar, " << strokes.bass << " of the bass\n";
    CHECK ((strokes.guitar > 0) == (riffs.position() >= 0) && (strokes.guitar > 0) == (strokes.bass > 0)); // none from a riff player that is a stand-in
    a.run (20, { juce::MidiMessage::noteOff (1, tkt::Engine::kRiffHome) });
    CHECK (riffs.position() < 0);

    open (b.p, stateOf (a.p));
    CHECK (b.p.riffs().chosen() == 1);
    riffs.choose (-1);
    open (b.p, stateOf (a.p));
    CHECK (b.p.riffs().chosen() == -1);
    auto xml = juce::AudioProcessor::getXmlFromBinary (stateOf (a.p).getData(), static_cast<int> (stateOf (a.p).getSize()));
    xml->setAttribute ("riff", "of a later version");
    juce::MemoryBlock odd;
    juce::AudioProcessor::copyXmlToBinary (*xml, odd);
    open (b.p, odd);
    CHECK (b.p.riffs().chosen() == -1);

    // Another riff every few blocks while a key holds it.
    a.run (1, { juce::MidiMessage::noteOn (1, 5, 1.0f) });
    for (int i = 0; i < 100; ++i) { riffs.choose (i % 4 - 1); a.run (3); }
    a.run (1, { juce::MidiMessage::noteOff (1, 5) });
    CHECK (level (a.run (300), 60000) < -80);

    // The window's button. The key is let go also when the audio thread has stood still and there was no room for it.
    riffs.choose (1);
    riffs.hold (true);
    a.run (20);
    CHECK (riffs.position() >= 0);
    int taken = 0;
    while (taken < 1000 && a.p.hands().endStrum (0.1f)) ++taken; // of the kind that may take the last place
    riffs.hold (false);
    CHECK (taken > 0 && taken < 1000);
    a.run (4);
    CHECK (riffs.position() >= 0); // still down: it did not hear of it
    for (int i = 0; i < 100 && riffs.position() >= 0; ++i) // JUCE's own clock may lie behind while no messages are read
    {
        juce::Thread::sleep (20);
        juce::Timer::callPendingTimersSynchronously();
        a.run (1);
    }
    CHECK (riffs.position() < 0 && level (a.run (300), 60000) < -80);
    CHECK_NEAR ("allocations", a.allocations + b.allocations, 0, 0);
}

TEST ("plugin", "the user's own cabinet: what a file has to be, and a project that keeps it to the last bit")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Player a, b, plain;
    auto& own = a.p.ownCabinet();
    CHECK (! own.exists());
    CHECK (own.load (std::make_unique<juce::MemoryInputStream> ("rubbish", 7, true), "x").isNotEmpty());
    CHECK (own.load (juce::File::getCurrentWorkingDirectory().getChildFile ("nothing.wav")).isNotEmpty());
    juce::AudioBuffer<float> silence (1, 1000);
    silence.clear();
    CHECK (own.load (wav (silence), "x").isNotEmpty() && ! own.exists());
    CHECK (own.load (wav (juce::AudioBuffer<float> (1, 0)), "x").isNotEmpty());

    a.set ("cab_model", static_cast<float> (tkt::kOwnCabinet));
    const auto withNone = stateOf (a.p).getSize();
    CHECK (own.load (wav (recording (2, 48000 * 3, 20000)), "Two microphones").isEmpty() && own.exists() && own.name() == "Two microphones");
    const auto state = stateOf (a.p);
    std::cout << "    200 ms in stereo at 48 kHz adds " << (state.getSize() - withNone) / 1024 << " kB to the project\n";
    CHECK (state.getSize() - withNone < 90 * 1024);

    const auto sound = [] (Player& x)
    {
        x.prepare();
        std::vector<float> all;
        for (int i = 0; i < 100; ++i)
        {
            fill (x.audio, x.midi, i);
            x.p.processBlock (x.audio, x.midi);
            all.insert (all.end(), x.audio.getReadPointer (0), x.audio.getReadPointer (0) + 256);
        }
        x.midi.clear();
        return all;
    };
    open (b.p, state);
    CHECK (b.p.ownCabinet().exists() && b.p.ownCabinet().name() == "Two microphones" && stateOf (b.p) == state);
    const auto first = sound (a);
    CHECK (first == sound (b) && level (first) > -60);

    // Taken away it is the closed four again, also in the project.
    own.clear();
    CHECK (! own.exists() && stateOf (a.p).getSize() == withNone);
    open (b.p, stateOf (a.p));
    CHECK (! b.p.ownCabinet().exists());
    auto noChoice = juce::AudioProcessor::getXmlFromBinary (state.getData(), static_cast<int> (state.getSize()));
    noChoice->setAttribute ("cabinet_audio", "no such thing");
    juce::MemoryBlock odd;
    juce::AudioProcessor::copyXmlToBinary (*noChoice, odd);
    open (b.p, odd);
    CHECK (! b.p.ownCabinet().exists());

    // Every kind of file, and changes while it plays.
    for (const double rate : { 44100.0, 96000.0, 192000.0 })
        for (const int bits : { 16, 24, 32 })
            CHECK (own.load (wav (recording (1, static_cast<int> (rate * 0.05), 10), rate, bits), "x").isEmpty());
    for (int i = 0; i < 60; ++i)
    {
        if (i % 3 == 0) own.load (wav (recording (1 + i % 2, 9600, 5, i)), "x");
        if (i % 10 == 9) own.clear();
        fill (a.audio, a.midi, i);
        const AllocationCounter counter;
        a.p.processBlock (a.audio, a.midi);
        a.allocations += counter.count();
    }
    CHECK_NEAR ("allocations while it is replaced", a.allocations, 0, 0);
}
