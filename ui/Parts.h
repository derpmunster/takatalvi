#pragma once
#include "BoardModel.h"
#include "ControllerModel.h"
#include <juce_events/juce_events.h>
#include <tkt/Engine.h>
#include <tkt/RiffText.h>
#include <array>

/** What the window asks of the plugin behind it. The plugin implements these; a test or a sketch may too. All of it is
    for the window thread. */
namespace ui {

/** The hands in the window, and what sounds. */
class PlayModel
{
public:
    /** One string of the guitar on screen, or of the bass. */
    struct Sounding
    {
        std::uint32_t strokes = 0;  ///< goes up by one with every stroke, so that each of them can be shown
        bool rings = false;         ///< until it is damped
        int fret = 0;
        float velocity = 0, palm = 0; ///< 0 to 1 each
        float bendCents = 0;
    };

    virtual ~PlayModel() = default;

    /** The lowest note of the power chord that a strum plays while no key is held. */
    virtual void setRoot (int note) = 0;
    virtual int root() const = 0;
    /** The chord that is held on the keys, or a power chord on root(), which then rings until endStrum(). `position` and
        `palm` below 0 leave them to the knob and the wheel. False if nobody plays: the host has stopped the sound. */
    virtual bool strum (bool up, float speed, float velocity, float position = -1.0f, float palm = -1.0f) = 0;
    virtual void endStrum() = 0;
    /** One string on a fret, which rings until letGo(). */
    virtual bool strike (const tkt::Stroke&) = 0;
    virtual void letGo (int string) = 0;

    /** What sounds now, of the guitar or the bass. Reads what the audio thread has left, without waiting. */
    virtual Sounding sounding (tkt::Part, int string) const = 0;
    virtual tkt::Tuning tuning (tkt::Part) const = 0;
};

/** The riffs that come with the plugin. Sends a change message when another one is chosen. */
class RiffModel : public juce::ChangeBroadcaster
{
public:
    ~RiffModel() override = default;
    virtual int count() const = 0;
    virtual const tkt::Riff& guitar (int) const = 0;
    virtual const tkt::Riff* bass (int) const = 0;    ///< or nothing
    virtual int chosen() const = 0;                   ///< -1 for none
    virtual void choose (int) = 0;                    ///< with one step of undo in the host's project
    /** Holds and lets go the riff key that plays it as it was written. */
    virtual void hold (bool) = 0;
    /** In beats of the riff's metre while a key holds it, or negative. */
    virtual double position() const = 0;
};

/** The user's own recording of a cabinet. Sends a change message when there is another one. */
class CabinetModel : public juce::ChangeBroadcaster
{
public:
    ~CabinetModel() override = default;
    virtual juce::String load (const juce::File&) = 0; ///< what is wrong with it, or nothing
    virtual void clear() = 0;
    virtual bool exists() const = 0;
    virtual juce::String name() const = 0;
};

/** What a plugin has. What it has not is nullptr: the effect has no strings and no riffs. */
struct Parts
{
    PlayModel* play = nullptr;
    RiffModel* riffs = nullptr;
    CabinetModel* cabinet = nullptr;
    ControllerModel* controllers = nullptr;
};

} // namespace ui
