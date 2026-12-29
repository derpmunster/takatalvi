#include "Json.h"
#include <cmath>
#include <cstdio>

namespace tkt {

static std::string quote (std::string_view s)
{
    std::string out = "\"";
    for (const char c : s)
    {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (static_cast<unsigned char> (c) < 0x20)
        {
            char buffer[8];
            std::snprintf (buffer, sizeof buffer, "\\u%04x", static_cast<unsigned> (c));
            out += buffer;
        }
        else out += c;
    }
    return out + "\"";
}

void Json::item (std::string_view key)
{
    if (! levels_.empty())
    {
        if (! levels_.back().empty) out_ += ',';
        levels_.back().empty = false;
        out_ += '\n';
        out_.append (levels_.size() * 2, ' ');
    }
    if (! key.empty()) out_ += quote (key) + ": ";
}

Json& Json::open (std::string_view key, char bracket)
{
    item (key);
    out_ += bracket;
    levels_.push_back ({ bracket == '{' ? '}' : ']', true });
    return *this;
}

Json& Json::end()
{
    const auto level = levels_.back();
    levels_.pop_back();
    if (! level.empty)
    {
        out_ += '\n';
        out_.append (levels_.size() * 2, ' ');
    }
    out_ += level.close;
    if (levels_.empty()) out_ += '\n';
    return *this;
}

Json& Json::value (std::string_view key, double v, int decimals)
{
    item (key);
    if (! std::isfinite (v)) { out_ += "null"; return *this; }
    char buffer[64];
    std::snprintf (buffer, sizeof buffer, "%.*f", decimals, v);
    out_ += buffer;
    return *this;
}

Json& Json::value (std::string_view key, std::optional<double> v, int decimals)
{
    return value (key, v.value_or (std::nan ("")), decimals);
}

Json& Json::value (std::string_view key, std::string_view v) { item (key); out_ += quote (v); return *this; }
Json& Json::integer (std::string_view key, long long v) { item (key); out_ += std::to_string (v); return *this; }

} // namespace tkt
