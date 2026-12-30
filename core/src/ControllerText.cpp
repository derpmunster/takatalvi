#include <tkt/ControllerText.h>
#include <tkt/Params.h>
#include <tkt/PedalParams.h>
#include <tkt/TextUtil.h>
#include <algorithm>
#include <locale>
#include <set>
#include <sstream>
#include <utility>

namespace tkt {

std::optional<ParameterRange> parameterRange (std::string_view id)
{
    if (const auto* info = findParam (id))
        return ParameterRange { info->min, info->max, info->def, info->steps };
    if (const int i = findPedalParam (id); i >= 0)
    {
        const auto& p = pedalParams()[static_cast<std::size_t> (i)];
        return ParameterRange { 0.0f, p.max(), p.def, p.steps };
    }
    return {};
}

ControllerTie tieFor (int controller, std::string_view id)
{
    const auto range = parameterRange (id).value_or (ParameterRange {});
    return { controller, std::string (id), range.min, range.max };
}

/** With a point, whatever the computer's language. */
static std::string plain (float v)
{
    std::ostringstream out;
    out.imbue (std::locale::classic());
    out.setf (std::ios::fixed);
    out.precision (4);
    out << v;
    auto s = out.str();
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return s == "-0" ? "0" : s;
}

std::optional<ControllerMap> parseControllers (std::string_view text, std::vector<TextError>& errors)
{
    const auto before = errors.size();
    ControllerMap map;
    std::set<std::string, std::less<>> tied;
    bool named = false, versioned = false;
    int line = 0;

    for (const auto raw : text::lines (text))
    {
        ++line;
        const auto error = [&] (std::string m) { errors.push_back ({ line, std::move (m) }); };
        const auto s = text::trim (text::withoutComment (raw));
        if (s.empty()) continue;

        const auto colon = s.find (':');
        if (colon == std::string_view::npos) { error ("expected 'cc 21: amp_drive', found '" + std::string (s) + "'"); continue; }
        const auto key = text::trim (s.substr (0, colon)), value = text::trim (s.substr (colon + 1));

        if (key == "format" || key == "name")
        {
            auto& already = key == "name" ? named : versioned;
            if (already) error ("'" + std::string (key) + "' is given twice");
            already = true;
            if (key == "name") map.name = value;
            else if (value != "1") error ("format '" + std::string (value) + "' is not supported; this version reads format 1");
            continue;
        }

        const auto left = text::words (key), right = text::words (value);
        const auto number = left.size() == 2 && left[0] == "cc" ? text::integer (left[1]) : std::optional<int> {};
        if (! number) { error ("expected 'cc' and a number before the ':', found '" + std::string (key) + "'"); continue; }
        if (*number > kLastController) { error ("controllers go from 0 to " + std::to_string (kLastController) + ", not " + std::to_string (*number)); continue; }
        if (right.size() != 1 && right.size() != 3) { error ("expected a parameter, or a parameter and its two ends: 'cc 22: guitar_level -24 0'"); continue; }

        const std::string id (right[0]);
        const auto range = parameterRange (id);
        if (! range) { error ("there is no parameter called '" + id + "'"); continue; }
        if (! tied.insert (id).second) { error ("'" + id + "' is tied twice"); continue; }

        auto tie = tieFor (*number, id);
        bool good = true;
        for (std::size_t i = 1; i < right.size(); ++i)
        {
            const auto n = text::number (right[i]);
            if (! n || *n < range->min || *n > range->max)
            {
                error ("'" + id + "' goes from " + plain (range->min) + " to " + plain (range->max) + ", not to '" + std::string (right[i]) + "'");
                good = false;
            }
            else (i == 1 ? tie.from : tie.to) = static_cast<float> (*n);
        }
        if (good) map.ties.push_back (std::move (tie));
    }

    if (errors.size() != before) return {};
    return map;
}

std::string writeControllers (const ControllerMap& map)
{
    std::string out = "format: 1\n";
    if (! map.name.empty())
    {
        auto name = map.name; // one line, and no part of it a comment
        std::replace_if (name.begin(), name.end(), [] (char c) { return c == '\n' || c == '\r' || c == '#'; }, ' ');
        out += "name: " + name + "\n";
    }
    auto ties = map.ties;
    std::stable_sort (ties.begin(), ties.end(), [] (const auto& a, const auto& b) { return a.controller < b.controller; });
    for (const auto& t : ties)
    {
        out += "cc " + std::to_string (t.controller) + ": " + t.parameter;
        if (t != tieFor (t.controller, t.parameter)) out += " " + plain (t.from) + " " + plain (t.to);
        out += "\n";
    }
    return out;
}

} // namespace tkt
