#pragma once
#include "Pedals.h"
#include <vector>

namespace tkt {

/** One control of one of the 28 pedals. All of them exist all the time, wherever the pedal stands. */
struct PedalParam
{
    enum class Kind { Knob, Mode, On };

    PedalId pedal;
    Kind kind = Kind::Knob;
    int knob = 0;              ///< what Processor::setParam calls it; nothing for On
    int steps = 0;             ///< Mode: how many there are. On: 2. Knob: 0
    std::string id;            ///< PERMANENT: ped_<type>_<copy>_<knob>, ..._mode, ..._on
    std::string name;          ///< shown to the user
    float def = 0;             ///< a knob goes from 0 to 1, a mode counts from 0, on is 1

    float max() const noexcept { return steps > 0 ? static_cast<float> (steps - 1) : 1.0f; }
};

/** Copy 1 of every pedal, then copy 2; each with its switch, its knobs and its mode. The place in the list
    is internal. The first call allocates. */
const std::vector<PedalParam>& pedalParams();
/** The place in pedalParams(), or -1. */
int findPedalParam (std::string_view id);

} // namespace tkt
