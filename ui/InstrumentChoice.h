#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

namespace ui {

/** The seven instruments, in the order in which the window shows them. */
enum class InstrumentKind { Rhythm, Heavy, Clean, Industrial, SixString, FingerBass, DriveBass };
inline constexpr int kNumInstruments = 7;
inline constexpr bool isBass (InstrumentKind k) noexcept { return k == InstrumentKind::FingerBass || k == InstrumentKind::DriveBass; }

/** Which instrument is on screen: the guitar or the bass, as `keys_play` says, so that the picture, the mouse and the keys
    never disagree. Which guitar it is, and which bass, is told by the parameters that make its sound, whoever moves
    them. */
class InstrumentChoice
{
public:
    explicit InstrumentChoice (juce::AudioProcessor&);

    InstrumentKind shown() const;
    /** Window thread. Brings it on screen and sets its sound, as one gesture. */
    void choose (InstrumentKind);

    bool showsBass() const { return value (Keys) > 0.5f; }
    /** Any thread. The guitars have six strings, whoever is on screen. */
    bool sixStrings() const { return juce::roundToInt (value (Model)) == 1; }

    static constexpr float machineOfIndustrial = 0.35f; ///< `machine_level`
    static constexpr float machineHeard = 0.05f;        ///< from here on the tight pickup is the industrial guitar's

private:
    enum Which { Keys, Pickup, Machine, Hand, Amp, Model, Count };
    float value (Which) const;

    std::array<juce::RangedAudioParameter*, Count> parameters_ {}; ///< nullptr for what a plugin has not
};

/** Something that knows its InstrumentChoice. A PlayModel may be one too; a view whose model is none keeps the choice
    itself. */
class HasInstrument
{
public:
    virtual ~HasInstrument() = default;
    virtual InstrumentChoice& instrument() = 0;
};

} // namespace ui
