#pragma once
#include "RiffText.h"
#include <cstdint>
#include <string>
#include <vector>

namespace tkt {

// A riff as MIDI. Not for the audio thread.

inline constexpr int kMidiTicks = 960; ///< to a quarter note

struct MidiEvent
{
    enum class What : std::uint8_t { NoteOn, NoteOff, ModWheel, PitchWheel };
    What what = What::NoteOn;
    int tick = 0;      ///< from the riff's first beat
    int key = 0;       ///< of a note. From Hand::kFirstSwitch up it is an articulation key, and Hand::kKill is the kill switch
    int value = 0;     ///< velocity 1 to 127, mod wheel 0 to 127, pitch wheel 0 to 16383 with 8192 at rest
    float palm = 0;    ///< NoteTouch::palm, which a file cannot hold
    int technique = 0; ///< in a Roll, NoteTouch::technique: 0 is a plain note
};

struct RiffMidi
{
    std::string name;
    double bpm = 120;  ///< quarter notes per minute
    int beatsPerBar = 4, beatUnit = 4;
    int length = 0;    ///< in ticks
    std::vector<MidiEvent> events; ///< in the order in which they have to be played
};

enum class RiffCarrier
{
    File,              ///< notes and the two wheels, which every host can keep
    Touch,             ///< a host that keeps a NoteTouch for every note
    Roll               ///< the same with a technique for every note, and without wheels, as in FL Studio's piano roll:
                       ///< no articulation keys, and a bend is a plain note where it ends
};

/** A riff as notes that sound like it when they are played into the instrument at its tempo, with the palm knob at its
    default. What Hand makes of a note has the same time, length, pitch, technique and bend.

    Force and palm are both read from the velocity, and the mod wheel can only press harder. A note that is looser than
    its velocity allows is therefore struck a little harder in a File, which is heard less than a tighter palm. A Touch
    and a Roll say both as they are.

    Notes cannot say:
      - the string, where a pitch lies on several: Hand takes the cheapest;
      - so a slide, hammer or pull keeps its string only where there is no other: elsewhere it is picked;
      - and a harmonic touched on another string would sound another note: it goes out as an open note of its pitch;
      - strokes up or down: Hand alternates fast notes and strikes slow ones down;
      - a palm together with a technique, other than a plain mute;
      - a bend wider than the wheel's two semitones: it starts closer to where it ends;
      - two techniques, bends or places of the mod wheel at the same moment. Mixed ones are plain and not bent, but end
        on their pitch;
      - two notes of one pitch at a time.

    The kill switch is its key, held, in all three.

    A bass line becomes plain notes for any bass, because notes that are played into this instrument reach only its
    guitars. */
RiffMidi riffToMidi (const Riff&, RiffCarrier = RiffCarrier::File);

/** The bytes of a standard MIDI file with one track, which every host puts down as one clip. */
std::vector<std::uint8_t> writeMidiFile (const RiffMidi&);

} // namespace tkt
