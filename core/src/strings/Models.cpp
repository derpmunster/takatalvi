#include "../PlaceholderString.h"
#include <tkt/Models.h>

namespace tkt {
// PLACEHOLDERS
std::unique_ptr<StringInstrument> makeGuitar (PickupKind) { return std::make_unique<PlaceholderString>(); }
std::unique_ptr<StringInstrument> makeBass (BassHand) { return std::make_unique<PlaceholderString>(); }
} // namespace tkt
