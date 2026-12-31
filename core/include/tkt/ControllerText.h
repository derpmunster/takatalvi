#pragma once
#include "RiffText.h"
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tkt {

// The text of what the knobs of a controller do. One file for each controller, or the project's own ties:
//
//     format: 1
//     name: My eight knobs
//     cc 21: amp_drive
//     cc 22: guitar_level -24 0
//
// Not for the audio thread.

/** One controller that moves one parameter. A controller may move several; a parameter follows one. */
struct ControllerTie
{
    int controller = 0;       ///< MIDI number, 0 to kLastController
    std::string parameter;    ///< an ID from Params.cpp or PedalParams.h
    float from = 0, to = 1;   ///< what the controller's ends give, in the parameter's own unit. `from` may be the larger

    bool operator== (const ControllerTie&) const = default;
};
/** Above are the channel's own messages: all notes off and the like. */
inline constexpr int kLastController = 119;

/** What the parameter can be, and what it is if nobody touches it. `steps` 0 is a knob. A choice ends at the
    last one that there is, so that a controller spends none of its way on spare places. Nothing if there is no such ID. */
struct ParameterRange { float min = 0, max = 1, def = 0; int steps = 0; };
std::optional<ParameterRange> parameterRange (std::string_view id);
/** Over the whole range. The ID has to exist. */
ControllerTie tieFor (int controller, std::string_view id);

struct ControllerMap
{
    std::string name;
    std::vector<ControllerTie> ties;
};
/** Collects every error it can find. No map if there is any. `format` and `name` may be missing. */
std::optional<ControllerMap> parseControllers (std::string_view text, std::vector<TextError>& errors);
/** Can be read again by parseControllers. Writes a range only where it is not the whole one. */
std::string writeControllers (const ControllerMap&);

} // namespace tkt
