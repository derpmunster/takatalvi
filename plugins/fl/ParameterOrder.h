#pragma once
#include <string_view>

/** PERMANENT from the first public release. FL Studio saves automation clips and controller links by a
    parameter's number, not by its text ID, so the numbers may never change. Add new ones at the end of
    a list; never move or remove one. The plugin tests check that no parameter is missing. */
namespace tkt::fl {

inline constexpr std::string_view kInstrumentOrder[] = {
    "output_gain", "amp_drive", "palm_depth", "pick_position", "gate_threshold", "gate_release",
    "amp_low", "amp_mid", "amp_high", "amp_tight", "amp_level", "cab_position", "cab_distance",
    "guitar_level", "guitar_width", "bass_level", "bass_drive", "bass_low", "bass_high", "bass_tone",
    "master_amount",
};

inline constexpr std::string_view kEffectOrder[] = {
    "output_gain", "input_gain", "amp_drive", "gate_threshold", "gate_release",
    "amp_low", "amp_mid", "amp_high", "amp_tight", "amp_level", "cab_position", "cab_distance",
};

} // namespace tkt::fl
