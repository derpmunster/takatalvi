#include <tkt/Engine.h>
#include <tkt/Models.h>
#include <utility>

namespace tkt {

static Engine::GuitarChain guitarChain (bool withMachine)
{
    Engine::GuitarChain c;
    c.gate = makeGate();
    for (const auto kind : { AmpKind::Clean, AmpKind::Crunch, AmpKind::Modern, AmpKind::Industrial }) c.amp.add (makeGuitarAmp (kind));
    for (int i = 0; i < kOwnCabinet; ++i) c.cabinet.add (makeGuitarCabinet());
    if (withMachine) c.machine = makeMachine();
    return c;
}

std::unique_ptr<Engine> createEngine (Engine::Mode mode)
{
    if (mode == Engine::Mode::Effect)
        return std::make_unique<Engine> (guitarChain (false));

    Engine::Models m;
    for (auto* strings : { &m.guitarLeft, &m.guitarRight, &m.guitarInnerLeft, &m.guitarInnerRight }) *strings = makeGuitar (PickupKind::TightHumbucker);
    for (auto* chain : { &m.left, &m.right, &m.innerLeft, &m.innerRight }) *chain = guitarChain (true);
    m.bass = makeBass (BassHand::Pick);
    for (const auto kind : { BassRigKind::Clean, BassRigKind::Driven }) m.bassRig.add (makeBassRig (kind));
    m.master = makeMaster();
    return std::make_unique<Engine> (std::move (m));
}

} // namespace tkt
