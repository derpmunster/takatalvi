#include "Kinds.h"
#include <tkt/Models.h>

namespace tkt {

std::unique_ptr<Processor> makeGuitarAmp (AmpKind kind)
{
    switch (kind)
    {
        case AmpKind::Clean: return tone::makeCleanAmp();
        case AmpKind::Crunch: return tone::makeCrunchAmp();
        case AmpKind::Modern: return tone::makeModernAmp();
        case AmpKind::Industrial: break;
    }
    return makeIndustrialAmp();
}
std::unique_ptr<Processor> makeBassRig (BassRigKind kind) { return kind == BassRigKind::Clean ? tone::makeCleanBassRig() : makeDrivenBassRig(); }

// The user's own cabinet is the modelled one until its own model is here.
std::unique_ptr<Processor> makeImpulseCabinet (const Impulse&) { return makeGuitarCabinet(); }

} // namespace tkt
