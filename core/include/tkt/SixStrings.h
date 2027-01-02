#pragma once
#include "RiffText.h"

namespace tkt {

/** The same riff for the six-string (Tuning::guitarSix). Not for the audio thread.

    The six lowest strings of the nine become the six strings, an octave up with the same fingers. What a six-string has
    at its own pitch, such as a solo on the thin strings, stays at that pitch, three strings lower. Notes that are held or
    slurred together move together, and a line keeps its steps where it can. Two notes that would need the same string
    at once become one. A riff that has six strings or fewer, and a bass line, come back as they are. */
Riff onSixStrings (const Riff&);

} // namespace tkt
