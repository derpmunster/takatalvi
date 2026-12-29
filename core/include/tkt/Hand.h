#pragma once
#include "Performance.h"
#include "Tuning.h"
#include <array>
#include <cstdint>

namespace tkt {

/** The player's hands. SKELETON: it chooses strings, keeps to one note per string and one hand
    position, and strums. Human timing, legato, key switches, pitch wheel and sustain come later.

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

    void noteOn (int offset, int note, float velocity, PerformanceSink&) noexcept;
    void noteOff (int offset, int note, PerformanceSink&) noexcept;
    void allNotesOff (int offset, PerformanceSink&) noexcept;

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
        int note = -1;   ///< the MIDI key that holds it, or -1
    };

    int chooseString (int note) const noexcept;
    void makeReach (int offset, int string, int fret, PerformanceSink&) noexcept;
    void let (int offset, int string, PerformanceSink&) noexcept;

    Tuning tuning_ = Tuning::guitarStandard();
    std::array<Fingered, kMaxStrings> strings_ {};
    double sampleRate_ = 48000.0;
    std::int64_t clock_ = 0, lastPick_ = 0;
    bool havePicked_ = false, lastUp_ = false, strumMode_ = false;
    int anchor_ = 0;            ///< lowest fret of the last fretted position
    float palmDepth_ = 1.0f, position_ = 0.2f;
};

} // namespace tkt
