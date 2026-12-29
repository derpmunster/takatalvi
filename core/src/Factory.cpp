#include <tkt/Engine.h>
#include <tkt/Models.h>

namespace tkt {

static Engine::GuitarChain guitarChain() { return { makeGate(), makeIndustrialAmp(), makeGuitarCabinet() }; }

std::unique_ptr<Engine> createEngine (Engine::Mode mode)
{
    if (mode == Engine::Mode::Effect)
        return std::make_unique<Engine> (guitarChain());

    Engine::Models m;
    m.guitarLeft = makeGuitar (PickupKind::TightHumbucker);
    m.guitarRight = makeGuitar (PickupKind::TightHumbucker);
    m.bass = makeBass (BassHand::Pick);
    m.left = guitarChain();
    m.right = guitarChain();
    m.bassRig = makeDrivenBassRig();
    m.master = makeMaster();
    return std::make_unique<Engine> (std::move (m));
}

} // namespace tkt
