#include <tkt/BoardText.h>
#include <tkt/PresetText.h>
#include <tkt/TextUtil.h>
#include <array>
#include <cmath>
#include <set>
#include <utility>

namespace tkt {

std::array<float, kNumParams> Preset::defaults() noexcept
{
    std::array<float, kNumParams> v {};
    for (const auto& info : paramTable())
        v[static_cast<std::size_t> (info.param)] = info.def;
    return v;
}

std::vector<float> Preset::pedalDefaults()
{
    std::vector<float> v;
    for (const auto& p : pedalParams()) v.push_back (p.def);
    return v;
}

/** "0 (Tight), 1 (Thick) or 2 (Clear)" */
static std::string choicesOf (const ParamInfo& info)
{
    std::string s;
    for (int i = 0; i < info.steps; ++i)
        s += (i == 0 ? "" : i + 1 == info.steps ? " or " : ", ") + std::to_string (i) + " (" + std::string (info.choices[static_cast<std::size_t> (i)]) + ")";
    return s;
}

std::optional<Preset> parsePreset (std::string_view text, std::vector<TextError>& errors)
{
    const auto before = errors.size();
    Preset preset;
    std::set<std::string_view> seen;
    int line = 0, lastBoard = 0;

    for (const auto raw : text::lines (text))
    {
        ++line;
        const auto error = [&] (std::string m) { errors.push_back ({ line, std::move (m) }); };
        const auto s = text::trim (text::withoutComment (raw));
        if (s.empty()) continue;

        const auto colon = s.find (':');
        if (colon == std::string_view::npos) { error ("expected 'key: value', found '" + std::string (s) + "'"); continue; }
        const auto key = text::trim (s.substr (0, colon));
        const auto value = text::trim (s.substr (colon + 1));
        const std::string k (key), v (value);

        if (! seen.insert (key).second) error ("'" + k + "' is given twice");
        else if (key == "format") { if (value != "1") error ("format '" + v + "' is not supported; this version reads format 1"); }
        else if (key == "name") preset.name = v;
        else if (const auto* info = findParam (key))
        {
            const auto n = text::number (value);
            if (info->steps > 0 && (! n || *n < 0 || *n >= info->steps || *n != std::floor (*n)))
                error ("'" + k + "' must be " + choicesOf (*info) + ", not '" + v + "'");
            else if (! n || *n < info->min || *n > info->max)
                error ("'" + k + "' must be " + std::to_string (info->min) + " to " + std::to_string (info->max) + ", not '" + v + "'");
            else
                preset.values[static_cast<std::size_t> (info->param)] = static_cast<float> (*n);
        }
        else if (const int pedal = findPedalParam (key); pedal >= 0)
        {
            const auto& p = pedalParams()[static_cast<std::size_t> (pedal)];
            const auto n = text::number (value);
            if (! n || *n < 0 || *n > static_cast<double> (p.max()) || (p.steps > 0 && *n != std::floor (*n)))
                error ("'" + k + "' must be " + (p.steps > 0 ? "a whole number, " : "") + "0 to " + std::to_string (static_cast<int> (p.max())) + ", not '" + v + "'");
            else
                preset.pedals[static_cast<std::size_t> (pedal)] = static_cast<float> (*n);
        }
        else if (key == "board" || key == "bass_board")
        {
            std::string why;
            if (const auto b = parseBoard (value, why)) (key == "board" ? preset.board : preset.bassBoard) = *b;
            else error (k + ": " + why);
            lastBoard = line;
        }
        else error ("there is no parameter called '" + k + "'");
    }

    for (int i = 0; i < preset.board.count; ++i)
        if (const auto p = preset.board.pedals[static_cast<std::size_t> (i)]; stands (preset.bassBoard, p))
            errors.push_back ({ lastBoard, "'" + std::string (pedalInfo (p.type).id) + "." + std::to_string (p.copy) + "' stands on both boards" });

    for (const auto* key : { "format", "name" })
        if (seen.count (key) == 0)
            errors.push_back ({ 0, "the preset has no '" + std::string (key) + "'" });

    if (errors.size() != before) return {};
    return preset;
}

} // namespace tkt
