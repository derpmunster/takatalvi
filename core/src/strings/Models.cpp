#include "ModelledStrings.h"
#include <tkt/Models.h>

namespace tkt {

// ThickHumbucker and Clear are the tight humbucker until their pickups are fitted, and Finger is the pick.
std::unique_ptr<StringInstrument> makeGuitar (PickupKind) { return std::make_unique<ModelledStrings> (kTightHumbucker); }
std::unique_ptr<StringInstrument> makeBass (BassHand) { return std::make_unique<ModelledStrings> (kPickBass); }

} // namespace tkt
