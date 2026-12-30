#pragma once
#include "Macros.h"
#include "Params.h"
#include "PedalParams.h"
#include "RiffText.h"

namespace tkt {

/** Reads a preset text file: `format: 1`, `name: ...`, then `<parameter id>: value` in the
    parameter's own unit, the boards, `board: routa.1 | kaiku.1` and `bass_board: ...`, and the macros (Macros.h).
    What the file leaves out keeps its default; a board that is left out is empty, and a macro stands where it rests.
    `group: rhythm` and `use: Low chugs at 100 to 130 bpm` say what it is for. Not for the audio thread. */
struct Preset
{
    std::string name = "default";
    std::string group, use;
    std::array<float, kNumParams> values = defaults();

    std::vector<float> pedals = pedalDefaults(); ///< as in pedalParams(), each in its own unit
    BoardOrder board, bassBoard;
    Macros macros;

    static std::array<float, kNumParams> defaults() noexcept;
    static std::vector<float> pedalDefaults();
};

std::optional<Preset> parsePreset (std::string_view text, std::vector<TextError>& errors);
/** Can be read again by parsePreset, and gives the same to the last bit. Says only what is not the default. */
std::string writePreset (const Preset&);

} // namespace tkt
