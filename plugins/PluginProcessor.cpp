#include "PluginProcessor.h"
#include "PlaceholderEditor.h"

static juce::String text (std::string_view s) { return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size())); }

/** The host shows and automates these like any other parameter, wherever the pedal stands. */
static std::unique_ptr<juce::RangedAudioParameter> createParameter (const tkt::PedalParam& p)
{
    const juce::ParameterID id { text (p.id), 2 }; // 2 is the AU version hint of all that came with the pedals
    const auto name = text (p.name);
    if (p.kind == tkt::PedalParam::Kind::On)
        return std::make_unique<juce::AudioParameterBool> (id, name, p.def != 0);
    if (p.kind == tkt::PedalParam::Kind::Mode)
    {
        juce::StringArray modes;
        const auto& info = tkt::pedalInfo (p.pedal.type);
        for (int i = 0; i < info.numModes; ++i) modes.add (text (info.modes[static_cast<std::size_t> (i)]));
        return std::make_unique<juce::AudioParameterChoice> (id, name, modes, static_cast<int> (p.def));
    }
    return std::make_unique<juce::AudioParameterFloat> (id, name, juce::NormalisableRange<float> (0.0f, 1.0f), p.def,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2); }));
}

static juce::AudioProcessorValueTreeState::ParameterLayout createLayout (bool instrument)
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& p : tkt::paramTable())
        if (instrument ? p.instrument : p.effect)
            // 1 is the version hint for AU. It is permanent for these; later parameters get a higher one.
            layout.add (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { text (p.id), 1 }, text (p.name), juce::NormalisableRange<float> (p.min, p.max), p.def,
                juce::AudioParameterFloatAttributes()
                    .withLabel (text (p.unit))
                    .withStringFromValueFunction ([places = p.unit.empty() ? 2 : 1] (float v, int) { return juce::String (v, places); })));
    for (const auto& p : tkt::pedalParams())
        layout.add (createParameter (p));
    return layout;
}

juce::AudioProcessor::BusesProperties PluginProcessor::createBuses()
{
    BusesProperties buses;
    if (! isInstrument)
        buses = buses.withInput ("Input", juce::AudioChannelSet::stereo());
    return buses.withOutput ("Output", juce::AudioChannelSet::stereo());
}

PluginProcessor::PluginProcessor()
    : AudioProcessor (createBuses()),
      engine_ (tkt::createEngine (mode)),
      parameters_ (*this, nullptr, "takatalvi", createLayout (isInstrument)),
      boards_ (*engine_, *this, parameters_, isInstrument),
      seed_ (static_cast<juce::uint32> (juce::Random::getSystemRandom().nextInt()))
{
    for (const auto& p : tkt::paramTable())
        values_[static_cast<std::size_t> (p.param)] = dynamic_cast<juce::AudioParameterFloat*> (parameters_.getParameter (text (p.id)));
    for (const auto& p : tkt::pedalParams())
        pedals_.push_back (parameters_.getParameter (text (p.id)));
}

/** To the engine, which passes over what has not changed. */
void PluginProcessor::passParameters() noexcept
{
    for (const auto& p : tkt::paramTable())
        if (const auto* v = values_[static_cast<std::size_t> (p.param)])
            engine_->setParam (p.param, v->get());

    const auto& all = tkt::pedalParams();
    for (std::size_t i = 0; i < pedals_.size(); ++i)
        engine_->setPedalParam (static_cast<int> (i), pedals_[i]->getValue() * all[i].max());
}

void PluginProcessor::prepareToPlay (double sampleRate, int maxBlock)
{
    passParameters();
    spare_.assign (static_cast<std::size_t> (juce::jmax (1, maxBlock)), 0.0f);
    boards_.prepare (sampleRate, maxBlock);
    engine_->reset (seed_);
    setLatencySamples (engine_->latencySamples());
}

void PluginProcessor::reset() { engine_->reset (seed_); }

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layout) const
{
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    const auto out = layout.getMainOutputChannelSet();
    if (out != mono && out != stereo)
        return false;
    if (isInstrument)
        return true;
    const auto in = layout.getMainInputChannelSet();
    return in == out || (in == mono && out == stereo);
}

void PluginProcessor::handleMidi (const juce::MidiBuffer& midi, int numSamples) noexcept
{
    // Reads the raw bytes: a juce::MidiMessage allocates for long messages.
    for (const auto m : midi)
    {
        if (m.numBytes < 3)
            continue;
        const int offset = juce::jlimit (0, juce::jmax (0, numSamples - 1), m.samplePosition);
        const int kind = m.data[0] & 0xf0, a = m.data[1] & 0x7f, b = m.data[2] & 0x7f;

        if (kind == 0x90 && b > 0)
            engine_->noteOn (offset, a, static_cast<float> (b) / 127.0f);
        else if (kind == 0x80 || kind == 0x90)
            engine_->noteOff (offset, a);
        else if (kind == 0xb0 && a == 64)
            engine_->sustain (offset, b >= 64);
        else if (kind == 0xb0 && a == 1)
            engine_->modWheel (static_cast<float> (b) / 127.0f);
        else if (kind == 0xe0)
            engine_->pitchWheel (static_cast<float> ((b << 7) + a - 8192) / 8192.0f * 200.0f); // two semitones
        else if (kind == 0xb0 && a == 121) // all controllers back to rest
        {
            engine_->sustain (offset, false);
            engine_->modWheel (0.0f);
            engine_->pitchWheel (0.0f);
        }
        else if (kind == 0xb0 && (a == 120 || a == 123))
            engine_->allNotesOff (offset);
    }
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    const int numSamples = audio.getNumSamples();
    const int outputs = getMainBusNumOutputChannels(), inputs = getMainBusNumInputChannels();
    if (outputs < 1 || audio.getNumChannels() < outputs)
        return;

    passParameters();
    if (isInstrument)
        handleMidi (midi, numSamples);

    tkt::Engine::Transport transport;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            transport.bpm = position->getBpm().orFallback (120.0);
            transport.beat = position->getPpqPosition().orFallback (0.0);
            transport.playing = position->getIsPlaying();
        }

    auto* left = audio.getWritePointer (0);
    if (outputs >= 2)
    {
        auto* right = audio.getWritePointer (1);
        if (! isInstrument && inputs == 1)
            juce::FloatVectorOperations::copy (right, left, numSamples);
        engine_->process (left, right, numSamples, transport);
        return;
    }

    // One channel: the engine still works in stereo, and the two sides are mixed.
    for (int done = 0; done < numSamples;)
    {
        const int n = juce::jmin (numSamples - done, static_cast<int> (spare_.size()));
        if (n <= 0)
            return;
        juce::FloatVectorOperations::copy (spare_.data(), left + done, n);
        auto t = transport;
        if (t.playing)
            t.beat += done * t.bpm / (60.0 * getSampleRate());
        engine_->process (left + done, spare_.data(), n, t);
        for (int i = 0; i < n; ++i)
            left[done + i] = 0.5f * (left[done + i] + spare_[static_cast<std::size_t> (i)]);
        done += n;
    }
}

juce::AudioProcessorEditor* PluginProcessor::createEditor() { return new PlaceholderEditor (*this); }

void PluginProcessor::getStateInformation (juce::MemoryBlock& block)
{
    auto state = parameters_.copyState();
    state.setProperty ("format", 1, nullptr);
    state.setProperty ("seed", static_cast<juce::int64> (seed_.load()), nullptr);
    boards_.save (state);
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, block);
}

void PluginProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (parameters_.state.getType()))
        return;
    const auto state = juce::ValueTree::fromXml (*xml);
    if (state.hasProperty ("seed"))
        seed_ = static_cast<juce::uint32> (static_cast<juce::int64> (state.getProperty ("seed")));
    parameters_.replaceState (state);
    boards_.load (state);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PluginProcessor(); }
