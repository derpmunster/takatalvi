#include "InstrumentChoice.h"
#include <tkt/Models.h>
#include <optional>

namespace ui {

template <typename Kind> static constexpr float numberOf (Kind k) noexcept { return static_cast<float> (static_cast<int> (k)); }

InstrumentChoice::InstrumentChoice (juce::AudioProcessor& p)
{
    static constexpr std::array<const char*, Count> ids { "keys_play", "guitar_pickup", "machine_level", "bass_hand", "bass_amp", "guitar_model" };
    for (auto* each : p.getParameters())
        if (auto* own = dynamic_cast<juce::RangedAudioParameter*> (each))
            for (std::size_t i = 0; i < ids.size(); ++i)
                if (own->paramID == ids[i]) parameters_[i] = own;
}

/** In the parameter's own unit; a choice counts from 0. */
float InstrumentChoice::value (Which w) const
{
    const auto* p = parameters_[static_cast<std::size_t> (w)];
    return p != nullptr ? p->convertFrom0to1 (p->getValue()) : 0.0f;
}

InstrumentKind InstrumentChoice::shown() const
{
    if (showsBass())
        return static_cast<tkt::BassHand> (juce::roundToInt (value (Hand))) == tkt::BassHand::Pick ? InstrumentKind::DriveBass : InstrumentKind::FingerBass; // slapping needs no pick either
    if (sixStrings()) return InstrumentKind::SixString; // whichever of its pickups is on
    switch (static_cast<tkt::PickupKind> (juce::roundToInt (value (Pickup))))
    {
        case tkt::PickupKind::ThickHumbucker: return InstrumentKind::Heavy;
        case tkt::PickupKind::Clear:          return InstrumentKind::Clean;
        case tkt::PickupKind::TightHumbucker: break;
    }
    return value (Machine) >= machineHeard ? InstrumentKind::Industrial : InstrumentKind::Rhythm;
}

void InstrumentChoice::choose (InstrumentKind kind)
{
    using K = InstrumentKind;
    std::array<std::optional<float>, Count> wanted;
    wanted[Keys] = isBass (kind) ? 1.0f : 0.0f;
    if (isBass (kind))
    {
        wanted[Hand] = numberOf (kind == K::FingerBass ? tkt::BassHand::Finger : tkt::BassHand::Pick);
        wanted[Amp] = numberOf (kind == K::FingerBass ? tkt::BassRigKind::Clean : tkt::BassRigKind::Driven);
    }
    else
    {
        wanted[Model] = numberOf (kind == K::SixString ? tkt::GuitarModel::SixString : tkt::GuitarModel::NineString);
        wanted[Pickup] = numberOf (kind == K::Heavy ? tkt::PickupKind::ThickHumbucker : kind == K::Clean ? tkt::PickupKind::Clear : tkt::PickupKind::TightHumbucker);
        const bool hasMachine = value (Machine) >= machineHeard;
        if (kind != K::Industrial) wanted[Machine] = 0.0f;
        else if (! hasMachine)     wanted[Machine] = machineOfIndustrial; // one that was turned by hand stays
    }

    // All of them are held at once, so that a host sees one gesture and can take it back as one.
    std::array<bool, Count> moves {};
    for (std::size_t i = 0; i < wanted.size(); ++i)
        moves[i] = wanted[i] && parameters_[i] != nullptr && ! juce::approximatelyEqual (parameters_[i]->convertTo0to1 (*wanted[i]), parameters_[i]->getValue());
    const auto every = [&] (auto&& f) { for (std::size_t i = 0; i < moves.size(); ++i) if (moves[i]) f (*parameters_[i], *wanted[i]); };
    every ([] (auto& p, float) { p.beginChangeGesture(); });
    every ([] (auto& p, float v) { p.setValueNotifyingHost (p.convertTo0to1 (v)); });
    every ([] (auto& p, float) { p.endChangeGesture(); });
}

} // namespace ui
