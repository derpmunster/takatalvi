#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <tkt/Pedals.h>

/** What the window knows of the pedalboards. PluginProcessor implements it; a sketch or a test may too.
    Window thread only. Sends a change message whenever an order changes, whoever changed it. */
class BoardModel : public juce::ChangeBroadcaster
{
public:
    ~BoardModel() override = default;

    /** The instrument has a guitar board and a bass board, the effect has only the guitar board. */
    virtual bool hasBoard (tkt::BoardKind) const = 0;
    virtual tkt::BoardOrder order (tkt::BoardKind) const = 0;

    /** One step of undo. Orders that break a rule (a pedal twice, more than 12) are refused with false.
        A pedal that stands on the other board moves here. */
    virtual bool setOrder (tkt::BoardKind, const tkt::BoardOrder&) = 0;

    virtual bool canUndo() const = 0;
    virtual bool canRedo() const = 0;
    virtual void undo() = 0;
    virtual void redo() = 0;

    /** Knobs, switches and on/off: `ped_<type>_<copy>_<knob>`, `..._mode`, `..._on`. */
    virtual juce::AudioProcessorValueTreeState& parameters() = 0;
};
