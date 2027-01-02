#include <tkt/Params.h>
#include <algorithm>
#include <cmath>

namespace tkt {

// PERMANENT IDs. Saved projects, automation and presets refer to the text in the second column.
// Never change or reuse one, not even for a parameter that has been removed. A range is part of
// the promise too, because hosts store automation as 0 to 1. Add new parameters freely.
//
// The order of a parameter's choices is part of the promise as well: they are saved as numbers from 0.
// A new amp or cabinet takes the first spare place, after all that are there, "Own" too: it gets a name, and `steps`
// goes up by one. The range and the number of places never change.
//
// Names that begin with ped_ belong to the pedals, see PedalParams.h.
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
    { ParamId::GuitarPickup, "guitar_pickup", "Pickup",        "",     0.0f,  2.0f, 0.0f, true,  false, 3, { "Tight", "Thick", "Clear" }, 3 },
    { ParamId::GuitarTakes,  "guitar_takes",  "Takes",         "",     0.0f,  2.0f, 1.0f, true,  false, 3, { "One", "Two", "Four" }, 3 },
    { ParamId::AmpModel,     "amp_model",     "Amp",           "",     0.0f, kChoicePlaces - 1, 3.0f, true, true, 4, { "Clean", "Crunch", "Modern", "Industrial" }, 3, kChoicePlaces },
    { ParamId::CabModel,     "cab_model",     "Cabinet",       "",     0.0f, kChoicePlaces - 1, 0.0f, true, true, 6, { "Closed four", "Open two", "Boxy", "Old four", "Fifteens", "Own" }, 3, kChoicePlaces },
    { ParamId::StrumMode,    "strum_mode",    "Strum mode",    "",     0.0f,  1.0f, 0.0f, true,  false, 2, { "Off", "On" }, 3 },
    { ParamId::BassHand,     "bass_hand",     "Bass hand",     "",     0.0f,  2.0f, 0.0f, true,  false, 3, { "Pick", "Finger", "Slap" }, 3 },
    { ParamId::BassAmp,      "bass_amp",      "Bass amp",      "",     0.0f,  1.0f, 1.0f, true,  false, 2, { "Clean", "Driven" }, 3 },
    { ParamId::BassLock,     "bass_lock",     "Lock to guitar", "",    0.0f,  1.0f, 0.0f, true,  false, 2, { "Off", "On" }, 3 },
    { ParamId::MachineLevel, "machine_level", "Machine",       "",     0.0f,  1.0f, 0.0f, true,  false, 0, {}, 3 },
    { ParamId::MachineSine,  "machine_sine",  "Machine sine",  "",     0.0f,  1.0f, 0.5f, true,  false, 0, {}, 3 },
    { ParamId::MachineSaw,   "machine_saw",   "Machine saw",   "",     0.0f,  1.0f, 0.5f, true,  false, 0, {}, 3 },
    { ParamId::MachineNoise, "machine_noise", "Machine noise", "",     0.0f,  1.0f, 0.2f, true,  false, 0, {}, 3 },
    { ParamId::MachineOctave, "machine_octave", "Machine octave", "",  0.0f,  2.0f, 0.0f, true,  false, 3, { "Down", "As played", "Up" }, 3 },
    { ParamId::MachineDecay, "machine_decay", "Machine decay", "",     0.0f,  1.0f, 0.5f, true,  false, 0, {}, 3 },
    { ParamId::MachineTone,  "machine_tone",  "Machine tone",  "",     0.0f,  1.0f, 0.5f, true,  false, 0, {}, 3 },
    { ParamId::KeysPlay,     "keys_play",     "Keys play",     "",     0.0f,  1.0f, 0.0f, true,  false, 2, { "Guitars", "Bass" }, 3 },
    // What the eight knobs of a preset do is in Macros.h. The engine itself does not know them.
    { ParamId::Macro1,       "macro_1",       "Macro 1",       "",     0.0f,  1.0f, 0.5f, true,  true, 0, {}, 4 },
    { ParamId::Macro2,       "macro_2",       "Macro 2",       "",     0.0f,  1.0f, 0.5f, true,  true, 0, {}, 4 },
    { ParamId::Macro3,       "macro_3",       "Macro 3",       "",     0.0f,  1.0f, 0.5f, true,  true, 0, {}, 4 },
    { ParamId::Macro4,       "macro_4",       "Macro 4",       "",     0.0f,  1.0f, 0.5f, true,  true, 0, {}, 4 },
    { ParamId::Macro5,       "macro_5",       "Macro 5",       "",     0.0f,  1.0f, 0.5f, true,  true, 0, {}, 4 },
    { ParamId::Macro6,       "macro_6",       "Macro 6",       "",     0.0f,  1.0f, 0.5f, true,  true, 0, {}, 4 },
    { ParamId::Macro7,       "macro_7",       "Macro 7",       "",     0.0f,  1.0f, 0.5f, true,  true, 0, {}, 4 },
    { ParamId::Macro8,       "macro_8",       "Macro 8",       "",     0.0f,  1.0f, 0.5f, true,  true, 0, {}, 4 },
    { ParamId::GuitarTouch,  "guitar_touch",  "Touch",         "",     0.0f,  1.0f, 0.0f, true,  false, 0, {}, 5 },
    { ParamId::GuitarKill,   "guitar_kill",   "Kill switch",   "",     0.0f,  1.0f, 0.0f, true,  false, 2, { "Off", "On" }, 6 },
    { ParamId::GuitarModel,  "guitar_model",  "Guitar",        "",     0.0f, kChoicePlaces - 1, 0.0f, true, false, 2, { "Nine-string", "Six-string" }, 7, kChoicePlaces },
} };

const std::array<ParamInfo, kNumParams>& paramTable() noexcept { return table; }

const ParamInfo& paramInfo (ParamId p) noexcept
{
    for (const auto& info : table)
        if (info.param == p)
            return info;
    return table[0];
}

float settled (const ParamInfo& info, float value) noexcept
{
    value = std::clamp (value, info.min, info.max);
    if (info.steps == 0) return value;
    value = std::round (value);
    return value < static_cast<float> (info.steps) ? value : info.def;
}

const ParamInfo* findParam (std::string_view id) noexcept
{
    for (const auto& info : table)
        if (info.id == id)
            return &info;
    return nullptr;
}

} // namespace tkt
