#include <tkt/Models.h>
#include <algorithm>

namespace tkt {
namespace {

/** Silence, until the real one is here. */
class NoMachine final : public MachineLayer
{
public:
    void prepare (double, int) override {}
    void reset (std::uint64_t) noexcept override {}
    void setTuning (const Tuning&) noexcept override {}
    void stroke (const Stroke&) noexcept override {}
    void release (const Release&) noexcept override {}
    void process (float* mono, int n) noexcept override { std::fill_n (mono, n, 0.0f); }
    void setParam (int, float) noexcept override {}
};

} // namespace

std::unique_ptr<MachineLayer> makeMachine() { return std::make_unique<NoMachine>(); }

} // namespace tkt
