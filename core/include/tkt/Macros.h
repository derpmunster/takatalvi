#pragma once
#include "Params.h"
#include "RiffText.h"
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tkt {

// The eight knobs of a preset. Each has a name and adds to a few parameters: nothing where it stands when the preset
// is loaded, and more the further it is turned. The parameters themselves stay where they are, so a macro and a hand
// on the parameter's own knob never fight, and a macro at rest leaves the sound as it is, bit for bit.
//
// In the text of a preset, one line for each: its number, its name, where it rests, and what its whole way adds to
// each parameter, in the parameter's own unit:
//
//     macro 1: Weight 0.4 | amp_low 0.5 | ped_napa_1_mud -0.3
//
// Where it stands is the parameter macro_1.

inline constexpr int kNumMacros = 8;
/** What fits under a knob. */
inline constexpr std::size_t kMacroNameLength = 11;

struct MacroTarget
{
    std::string parameter; ///< an ID of a knob, from Params.cpp or PedalParams.h: no choice, no switch and no macro
    float amount = 0;      ///< what the way from 0 to 1 adds
    bool operator== (const MacroTarget&) const = default;
};
struct Macro
{
    std::string name;      ///< empty: this macro does nothing
    float rest = 0.5f;     ///< 0 to 1
    std::vector<MacroTarget> targets;
    bool operator== (const Macro&) const = default;
};
using Macros = std::array<Macro, kNumMacros>;

constexpr ParamId macroParam (int i) noexcept { return static_cast<ParamId> (static_cast<int> (ParamId::Macro1) + i); }
constexpr int macroOf (ParamId p) noexcept { return p >= ParamId::Macro1 && p <= ParamId::Macro8 ? static_cast<int> (p) - static_cast<int> (ParamId::Macro1) : -1; }

/** Not for the audio thread. "macro 1" is 0, and so on; nothing for any other key. */
std::optional<int> macroNumber (std::string_view key);
/** What stands behind the colon. Nothing, and `why`, if it is wrong. */
std::optional<Macro> parseMacro (std::string_view value, std::string& why);
/** Can be read again by parseMacro. */
std::string macroText (const Macro&);

/** The same for the audio thread: what to add to which parameter. */
class MacroTable
{
public:
    MacroTable() = default;
    /** Allocates. */
    explicit MacroTable (const Macros&);

    using Places = std::array<float, kNumMacros>;
    /** Writes what the macros add at these places, each in its parameter's own unit. `params` is by ParamId, and
        `pedals` as in pedalParams(). Everything that no macro touches becomes 0. */
    void add (const Places&, float* params, float* pedals) const noexcept;
    bool empty() const noexcept { return targets_.empty(); }

private:
    struct Target { int macro, index; bool pedal; float amount, rest; };
    std::vector<Target> targets_;
};

} // namespace tkt
