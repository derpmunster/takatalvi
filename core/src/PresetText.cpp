#include <tkt/TextUtil.h>
#include <tkt/PresetText.h>
#include <set>

namespace tkt {

std::array<float, kNumParams> Preset::defaults() noexcept
{
    std::array<float, kNumParams> v {};
    for (const auto& info : paramTable())
        v[static_cast<std::size_t> (info.param)] = info.def;
    return v;
}

std::optional<Preset> parsePreset (std::string_view text, std::vector<TextError>& errors)
{
    const auto before = errors.size();
    Preset preset;
    std::set<std::string_view> seen;
    int line = 0;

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
            if (! n || *n < info->min || *n > info->max)
                error ("'" + k + "' must be " + std::to_string (info->min) + " to " + std::to_string (info->max) + ", not '" + v + "'");
            else
                preset.values[static_cast<std::size_t> (info->param)] = static_cast<float> (*n);
        }
        else error ("there is no parameter called '" + k + "'");
    }

    for (const auto* key : { "format", "name" })
        if (seen.count (key) == 0)
            errors.push_back ({ 0, "the preset has no '" + std::string (key) + "'" });

    if (errors.size() != before) return {};
    return preset;
}

} // namespace tkt
