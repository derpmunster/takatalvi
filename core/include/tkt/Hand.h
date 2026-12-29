#pragma once
#include "Performance.h"
#include "Tuning.h"
#include <array>
#include <cstdint>

namespace tkt {

/** What a host can say about one note beyond its key and velocity. The defaults say nothing. */
struct NoteTouch
{
    int id = -1;           ///< names the note for noteOff and bend, at least 128; -1 means its MIDI key
    float palm = 0.0f;     ///< -1 lifts the palm, 0 leaves it to the velocity, 1 is tight
    float position = 0.0f; ///< -1 picks at the bridge, 0 where the knob says, 1 at the neck
    float cents = 0.0f;    ///< where the pitch starts, from the key's own
};

/** The player's hands: chooses strings, keeps to one note per string and one hand position, strums,
    and answers the controllers. Each take's own timing is TakeHumaniser's, not the hand's.

    Everything the user plays goes through here, whatever it was played with. Rules it guarantees:
      - never more than one sounding note on a string;
      - fretted notes held together span at most kMaxStretch frets. A note out of reach moves the
        hand, and the notes it can no longer hold are released first. */
class Hand
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    void setTuning (const Tuning&) noexcept;
    void setPalmDepth (float depth) noexcept { palmDepth_ = depth; }
    void setPickPosition (float position) noexcept { position_ = position; }
    /** On: held keys only finger the chord, and strum() strikes it. */
    void setStrumMode (bool on) noexcept { strumMode_ = on; }

    void noteOn (int offset, int note, float velocity, PerformanceSink&, const NoteTouch& = {}) noexcept;
    /** `id` is the MIDI key, or the id that noteOn was given. */
    void noteOff (int offset, int id, PerformanceSink&) noexcept;
    /** Slides a held note to `cents` from its key's own pitch. Nothing happens if it no longer has a string. */
    void bend (int offset, int id, float cents, PerformanceSink&) noexcept;
    /** Pedal down: a string rings on after its key is let go. Pedal up: those strings are let go. */
    void sustain (int offset, bool down, PerformanceSink&) noexcept;
    /** Pitch wheel, in cents. Bends the notes that are struck from now on. A string that already rings
        stays where it is; bend() is what moves one. */
    void setBend (float cents) noexcept { bend_ = cents; }
    /** Mod wheel, 0 to 1. At 0 velocity alone sets the palm mute, and at 1 every note is tight. */
    void setPalmWheel (float amount) noexcept { palmWheel_ = amount; }

    void allNotesOff (int offset, PerformanceSink&) noexcept;

    /** Keys above the guitar's range, passed to noteOn and noteOff like any other. While an articulation
        key is held, every note is played that way. The two strum keys strike the held chord.
        PERMANENT from the first public release: saved MIDI refers to them. */
    static constexpr int kFirstSwitch = 96;   ///< then Articulation's own order: open, mute, dead, ... scrape
    static constexpr int kStrumDown = 106, kStrumUp = 107;
    static constexpr int kLastSwitch = 119;

    /** Strikes every string that has a held note. `speed` 0 is slow and 1 is fast. */
    void strum (int offset, bool up, float speed, float velocity, float position, PerformanceSink&) noexcept;

    /** A stroke whose string and fret are already chosen: a riff, or a click on the picture. */
    void perform (const Stroke&, PerformanceSink&) noexcept;
    void perform (const Release&, PerformanceSink&) noexcept;

    /** Tells the hand that n samples have gone by. */
    void advance (int n) noexcept { clock_ += n; }

    int fretOn (int string) const noexcept { return strings_[static_cast<std::size_t> (string)].fret; }

private:
    struct Fingered
    {
        int fret = -1;   ///< -1 when nothing is held
        int note = -1;   ///< the id of the note that holds it, or -1
        bool pedal = false; ///< only the sustain pedal keeps it ringing
    };

    int chooseString (int note) const noexcept;
    void makeReach (int offset, int string, int fret, PerformanceSink&) noexcept;
    void let (int offset, int string, PerformanceSink&) noexcept;

    Tuning tuning_ = Tuning::guitarStandard();
    std::array<Fingered, kMaxStrings> strings_ {};
    double sampleRate_ = 48000.0;
    std::int64_t clock_ = 0, lastPick_ = 0;
    bool havePicked_ = false, lastUp_ = false, strumMode_ = false, pedal_ = false;
    int switch_ = -1;           ///< the articulation key held down, or -1
    int switchId_ = -1;         ///< and the id it came with
    int anchor_ = 0;            ///< lowest fret of the last fretted position
    float palmDepth_ = 1.0f, position_ = 0.2f, bend_ = 0.0f, palmWheel_ = 0.0f;
};

} // namespace tkt
