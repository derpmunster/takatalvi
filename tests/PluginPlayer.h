#pragma once
#include "AllocationCounter.h"
#include <PluginProcessor.h>
#include <tkt/BoardText.h>

// What the tests of the plugins share: one that plays, and its state.

inline constexpr bool isInstrument = tkt::Engine::Mode::TKT_ENGINE_MODE == tkt::Engine::Mode::Instrument;

/** In the parameter's own unit. */
inline float valueOf (const juce::AudioProcessorParameter* p) { return dynamic_cast<const juce::RangedAudioParameter*> (p)->convertFrom0to1 (p->getValue()); }
inline juce::MemoryBlock stateOf (PluginProcessor& p) { juce::MemoryBlock state; p.getStateInformation (state); return state; }
inline void open (PluginProcessor& p, const juce::MemoryBlock& state) { p.setStateInformation (state.getData(), static_cast<int> (state.getSize())); }

inline tkt::BoardOrder boardOf (const char* text)
{
    std::string why;
    return tkt::parseBoard (text, why).value();
}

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

inline double level (const std::vector<float>& x, std::size_t from = 0)
{
    double e = 0;
    for (std::size_t i = from; i < x.size(); ++i) e += static_cast<double> (x[i]) * static_cast<double> (x[i]);
    return 10 * std::log10 (e / static_cast<double> (x.size() - from) + 1e-20);
}

inline juce::MidiMessage cc (int number, int value) { return juce::MidiMessage::controllerEvent (1, number, value); }
