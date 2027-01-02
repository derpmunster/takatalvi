#pragma once
#include <array>
#include <iterator>
#include <string_view>

/** PERMANENT from the first public release. FL Studio saves automation clips and controller links by a
    parameter's number, not by its text ID, so the numbers may never change. Add new ones at the end of
    everything, as one more list to join; never move or remove one. The plugin tests check that no parameter
    is missing. */
namespace tkt::fl {

inline constexpr std::string_view kInstrumentFirst[] = {
    "output_gain", "amp_drive", "palm_depth", "pick_position", "gate_threshold", "gate_release",
    "amp_low", "amp_mid", "amp_high", "amp_tight", "amp_level", "cab_position", "cab_distance",
    "guitar_level", "guitar_width", "bass_level", "bass_drive", "bass_low", "bass_high", "bass_tone",
    "master_amount",
};

inline constexpr std::string_view kEffectFirst[] = {
    "output_gain", "input_gain", "amp_drive", "gate_threshold", "gate_release",
    "amp_low", "amp_mid", "amp_high", "amp_tight", "amp_level", "cab_position", "cab_distance",
};

/** All 28 pedals: each has its switch, its knobs and its mode. */
inline constexpr std::string_view kPedals[] = {
    "ped_routa_1_on", "ped_routa_1_threshold", "ped_routa_1_hold", "ped_routa_1_release", "ped_routa_1_depth",
    "ped_routa_1_mode",
    "ped_paine_1_on", "ped_paine_1_squeeze", "ped_paine_1_attack", "ped_paine_1_release", "ped_paine_1_blend",
    "ped_paine_1_level",
    "ped_isku_1_on", "ped_isku_1_strike", "ped_isku_1_body", "ped_isku_1_focus", "ped_isku_1_level",
    "ped_pakkanen_1_on", "ped_pakkanen_1_drive", "ped_pakkanen_1_tone", "ped_pakkanen_1_tight", "ped_pakkanen_1_level",
    "ped_pakkanen_1_mode",
    "ped_ahjo_1_on", "ped_ahjo_1_gain", "ped_ahjo_1_low", "ped_ahjo_1_mid", "ped_ahjo_1_high", "ped_ahjo_1_level",
    "ped_ahjo_1_mode",
    "ped_halla_1_on", "ped_halla_1_fuzz", "ped_halla_1_tear", "ped_halla_1_body", "ped_halla_1_tone", "ped_halla_1_level",
    "ped_railo_1_on", "ped_railo_1_down", "ped_railo_1_up", "ped_railo_1_dry", "ped_railo_1_tone",
    "ped_kide_1_on", "ped_kide_1_bits", "ped_kide_1_rate", "ped_kide_1_tone", "ped_kide_1_blend", "ped_kide_1_level",
    "ped_avanto_1_on", "ped_avanto_1_frequency", "ped_avanto_1_peak", "ped_avanto_1_amount", "ped_avanto_1_speed",
    "ped_avanto_1_blend", "ped_avanto_1_mode",
    "ped_tuisku_1_on", "ped_tuisku_1_depth", "ped_tuisku_1_speed", "ped_tuisku_1_shape", "ped_tuisku_1_swing",
    "ped_tuisku_1_blend", "ped_tuisku_1_mode",
    "ped_revontuli_1_on", "ped_revontuli_1_speed", "ped_revontuli_1_depth", "ped_revontuli_1_feedback",
    "ped_revontuli_1_colour", "ped_revontuli_1_blend", "ped_revontuli_1_mode",
    "ped_napa_1_on", "ped_napa_1_cut", "ped_napa_1_low", "ped_napa_1_mud", "ped_napa_1_bite", "ped_napa_1_high",
    "ped_napa_1_level",
    "ped_kaiku_1_on", "ped_kaiku_1_time", "ped_kaiku_1_repeats", "ped_kaiku_1_tone", "ped_kaiku_1_drift", "ped_kaiku_1_duck",
    "ped_kaiku_1_blend", "ped_kaiku_1_mode",
    "ped_usva_1_on", "ped_usva_1_size", "ped_usva_1_decay", "ped_usva_1_tone", "ped_usva_1_delay", "ped_usva_1_blend",
    "ped_usva_1_mode",
    "ped_routa_2_on", "ped_routa_2_threshold", "ped_routa_2_hold", "ped_routa_2_release", "ped_routa_2_depth",
    "ped_routa_2_mode",
    "ped_paine_2_on", "ped_paine_2_squeeze", "ped_paine_2_attack", "ped_paine_2_release", "ped_paine_2_blend",
    "ped_paine_2_level",
    "ped_isku_2_on", "ped_isku_2_strike", "ped_isku_2_body", "ped_isku_2_focus", "ped_isku_2_level",
    "ped_pakkanen_2_on", "ped_pakkanen_2_drive", "ped_pakkanen_2_tone", "ped_pakkanen_2_tight", "ped_pakkanen_2_level",
    "ped_pakkanen_2_mode",
    "ped_ahjo_2_on", "ped_ahjo_2_gain", "ped_ahjo_2_low", "ped_ahjo_2_mid", "ped_ahjo_2_high", "ped_ahjo_2_level",
    "ped_ahjo_2_mode",
    "ped_halla_2_on", "ped_halla_2_fuzz", "ped_halla_2_tear", "ped_halla_2_body", "ped_halla_2_tone", "ped_halla_2_level",
    "ped_railo_2_on", "ped_railo_2_down", "ped_railo_2_up", "ped_railo_2_dry", "ped_railo_2_tone",
    "ped_kide_2_on", "ped_kide_2_bits", "ped_kide_2_rate", "ped_kide_2_tone", "ped_kide_2_blend", "ped_kide_2_level",
    "ped_avanto_2_on", "ped_avanto_2_frequency", "ped_avanto_2_peak", "ped_avanto_2_amount", "ped_avanto_2_speed",
    "ped_avanto_2_blend", "ped_avanto_2_mode",
    "ped_tuisku_2_on", "ped_tuisku_2_depth", "ped_tuisku_2_speed", "ped_tuisku_2_shape", "ped_tuisku_2_swing",
    "ped_tuisku_2_blend", "ped_tuisku_2_mode",
    "ped_revontuli_2_on", "ped_revontuli_2_speed", "ped_revontuli_2_depth", "ped_revontuli_2_feedback",
    "ped_revontuli_2_colour", "ped_revontuli_2_blend", "ped_revontuli_2_mode",
    "ped_napa_2_on", "ped_napa_2_cut", "ped_napa_2_low", "ped_napa_2_mud", "ped_napa_2_bite", "ped_napa_2_high",
    "ped_napa_2_level",
    "ped_kaiku_2_on", "ped_kaiku_2_time", "ped_kaiku_2_repeats", "ped_kaiku_2_tone", "ped_kaiku_2_drift", "ped_kaiku_2_duck",
    "ped_kaiku_2_blend", "ped_kaiku_2_mode",
    "ped_usva_2_on", "ped_usva_2_size", "ped_usva_2_decay", "ped_usva_2_tone", "ped_usva_2_delay", "ped_usva_2_blend",
    "ped_usva_2_mode",
};

/** The kinds, the takes, the machine layer and playing by hand. */
inline constexpr std::string_view kInstrumentKinds[] = {
    "guitar_pickup", "guitar_takes", "amp_model", "cab_model", "strum_mode", "bass_hand", "bass_amp", "bass_lock",
    "machine_level", "machine_sine", "machine_saw", "machine_noise", "machine_octave", "machine_decay", "machine_tone",
};
inline constexpr std::string_view kEffectKinds[] = { "amp_model", "cab_model" };

/** Whom the keys play. */
inline constexpr std::string_view kInstrumentKeys[] = { "keys_play" };

/** The eight knobs of a preset. */
inline constexpr std::string_view kMacros[] = { "macro_1", "macro_2", "macro_3", "macro_4", "macro_5", "macro_6", "macro_7", "macro_8" };

/** The finger on a long note. */
inline constexpr std::string_view kInstrumentTouch[] = { "guitar_touch" };

/** The switch in the guitar. */
inline constexpr std::string_view kInstrumentKill[] = { "guitar_kill" };

/** Which guitar it is. */
inline constexpr std::string_view kInstrumentModel[] = { "guitar_model" };

template <std::size_t... N>
constexpr auto join (const std::string_view (&... lists)[N])
{
    std::array<std::string_view, (N + ...)> all {};
    std::size_t at = 0;
    const auto add = [&] (const auto& list) { for (const auto id : list) all[at++] = id; };
    (add (lists), ...);
    return all;
}
inline constexpr auto kInstrumentOrder = join (kInstrumentFirst, kPedals, kInstrumentKinds, kInstrumentKeys, kMacros, kInstrumentTouch, kInstrumentKill, kInstrumentModel);
inline constexpr auto kEffectOrder = join (kEffectFirst, kPedals, kEffectKinds, kMacros);

} // namespace tkt::fl
