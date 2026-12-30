// Plays the stand-in FL Studio's notes through the VST3, with the project that the native plugin saved, and
// compares the two.
//
//   tkt_fl_vst3_path <file in plugin.vst3> <generator|effect> <work folder>
#include "Script.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>

namespace {
/** The song of the stand-in FL Studio: its tempo, and standing still. */
struct Song final : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (script::kTempo);
        p.setPpqPosition (0.0);
        p.setIsPlaying (false);
        return p;
    }
};
}

int main (int argc, char** argv)
{
    if (argc < 4) return 2;
    const juce::ScopedJuceInitialiser_GUI gui;
    const bool generator = juce::String (argv[2]) == "generator";
    const std::string work = argv[3];
    const auto fail = [] (const juce::String& why) { std::cout << "FAIL  " << why << std::endl; return 1; };

    // Given the file inside the bundle, because CMake knows only that one on every system.
    auto bundle = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[1]));
    while (! bundle.isRoot() && ! (bundle.hasFileExtension ("vst3") && bundle.isDirectory())) bundle = bundle.getParentDirectory();

    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, bundle.getFullPathName());
    if (found.isEmpty()) return fail ("no VST3 there");
    juce::String error;
    const auto plugin = format.createInstanceFromDescription (*found[0], script::kRate, 480, error);
    if (plugin == nullptr) return fail (error);

    // FL's project is a mark of four letters, the size, and then what getStateInformation() gives. A VST3 host
    // wraps the same bytes in its own way.
    const auto project = script::load (work + "/fl.state");
    if (project.size() < 9) return fail ("no project from the native plugin");
    juce::XmlElement xml ("VST3PluginState");
    xml.createNewChildElement ("IComponent")->addTextElement (juce::MemoryBlock (project.data() + 8, project.size() - 8).toBase64Encoding());
    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary (xml, state);
    plugin->setStateInformation (state.getData(), static_cast<int> (state.getSize()));

    Song song;
    plugin->setPlayHead (&song);
    plugin->enableAllBuses();
    plugin->setRateAndBufferSizeDetails (script::kRate, 480);
    plugin->prepareToPlay (script::kRate, 480);

    const auto wanted = script::load (work + "/fl.f32");
    const auto* native = reinterpret_cast<const float*> (wanted.data());
    if (wanted.size() != 2 * script::kLength * sizeof (float)) return fail ("no sound from the native plugin");
    const auto notes = script::notes();
    const auto moves = script::controllers();
    const auto guitar = script::guitar();
    double loudest = 0, energy = 0, worst = 0, difference = 0;
    int equal = 0;
    juce::AudioBuffer<float> audio (juce::jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()), 480);
    for (int at = 0; at < script::kLength; at += 480)
    {
        juce::MidiBuffer midi;
        audio.clear();
        if (generator)
        {
            for (const auto& m : moves)
                if (m.at >= at && m.at < at + 480)
                    midi.addEvent (m.number == script::kPressure ? juce::MidiMessage::channelPressureChange (1, m.value) : juce::MidiMessage::controllerEvent (1, m.number, m.value), m.at - at);
            for (const auto& n : notes)
                if (const int end = n.at + n.length - at; end >= 0 && end < 480) midi.addEvent (juce::MidiMessage::noteOff (1, n.key), end);
            for (const auto& n : notes)
                if (n.at >= at && n.at < at + 480) midi.addEvent (juce::MidiMessage::noteOn (1, n.key, static_cast<juce::uint8> (n.velocity)), n.at - at);
        }
        else
            for (int c = 0; c < 2; ++c) audio.copyFrom (c, 0, guitar.data() + at, 480);
        plugin->processBlock (audio, midi);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 480; ++i)
            {
                const double a = static_cast<double> (audio.getSample (c, i)), b = static_cast<double> (native[c * script::kLength + at + i]);
                loudest = juce::jmax (loudest, std::abs (a));
                worst = juce::jmax (worst, std::abs (a - b));
                energy += a * a;
                difference += (a - b) * (a - b);
                equal += juce::exactlyEqual (a, b) ? 1 : 0;
            }
    }

    const auto db = [] (double x) { return x > 0 ? juce::String (20 * std::log10 (x), 1) + " dB" : juce::String ("nothing"); };
    std::cout << "      12 s, " << (generator ? notes.size() : 0) << " notes, " << (generator ? moves.size() : 0) << " moves of controllers. The VST3 peaks at " << db (loudest) << " full scale. Largest difference: " << db (worst)
              << ". Difference to sound in all: " << db (std::sqrt (difference / juce::jmax (energy, 1e-20))) << ". "
              << 100.0 * equal / (2.0 * script::kLength) << " % of the samples are the same number" << std::endl;
    if (loudest < 0.05) return fail ("the VST3 is silent");
    if (worst > 1e-5) return fail ("the native plugin and the VST3 sound different"); // -100 dBFS
    plugin->setPlayHead (nullptr);
    std::cout << "PASS  the native plugin and the VST3 sound the same" << std::endl;
    return 0;
}
