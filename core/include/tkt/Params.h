#pragma once
#include <array>
#include <string_view>

namespace tkt {

/** Index into the table below. Internal: may be reordered, because only the text IDs are saved. */
enum class ParamId
{
    OutputGain, InputGain, AmpDrive, PalmDepth, PickPosition,
    GateThreshold, GateRelease, AmpLow, AmpMid, AmpHigh, AmpTight, AmpLevel, CabPosition, CabDistance,
    GuitarLevel, GuitarWidth, BassLevel, BassDrive, BassLow, BassHigh, BassTone, MasterAmount,
    GuitarPickup, GuitarTakes, AmpModel, CabModel, StrumMode, BassHand, BassAmp, BassLock,
    MachineLevel, MachineSine, MachineSaw, MachineNoise, MachineOctave, MachineDecay, MachineTone,
    KeysPlay,
    Macro1, Macro2, Macro3, Macro4, Macro5, Macro6, Macro7, Macro8,
    GuitarTouch, GuitarKill, GuitarModel,
    Count
};

inline constexpr int kNumParams = static_cast<int> (ParamId::Count);
inline constexpr int kMaxChoices = 6;
/** The amps and the cabinets have this many places in a host, used or not. A host keeps a choice as 0 to 1, so
    without spare places a new amp would move the others in every recorded automation. */
inline constexpr int kChoicePlaces = 16;
/** The place of the user's own recording in `cab_model`. It stays there: later cabinets come after it. */
inline constexpr int kOwnCabinet = 5;

struct ParamInfo
{
    ParamId param;
    std::string_view id;     ///< PERMANENT, see Params.cpp
    std::string_view name;   ///< shown to the user, free to change
    std::string_view unit;
    float min, max, def;     ///< a choice counts from 0
    bool instrument, effect; ///< which of the two plugins has it
    int steps = 0;           ///< how many choices there are, or 0 for a knob
    std::array<std::string_view, kMaxChoices> choices {}; ///< their names, free to change; their order is not
    int since = 1;           ///< goes up with every group of parameters that is added. AU hosts sort by it
    int places = 0;          ///< of a choice with spare places: how many there are in all. `max` is the last of them
};

/** What the engine makes of any number for a parameter: in its range, a choice whole. A spare place is the default. */
float settled (const ParamInfo&, float value) noexcept;

const std::array<ParamInfo, kNumParams>& paramTable() noexcept;
const ParamInfo& paramInfo (ParamId) noexcept;
/** nullptr if there is no such ID. */
const ParamInfo* findParam (std::string_view id) noexcept;

} // namespace tkt
