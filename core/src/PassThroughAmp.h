#pragma once
#include <tkt/Processor.h>

namespace tkt {

/** PLACEHOLDER. Passes the sound through and ignores its only parameter, the drive. */
class PassThroughAmp final : public Processor
{
public:
    void prepare (double, int) override {}
    void reset() noexcept override {}
    void setParam (int, float) noexcept override {}
    void process (float*, float*, int, const Context&) noexcept override {}
    int latencySamples() const noexcept override { return 0; }
};

} // namespace tkt
