#include <tkt/Macros.h>
#include <tkt/PedalParams.h>
#include <tkt/TextUtil.h>
#include <algorithm>

namespace tkt {

std::optional<int> macroNumber (std::string_view key)
{
    const auto w = text::words (key);
    if (w.size() != 2 || w[0] != "macro") return {};
    const auto n = text::integer (w[1]);
    return n && *n >= 1 && *n <= kNumMacros ? std::optional<int> (*n - 1) : std::nullopt;
}

/** How far a knob can go, or 0 if a macro cannot turn it. */
static float rangeOf (std::string_view id)
{
    if (const auto* info = findParam (id))
        return info->steps > 0 || macroOf (info->param) >= 0 ? 0.0f : info->max - info->min;
    const int i = findPedalParam (id);
    return i >= 0 && pedalParams()[static_cast<std::size_t> (i)].kind == PedalParam::Kind::Knob ? 1.0f : 0.0f;
}

std::optional<Macro> parseMacro (std::string_view value, std::string& why)
{
    std::vector<std::string_view> parts;
    for (std::size_t from = 0; from <= value.size();)
    {
        const auto bar = std::min (value.find ('|', from), value.size());
        parts.push_back (text::trim (value.substr (from, bar - from)));
        from = bar + 1;
    }

    Macro m;
    const auto space = parts[0].find_last_of (" \t");
    const auto rest = space == std::string_view::npos ? std::optional<double> {} : text::number (parts[0].substr (space + 1));
    if (! rest || *rest < 0 || *rest > 1) { why = "expected a name and where the knob rests, 0 to 1: 'Weight 0.4 | amp_low 0.5'"; return {}; }
    m.rest = static_cast<float> (*rest);
    m.name = text::trim (parts[0].substr (0, space));
    if (m.name.empty() || m.name.size() > kMacroNameLength) { why = "a macro's name has 1 to " + std::to_string (kMacroNameLength) + " letters, not '" + m.name + "'"; return {}; }
    if (parts.size() < 2) { why = "'" + m.name + "' moves nothing"; return {}; }

    for (std::size_t i = 1; i < parts.size(); ++i)
    {
        const auto w = text::words (parts[i]);
        const auto amount = w.size() == 2 ? text::number (w[1]) : std::optional<double> {};
        if (! amount) { why = "expected a parameter and how much, found '" + std::string (parts[i]) + "'"; return {}; }
        const std::string id (w[0]);
        const float range = rangeOf (id);
        if (range <= 0) { why = "a macro cannot turn '" + id + "'"; return {}; }
        if (*amount == 0 || *amount > range || *amount < -range) { why = "'" + id + "' can go up or down by " + text::plain (range) + " at most, not " + std::string (w[1]); return {}; }
        if (std::any_of (m.targets.begin(), m.targets.end(), [&] (const auto& t) { return t.parameter == id; })) { why = "'" + id + "' is there twice"; return {}; }
        m.targets.push_back ({ id, static_cast<float> (*amount) });
    }
    return m;
}

std::string macroText (const Macro& m)
{
    auto out = m.name + " " + text::plain (m.rest);
    for (const auto& t : m.targets) out += " | " + t.parameter + " " + text::plain (t.amount);
    return out;
}

MacroTable::MacroTable (const Macros& macros)
{
    for (std::size_t i = 0; i < macros.size(); ++i)
        for (const auto& t : macros[i].targets)
        {
            if (const auto* info = findParam (t.parameter))
                targets_.push_back ({ static_cast<int> (i), static_cast<int> (info->param), false, t.amount, macros[i].rest });
            else if (const int p = findPedalParam (t.parameter); p >= 0)
                targets_.push_back ({ static_cast<int> (i), p, true, t.amount, macros[i].rest });
        }
}

void MacroTable::add (const Places& places, float* params, float* pedals) const noexcept
{
    std::fill_n (params, kNumParams, 0.0f);
    std::fill_n (pedals, pedalParams().size(), 0.0f);
    for (const auto& t : targets_)
        (t.pedal ? pedals : params)[t.index] += (places[static_cast<std::size_t> (t.macro)] - t.rest) * t.amount;
}

} // namespace tkt
