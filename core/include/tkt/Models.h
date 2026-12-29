#pragma once
#include "Processor.h"
#include "StringInstrument.h"
#include <memory>

namespace tkt {

/** Every sound model, by name. The Engine is wired from these and never names a class. */

// core/src/strings/ (string engineer)
enum class PickupKind { TightHumbucker, ThickHumbucker, Clear };
enum class BassHand { Pick, Finger };
std::unique_ptr<StringInstrument> makeGuitar (PickupKind);
std::unique_ptr<StringInstrument> makeBass (BassHand);

// core/src/tone/ (tone engineer). Parameter indices are listed beside each model.
/** Stereo in, stereo out. 0 threshold, 1 hold and release. Listens to Context::clean. */
std::unique_ptr<Processor> makeGate();
/** 0 drive, 1 low, 2 mid, 3 high, 4 tight, 5 level. Neutral at 0.5 except drive and tight. */
std::unique_ptr<Processor> makeIndustrialAmp();
/** 0 microphone position (centre to edge), 1 distance. */
std::unique_ptr<Processor> makeGuitarCabinet();
/** The whole driven bass: split near 130 Hz, clean compressed low part, driven upper part, cabinet.
    0 drive, 1 low level, 2 high level, 3 tone. */
std::unique_ptr<Processor> makeDrivenBassRig();
/** Glue for the full mix: compression and a true-peak ceiling of -1 dBTP. 0 amount. */
std::unique_ptr<Processor> makeMaster();

} // namespace tkt
