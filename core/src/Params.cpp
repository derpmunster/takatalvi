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
    { ParamId::AmpDrive,     "amp_drive",     "Drive",         "",     0.0f,  1.0f, 0.6f, true,  true },
    { ParamId::PalmDepth,    "palm_depth",    "Palm mute",     "",     0.0f,  1.0f, 1.0f, true,  false },
    { ParamId::PickPosition, "pick_position", "Pick position", "",     0.0f,  1.0f, 0.2f, true,  false },
    { ParamId::GateThreshold, "gate_threshold", "Gate",          "",   0.0f, 1.0f, 0.5f, true, true },
    { ParamId::GateRelease,  "gate_release",  "Gate release",  "",     0.0f,  1.0f, 0.5f, true,  true },
    { ParamId::AmpLow,       "amp_low",       "Low",           "",     0.0f,  1.0f, 0.5f, true,  true },
    { ParamId::AmpMid,       "amp_mid",       "Mid",           "",     0.0f,  1.0f, 0.5f, true,  true },
    { ParamId::AmpHigh,      "amp_high",      "High",          "",     0.0f,  1.0f, 0.5f, true,  true },
    { ParamId::AmpTight,     "amp_tight",     "Tight",         "",     0.0f,  1.0f, 0.5f, true,  true },
    { ParamId::AmpLevel,     "amp_level",     "Amp level",     "",     0.0f,  1.0f, 0.5f, true,  true },
    { ParamId::CabPosition,  "cab_position",  "Mic position",  "",     0.0f,  1.0f, 0.3f, true,  true },
    { ParamId::CabDistance,  "cab_distance",  "Mic distance",  "",     0.0f,  1.0f, 0.25f, true,  true },
    { ParamId::GuitarLevel,  "guitar_level",  "Guitars",       "dB", -60.0f, 12.0f, 0.0f, true,  false },
    { ParamId::GuitarWidth,  "guitar_width",  "Width",         "",     0.0f,  1.0f, 1.0f, true,  false },
    { ParamId::BassLevel,    "bass_level",    "Bass",          "dB", -60.0f, 12.0f, 0.0f, true,  false },
    { ParamId::BassDrive,    "bass_drive",    "Bass drive",    "",     0.0f,  1.0f, 0.6f, true,  false },
    { ParamId::BassLow,      "bass_low",      "Bass low part", "",     0.0f,  1.0f, 0.5f, true,  false },
    { ParamId::BassHigh,     "bass_high",     "Bass high part", "",    0.0f,  1.0f, 0.5f, true,  false },
    { ParamId::BassTone,     "bass_tone",     "Bass tone",     "",     0.0f,  1.0f, 0.5f, true,  false },
    { ParamId::MasterAmount, "master_amount", "Master",        "",     0.0f,  1.0f, 0.5f, true,  false },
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
