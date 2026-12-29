#include "../PassThroughAmp.h"
#include <tkt/Pedals.h>

namespace tkt {
std::unique_ptr<Processor> makeRevontuli() { return std::make_unique<PassThroughAmp>(); } // PLACEHOLDER
} // namespace tkt
