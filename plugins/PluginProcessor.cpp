#include "PluginProcessor.h"
#include "Window.h"
#include <string_view>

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

/** The version hint for AU is permanent for each parameter; later ones get a higher one. */
static std::unique_ptr<juce::RangedAudioParameter> createParameter (const tkt::ParamInfo& p)
{
    const juce::ParameterID id { text (p.id), p.since };
    if (p.steps > 0)
    {
        juce::StringArray names;
        for (int i = 0; i < p.steps; ++i) names.add (text (p.choices[static_cast<std::size_t> (i)]));
        for (int i = p.steps; i < p.places; ++i) names.add ("Spare " + juce::String (i + 1)); // only in the host's own lists
        return std::make_unique<juce::AudioParameterChoice> (id, text (p.name), names, static_cast<int> (p.def));
    }
    return std::make_unique<juce::AudioParameterFloat> (id, text (p.name), juce::NormalisableRange<float> (p.min, p.max), p.def,
        juce::AudioParameterFloatAttributes()
            .withLabel (text (p.unit))
            .withStringFromValueFunction ([places = p.unit.empty() ? 2 : 1] (float v, int) { return juce::String (v, places); }));
}

static juce::AudioProcessorValueTreeState::ParameterLayout createLayout (bool instrument)
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& p : tkt::paramTable())
        if (instrument ? p.instrument : p.effect)
            layout.add (createParameter (p));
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
      keeper_ (*engine_),
      parameters_ (*this, nullptr, "takatalvi", createLayout (isInstrument)),
      boards_ (keeper_, *this, parameters_, isInstrument),
      presets_ (*this, parameters_, boards_, isInstrument),
      riffs_ (keeper_, *this, hands_, isInstrument),
      ownCabinet_ (keeper_, *this),
      controllers_ (*this, parameters_, isInstrument),
      playing_ (*this, hands_),
      seed_ (static_cast<juce::uint32> (juce::Random::getSystemRandom().nextInt()))
{
    standing_.fill (-1);
    if (isInstrument) engine_->setObserver (&playing_);
    for (const auto& p : tkt::paramTable())
    {
        auto* parameter = parameters_.getParameter (text (p.id));
        knobs_[static_cast<std::size_t> (p.param)] = dynamic_cast<juce::AudioParameterFloat*> (parameter);
        choices_[static_cast<std::size_t> (p.param)] = dynamic_cast<juce::AudioParameterChoice*> (parameter);
    }
    for (const auto& p : tkt::pedalParams())
        pedals_.push_back (parameters_.getParameter (text (p.id)));
}

/** To the engine, which passes over what has not changed and keeps each in its range. The macros add to them on the way. */
void PluginProcessor::passParameters() noexcept
{
    presets_.follow();
    const auto& more = presets_.toParams();
    for (const auto& p : tkt::paramTable())
    {
        if (const auto* knob = knobs_[static_cast<std::size_t> (p.param)])          engine_->setParam (p.param, knob->get() + more[static_cast<std::size_t> (p.param)]);
        else if (const auto* choice = choices_[static_cast<std::size_t> (p.param)]) engine_->setParam (p.param, static_cast<float> (choice->getIndex()));
    }

    const auto& all = tkt::pedalParams();
    for (std::size_t i = 0; i < pedals_.size(); ++i)
        engine_->setPedalParam (static_cast<int> (i), juce::jlimit (0.0f, all[i].max(), pedals_[i]->getValue() * all[i].max() + presets_.toPedals()[i]));
}

void PluginProcessor::prepareToPlay (double sampleRate, int maxBlock)
{
    passParameters();
    spare_.assign (static_cast<std::size_t> (juce::jmax (1, maxBlock)), 0.0f);
    keeper_.prepare (sampleRate, maxBlock);
    playing_.prepare (sampleRate);
    startOver();
    setLatencySamples (engine_->latencySamples());
}

void PluginProcessor::reset() { startOver(); }

/** The same performance from its start, with the sound that is chosen now. The player's wheel and pedals stay where
    they are, and a host sends their places only when they move. */
void PluginProcessor::startOver() noexcept
{
    passParameters();
    engine_->reset (seed_);
    playing_.startOver (*engine_);
    for (int i = 0; i < static_cast<int> (standing_.size()); ++i)
        if (const int value = standing_[static_cast<std::size_t> (i)]; value >= 0) play (0, i, value);
}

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

/** Before the parameters are passed on, so that a tied knob is heard in the block in which it turns. */
void PluginProcessor::moveTied (const juce::MidiBuffer& midi) noexcept
{
    for (const auto m : midi)
        if (m.numBytes >= 3 && (m.data[0] & 0xf0) == 0xb0)
            controllers_.moved (m.data[1] & 0x7f, m.data[2] & 0x7f);
}

void PluginProcessor::handleMidi (const juce::MidiBuffer& midi, int numSamples) noexcept
{
    // Reads the raw bytes: a juce::MidiMessage allocates for long messages.
    for (const auto m : midi)
    {
        if (m.numBytes < 2)
            continue;
        const int offset = juce::jlimit (0, juce::jmax (0, numSamples - 1), m.samplePosition);
        const int kind = m.data[0] & 0xf0, a = m.data[1] & 0x7f;
        if (kind == 0xd0)
            engine_->pressure (offset, static_cast<float> (a) / 127.0f);
        if (m.numBytes < 3)
            continue;
        const int b = m.data[2] & 0x7f;

        if (kind == 0x90 && b > 0)
            engine_->noteOn (offset, a, static_cast<float> (b) / 127.0f);
        else if (kind == 0x80 || kind == 0x90)
            engine_->noteOff (offset, a);
        else if (kind == 0xe0)
            engine_->pitchWheel (static_cast<float> ((b << 7) + a - 8192) / 8192.0f * 200.0f, offset); // two semitones
        else if (kind == 0xb0 && ! controllers_.isTied (a))
            play (offset, a, b);
    }
}

void PluginProcessor::takeIn (const juce::MidiBuffer& midi, int numSamples) noexcept
{
    if (isInstrument) moveTied (midi);
    passParameters();
    if (isInstrument)
    {
        playing_.begin (*engine_, static_cast<float> (juce::jmax (0, standing_[1])) / 127.0f);
        handleMidi (midi, numSamples);
    }
}

/** What a controller does that is not tied to anything (CONTRACTS.md, "Playing by hand"). */
void PluginProcessor::play (int offset, int number, int value) noexcept
{
    const float amount = static_cast<float> (value) / 127.0f;
    if (number == 74) number = 2;
    if (number == 1 || number == 2 || number == 11) standing_[static_cast<std::size_t> (number)] = value;
    switch (number)
    {
        case 1:          engine_->modWheel (amount, offset); break;
        case 2:          engine_->pickPosition (offset, amount); break;
        case 11:         engine_->expression (offset, amount); break;
        case 16:         engine_->strumWheel (offset, amount); break;
        case 64:         engine_->sustain (offset, value >= 64); playing_.pedal (value >= 64); break;
        case 120: case 123: engine_->allNotesOff (offset); playing_.pedal (false); break;
        case 121: // all controllers back to rest
            standing_.fill (-1);
            engine_->sustain (offset, false);
            playing_.pedal (false);
            engine_->modWheel (0.0f, offset);
            engine_->pitchWheel (0.0f, offset);
            engine_->pressure (offset, 0.0f);
            engine_->expression (offset, 1.0f);
            if (const auto* knob = knobs_[static_cast<std::size_t> (tkt::ParamId::PickPosition)]) engine_->pickPosition (offset, knob->get());
            break;
        default: break;
    }
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    const int numSamples = audio.getNumSamples();
    const int outputs = getMainBusNumOutputChannels(), inputs = getMainBusNumInputChannels();
    if (outputs < 1 || audio.getNumChannels() < outputs)
        return;

    takeIn (midi, numSamples);
    const juce::ScopeGuard after { [&] { riffs_.place (engine_->riffPosition()); if (isInstrument) playing_.end (*engine_, numSamples); } };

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

juce::AudioProcessorEditor* PluginProcessor::createEditor() { return new ui::Window (*this, boards_, parts()); }

void PluginProcessor::getStateInformation (juce::MemoryBlock& block)
{
    controllers_.publish();
    auto state = parameters_.copyState();
    state.setProperty ("format", 1, nullptr);
    state.setProperty ("seed", static_cast<juce::int64> (seed_.load()), nullptr);
    boards_.save (state);
    presets_.save (state);
    riffs_.save (state);
    if (isInstrument) playing_.save (state);
    ownCabinet_.save (state);
    controllers_.save (state);
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, block);
}

void PluginProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (parameters_.state.getType()))
        return;
    const auto state = juce::ValueTree::fromXml (*xml);
    controllers_.publish(); // a parameter whose move nobody has heard of would not be put back
    if (state.hasProperty ("seed"))
        seed_ = static_cast<juce::uint32> (static_cast<juce::int64> (state.getProperty ("seed")));
    controllers_.load (state);
    parameters_.replaceState (state);
    boards_.load (state);
    presets_.load (state);
    riffs_.load (state);
    if (isInstrument) playing_.load (state);
    ownCabinet_.open (state);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PluginProcessor(); }
