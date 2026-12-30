#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <tkt/ControllerText.h>
#include <vector>

/** What the window knows of the controllers that move parameters. PluginProcessor implements it; a sketch or a test
    may too. Window thread only. Sends a change message whenever a tie comes or goes, whoever changed it, and when
    learning begins or ends.

    A tied controller moves its parameters and nothing else: the mod wheel, once it is tied to the drive, is no palm
    any more. Controllers 120 to 127 are the channel's own and cannot be tied. */
class ControllerModel : public juce::ChangeBroadcaster
{
public:
    ~ControllerModel() override = default;

    /** False in the effect, which gets no MIDI: show no "learn" there. */
    virtual bool available() const = 0;

    /** By controller. One for each parameter at most; a controller may have several. */
    virtual std::vector<tkt::ControllerTie> ties() const = 0;
    /** In the parameter's own unit, and the wrong way round if you like. Takes the place of the tie that the
        parameter had. False if there is no such parameter or controller. */
    virtual bool tie (const tkt::ControllerTie&) = 0;
    virtual void untie (const juce::String& parameterID) = 0;

    /** The next controller that moves is tied to this parameter, over its whole range. */
    virtual void learn (const juce::String& parameterID) = 0;
    virtual void stopLearning() = 0;
    /** The parameter that waits for its controller, or an empty text. */
    virtual juce::String learning() const = 0;

    /** All ties as the small text of tkt/ControllerText.h, to save as a file. */
    virtual juce::String text (const juce::String& name) const = 0;
    /** Takes the place of all ties. Gives back what is wrong with it, one line each, and then nothing has changed. */
    virtual juce::String setText (const juce::String&) = 0;
};
