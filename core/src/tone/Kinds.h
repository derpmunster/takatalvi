#pragma once
#include <tkt/Processor.h>
#include <memory>

namespace tkt::tone {

// One file each. Models.h names the ones that are for everyone, and Kinds.cpp picks.
std::unique_ptr<Processor> makeCleanAmp();
std::unique_ptr<Processor> makeCrunchAmp();
std::unique_ptr<Processor> makeModernAmp();
std::unique_ptr<Processor> makeCleanBassRig();

} // namespace tkt::tone
