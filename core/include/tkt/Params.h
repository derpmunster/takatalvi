#pragma once
#include <array>
#include <string_view>

namespace tkt {

/** Index into the table below. Internal: may be reordered, because only the text IDs are saved. */
enum class ParamId
{
    OutputGain, InputGain, AmpDrive, PalmDepth, PickPosition,
    GateThreshold, GateRelease, AmpLow, AmpMid, AmpHigh, AmpTight, AmpLevel, CabPosition, CabDistance,
    GuitarLevel, GuitarWidth, BassLevel, BassDrive, BassLow, BassHigh, BassTone, MasterAmount,
    Count
};

inline constexpr int kNumParams = static_cast<int> (ParamId::Count);

struct ParamInfo
{
    ParamId param;
    std::string_view id;     ///< PERMANENT, see Params.cpp
    std::string_view name;   ///< shown to the user, free to change
    std::string_view unit;
    float min, max, def;
    bool instrument, effect; ///< which of the two plugins has it
};

const std::array<ParamInfo, kNumParams>& paramTable() noexcept;
const ParamInfo& paramInfo (ParamId) noexcept;
/** nullptr if there is no such ID. */
const ParamInfo* findParam (std::string_view id) noexcept;

} // namespace tkt
