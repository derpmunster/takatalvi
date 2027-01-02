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
    int technique = -1;    ///< an Articulation, or -1 to leave it to the articulation keys. A hammer-on, a pull-off and
                           ///< a slide go on from the nearest note that is held, on its string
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
    float pickPosition() const noexcept { return position_; }
    float palmDepth() const noexcept { return palmDepth_; }
    /** On: held keys only finger the chord, and strum() strikes it. A note's touch is kept for the strike. */
    void setStrumMode (bool on) noexcept { strumMode_ = on; }
    /** The lowest note of the power chord that strum() plays while nothing is held, until a key comes down. One that
        the instrument has not got stands for the lowest string. What rings is left alone. */
    void setRoot (int note) noexcept { root_ = note; }
    int root() const noexcept { return root_ >= 0 && chooseString (root_, true) >= 0 ? root_ : tuning_.midi[0]; }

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
    /** Lets go of what keys, the pedal and strums hold, and leaves what perform() has struck. */
    void leave (int offset, PerformanceSink&) noexcept;
    /** Goes on where another instrument's hand leaves off: the wheels, the pedal, the pick, the strum mode and the last
        root, octaves away if this instrument has not got it. Before that one lets go. */
    void takeOver (const Hand&) noexcept;

    /** Keys above the guitar's range, passed to noteOn and noteOff like any other. While an articulation
        key is held, every note is played that way. The two strum keys strike the held chord. If nothing is
        held, they strike a power chord, which rings for as long as the strum key is down.
        PERMANENT from the first public release: saved MIDI refers to them. */
    static constexpr int kFirstSwitch = 96;   ///< then Articulation's own order: open, mute, dead, ... scrape
    static constexpr int kStrumDown = 106, kStrumUp = 107;
    static constexpr int kKill = 108;         ///< holds the guitar's kill switch down. The Engine takes it; a hand does not know it
    static constexpr int kLastSwitch = 119;

    /** Strikes every string that has a held note, or a power chord on the last root if there is none: the lowest
        note that was held last, at first the lowest string. It is root, fifth and octave, and on a bass, which has six
        strings at most and lies lower than a six-string guitar, root and fifth. `speed` 0 is slow and 1 is fast. `palm` below 0
        leaves the mute to the mod wheel. */
    void strum (int offset, bool up, float speed, float velocity, float position, PerformanceSink&, float palm = -1.0f) noexcept;
    /** Lets go of a power chord that a strum struck by itself. Before that it rings until another note comes. */
    void endStrum (int offset, PerformanceSink&) noexcept;

    /** One note at a time, for a bass that follows a guitar: lets go of what sounds and strikes `note` where it
        lies best, with strokes up and down of its own. A note under the instrument comes octaves higher, and
        one over it octaves lower. Returns the string, or -1. */
    int follow (const Stroke& how, int note, PerformanceSink&) noexcept;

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
        bool alone = false; ///< part of a power chord that a strum struck without any key
        float palm = 0, position = 0, cents = 0; ///< the note's own touch, for when it is struck again
        int technique = -1;
    };

    /** `alone`: as if nothing else were held. */
    int chooseString (int note, bool alone = false) const noexcept;
    int heldNear (int note) const noexcept; ///< the held string that has it, with the finger nearest to it, or -1
    bool nextUp (std::int64_t now) noexcept;
    void fingerPowerChord() noexcept;
    void foldRoot() noexcept;
    bool ringsAlone() const noexcept;
    void makeReach (int offset, int string, int fret, PerformanceSink&) noexcept;
    void let (int offset, int string, PerformanceSink&) noexcept;

    Tuning tuning_ = Tuning::guitarStandard();
    std::array<Fingered, kMaxStrings> strings_ {};
    double sampleRate_ = 48000.0;
    std::int64_t clock_ = 0, lastPick_ = 0;
    bool havePicked_ = false, lastUp_ = false, strumMode_ = false, pedal_ = false;
    int strumId_ = -1;          ///< the strum key that struck it, or -1
    int root_ = -1;             ///< the lowest note held when a key last came down, or -1
    int switch_ = -1;           ///< the articulation key held down, or -1
    int switchId_ = -1;         ///< and the id it came with
    int anchor_ = 0;            ///< lowest fret of the last fretted position
    float palmDepth_ = 1.0f, position_ = 0.2f, bend_ = 0.0f, palmWheel_ = 0.0f;
};

} // namespace tkt
