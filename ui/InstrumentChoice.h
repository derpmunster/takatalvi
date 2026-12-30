#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <functional>

namespace ui {

/** The six instruments, in the order in which the window shows them. */
enum class InstrumentKind { Rhythm, Heavy, Clean, Industrial, FingerBass, DriveBass };
inline constexpr int kNumInstruments = 6;
inline constexpr bool isBass (InstrumentKind k) noexcept { return k == InstrumentKind::FingerBass || k == InstrumentKind::DriveBass; }

/** Which instrument is on screen. A guitar and a bass always sound together, so only one thing is chosen here:
    which of the two is looked at and played with the mouse. Which guitar it is, and which bass, is told by the
    parameters that make its sound, whoever moves them. */
class InstrumentChoice
{
public:
    explicit InstrumentChoice (juce::AudioProcessor&);

    InstrumentKind shown() const;
    /** Window thread. Brings it on screen and sets its sound, as one gesture. */
    void choose (InstrumentKind);

    /** Any thread. */
    bool showsBass() const noexcept { return bass_; }
    void showBass (bool b) noexcept { bass_ = b; }

    /** After choose() has gone from guitar to bass or back, which no parameter tells. */
    std::function<void()> onOtherSide;

    static constexpr float machineOfIndustrial = 0.35f; ///< `machine_level`
    static constexpr float machineHeard = 0.05f;        ///< from here on the tight pickup is the industrial guitar's

private:
    enum Which { Pickup, Machine, Hand, Amp, Count };
    float value (Which) const;

    std::array<juce::RangedAudioParameter*, Count> parameters_ {}; ///< nullptr for what a plugin has not
    std::atomic<bool> bass_ { false };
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
