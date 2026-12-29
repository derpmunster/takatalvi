#include <tkt/Params.h>

namespace tkt {

// PERMANENT IDs. Saved projects, automation and presets refer to the text in the second column.
// Never change or reuse one, not even for a parameter that has been removed. A range is part of
// the promise too, because hosts store automation as 0 to 1. Add new parameters freely.
//
// Reserved for pedals, so that the scheme is fixed before the first one exists:
//   ped_<type>_<copy>_<knob>, e.g. ped_routa_1_threshold. Copy is 1 or 2.
static constexpr std::array<ParamInfo, kNumParams> table { {
    { ParamId::OutputGain,   "output_gain",   "Output",        "dB", -60.0f, 12.0f, 0.0f, true,  true },
    { ParamId::InputGain,    "input_gain",    "Input",         "dB", -24.0f, 24.0f, 0.0f, false, true },
    { ParamId::AmpDrive,     "amp_drive",     "Drive",         "",     0.0f,  1.0f, 0.5f, true,  true },
    { ParamId::PalmDepth,    "palm_depth",    "Palm mute",     "",     0.0f,  1.0f, 1.0f, true,  false },
    { ParamId::PickPosition, "pick_position", "Pick position", "",     0.0f,  1.0f, 0.2f, true,  false },
} };

const std::array<ParamInfo, kNumParams>& paramTable() noexcept { return table; }

const ParamInfo& paramInfo (ParamId p) noexcept
{
    for (const auto& info : table)
        if (info.param == p)
            return info;
    return table[0];
}

const ParamInfo* findParam (std::string_view id) noexcept
{
    for (const auto& info : table)
        if (info.id == id)
            return &info;
    return nullptr;
}

} // namespace tkt
