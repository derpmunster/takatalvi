#include <tkt/Models.h>

namespace tkt {

// Every kind is the first one until its own model is here, and the user's own cabinet is the modelled one.
std::unique_ptr<Processor> makeGuitarAmp (AmpKind) { return makeIndustrialAmp(); }
std::unique_ptr<Processor> makeBassRig (BassRigKind) { return makeDrivenBassRig(); }
std::unique_ptr<Processor> makeImpulseCabinet (const Impulse&) { return makeGuitarCabinet(); }

} // namespace tkt
