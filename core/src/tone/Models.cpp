#include "../PassThroughAmp.h"
#include <tkt/Models.h>

namespace tkt {
// PLACEHOLDERS
std::unique_ptr<Processor> makeGate() { return std::make_unique<PassThroughAmp>(); }
std::unique_ptr<Processor> makeIndustrialAmp() { return std::make_unique<PassThroughAmp>(); }
std::unique_ptr<Processor> makeGuitarCabinet() { return std::make_unique<PassThroughAmp>(); }
std::unique_ptr<Processor> makeDrivenBassRig() { return std::make_unique<PassThroughAmp>(); }
std::unique_ptr<Processor> makeMaster() { return std::make_unique<PassThroughAmp>(); }
} // namespace tkt
