#include "PassThroughAmp.h"
#include "PlaceholderString.h"
#include <tkt/Engine.h>

namespace tkt {

std::unique_ptr<Engine> createEngine (Engine::Mode mode)
{
    // PLACEHOLDERS: put the real string model and the real amp here.
    std::unique_ptr<StringInstrument> strings;
    if (mode == Engine::Mode::Instrument)
        strings = std::make_unique<PlaceholderString>();

    // Drive goes to the last processor in the chain (Engine::setParam).
    std::vector<std::unique_ptr<Processor>> chain;
    chain.push_back (std::make_unique<PassThroughAmp>());

    return std::make_unique<Engine> (mode, std::move (strings), std::move (chain));
}

} // namespace tkt
