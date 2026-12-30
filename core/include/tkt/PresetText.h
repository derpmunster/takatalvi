#pragma once
#include "Params.h"
#include "PedalParams.h"
#include "RiffText.h"

namespace tkt {

/** Reads a preset text file: `format: 1`, `name: ...`, then `<parameter id>: value` in the
    parameter's own unit, and the boards, `board: routa.1 | kaiku.1` and `bass_board: ...`. What the file
    leaves out keeps its default; a board that is left out is empty. Not for the audio thread. */
struct Preset
{
    std::string name = "default";
    std::array<float, kNumParams> values = defaults();

    std::vector<float> pedals = pedalDefaults(); ///< as in pedalParams(), each in its own unit
    BoardOrder board, bassBoard;

    static std::array<float, kNumParams> defaults() noexcept;
    static std::vector<float> pedalDefaults();
};

std::optional<Preset> parsePreset (std::string_view text, std::vector<TextError>& errors);

} // namespace tkt
