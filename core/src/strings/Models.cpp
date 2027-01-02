#include "ModelledStrings.h"
#include <tkt/Models.h>

namespace tkt {

// In the order of guitarKind() and BassHand. The first is the one the others are made as loud as.
static const InstrumentSpec* const guitars[] = { &kTightHumbucker, &kThickHumbucker, &kClearPickup, &kSixBridge, &kSixNeck, &kSixSplit };
static const InstrumentSpec* const basses[] = { &kPickBass, &kFingerBass, &kSlapBass };

std::unique_ptr<StringInstrument> makeGuitar (PickupKind kind) { return std::make_unique<ModelledStrings> (guitars, static_cast<int> (kind)); }
std::unique_ptr<StringInstrument> makeBass (BassHand hand) { return std::make_unique<ModelledStrings> (basses, static_cast<int> (hand)); }

} // namespace tkt
