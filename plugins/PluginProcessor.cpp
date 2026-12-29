#include "PluginProcessor.h"
#include "PlaceholderEditor.h"

static juce::String text (std::string_view s) { return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size())); }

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
      seed_ (static_cast<juce::uint32> (juce::Random::getSystemRandom().nextInt()))
{
    for (const auto& p : tkt::paramTable())
        values_[static_cast<std::size_t> (p.param)] = dynamic_cast<juce::AudioParameterFloat*> (parameters_.getParameter (text (p.id)));
}

void PluginProcessor::prepareToPlay (double sampleRate, int maxBlock)
{
    for (const auto& p : tkt::paramTable())
        if (const auto* v = values_[static_cast<std::size_t> (p.param)])
            engine_->setParam (p.param, v->get());

    spare_.assign (static_cast<std::size_t> (juce::jmax (1, maxBlock)), 0.0f);
    engine_->prepare (sampleRate, maxBlock);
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

    for (const auto& p : tkt::paramTable())
        if (const auto* v = values_[static_cast<std::size_t> (p.param)])
            engine_->setParam (p.param, v->get());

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
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PluginProcessor(); }
