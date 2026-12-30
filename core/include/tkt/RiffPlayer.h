#pragma once
#include "Performance.h"
#include "RiffText.h"
#include <memory>

namespace tkt {

/** Plays a riff while one key is held, in time with the song, as strokes and releases for the hands.

    What it plays is a Program, made off the audio thread from a riff and, if there is one, its bass line. The
    audio thread only reads it, and the owner keeps it alive for as long as it is in use.

    Rules it keeps:
      - the riff starts on its first beat at the key, and goes on at the song's tempo, also when that changes.
        While the song plays, the riff's place is counted in the song's beats, so it cannot drift;
      - the same strokes at the same times at any block size and any sample rate;
      - it goes round until the key is let go, and then every string it struck is released;
      - another key plays it transposed: every fret moves by the difference between that key and the riff's root,
        and by an octave where the fingerboard ends. The ninth string's open notes become fretted ones;
      - a new key while one is held starts it again from there, on the next sample. The last key held counts. */
class RiffPlayer
{
public:
    class Program; ///< RiffPlayer.cpp knows what is in it

    struct ProgramDeleter { void operator() (const Program*) const noexcept; };
    using ProgramPtr = std::unique_ptr<const Program, ProgramDeleter>;
    /** Not for the audio thread. Tunings are those of the instruments that will play it. */
    static ProgramPtr compile (const Riff& guitar, const Riff* bass, const Tuning& guitarTuning, const Tuning& bassTuning);

    RiffPlayer();
    ~RiffPlayer();
    RiffPlayer (const RiffPlayer&) = delete;
    RiffPlayer& operator= (const RiffPlayer&) = delete;

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    /** Nothing, or another program: what sounds is released at the start of the next process(), and a held key
        plays the new one from its first beat. */
    void use (const Program*) noexcept;

    void keyDown (int offset, int note, float velocity) noexcept; ///< velocity scales the accents a little, 1 leaves them
    void keyUp (int offset, int note) noexcept;
    void allKeysUp (int offset) noexcept;
    bool isPlaying() const noexcept;
    /** In beats of the riff's metre, for the window. Negative while it does not play. */
    double position() const noexcept;

    /** Gives every stroke and release of the next n samples, in order, with its offset from the first of them.
        `beat` is the song's place at the first sample, in quarter notes; it counts only while `playing`. */
    void process (int n, double bpm, double beat, bool playing, float pickPosition, PerformanceSink& guitar, PerformanceSink& bass) noexcept;

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace tkt
