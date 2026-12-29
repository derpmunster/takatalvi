#pragma once
#include "Params.h"
#include "RiffText.h"

namespace tkt {

/** Reads a preset text file: `format: 1`, `name: ...`, then `<parameter id>: value` in the
    parameter's own unit. What the file leaves out keeps its default. Not for the audio thread. */
struct Preset
{
    std::string name = "default";
    std::array<float, kNumParams> values = defaults();

    static std::array<float, kNumParams> defaults() noexcept;
};

std::optional<Preset> parsePreset (std::string_view text, std::vector<TextError>& errors);

} // namespace tkt
