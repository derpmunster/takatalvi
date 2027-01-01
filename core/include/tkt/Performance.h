#pragma once
#include <numbers>
#include <cmath>
#include <cstdint>

namespace tkt {

inline constexpr int kMaxStrings = 9;
inline constexpr int kMaxFret = 24;
/** Highest fretted note minus lowest fretted note that one hand can hold. */
inline constexpr int kMaxStretch = 5;

/** The numbers are stored and compared, so add new ones at the end. Power chords and tremolo
    picking are several strokes, not articulations. A bend is `Stroke::bendCents`. */
enum class Articulation : std::uint8_t
{
    Open = 0,
    PalmMute = 1,
    Dead = 2,
    HammerOn = 3,
    PullOff = 4,
    Slide = 5,
    Vibrato = 6,
    NaturalHarmonic = 7,
    PinchHarmonic = 8,
    Scrape = 9
};

/** What the finger does while a note rings. All zero is a finger that only holds it. */
struct Finger
{
    float bendSeconds = 0;       ///< how long the stroke's bend takes, or 0 for the usual seventh of a second
    float backSeconds = 0;       ///< when it starts back to the fret's own pitch, or 0 for never
    float shakeCents = 0;        ///< how wide a vibrato grows, together with any articulation, or 0 for the articulation's own
    float fallCents = 0;         ///< how far the pitch slides down as the note is let go
    float waitSeconds = 0;       ///< how long the note stands at its fret before the bend starts

    /** When the bend has arrived. */
    double arrives() const noexcept { return static_cast<double> (waitSeconds) + (bendSeconds > 0 ? static_cast<double> (bendSeconds) : 0.14); }
};

/** How far a bend has come, 0 to 1, when `u` of its time has gone. As measured on players: it sets off softly, is
    fastest after a third of the way, and takes its time to arrive. */
inline double bendCurve (double u) noexcept
{
    const double rest = 1 - u, v = 1 - rest * std::sqrt (rest);
    return v * v * (3 - 2 * v);
}

/** One push of a vibrato, 0 to 1 and back, as measured on players: the finger pushes slowly, the string takes it back fast. */
inline double vibratoPush (double turn) noexcept
{
    constexpr double top = 0.58;
    const double q = turn < top ? 0.5 * std::pow (turn / top, 1.25) : 0.5 + 0.5 * std::pow ((turn - top) / (1 - top), 0.85);
    return 0.5 * (1 - std::cos (2 * std::numbers::pi * q));
}

/** One hit on one string. Mouse, MIDI and riffs all become this. String 0 is the LOWEST. */
struct Stroke
{
    int sampleOffset = 0;        ///< from the start of the next process() call
    std::uint8_t string = 0;     ///< 0 is the lowest
    std::uint8_t fret = 0;       ///< 0 to kMaxFret
    float velocity = 1.0f;       ///< 0 to 1
    Articulation art = Articulation::Open;
    float palm = 0.0f;           ///< 0 open to 1 tight
    bool up = false;
    float position = 0.2f;       ///< 0 at the bridge to 1 at the neck
    float bendCents = 0.0f;
    Finger finger {};
};

/** A riff's stroke with the `palm_depth` knob at `depth`: at 1 as it is written, at 0 without a mute. */
inline Stroke lessMuted (Stroke s, float depth) noexcept
{
    s.palm *= depth;
    if (s.palm <= 0.0f && s.art == Articulation::PalmMute) s.art = Articulation::Open;
    return s;
}

struct Release
{
    int sampleOffset = 0;
    std::uint8_t string = 0;
};

/** A ringing string changes its pitch: a slide or a bend while the note is held. */
struct Bend
{
    int sampleOffset = 0;
    std::uint8_t string = 0;
    float cents = 0.0f;          ///< from the pitch of the fret it was struck on
};

/** The guitar's kill switch goes down or comes up. Down, nothing of the guitar reaches its pedals and its amp; the strings ring on. */
struct Kill
{
    int sampleOffset = 0;
    bool down = false;
};

/** Where strokes and releases go. An offset may lie beyond the next block; the receiver keeps it. */
class PerformanceSink
{
public:
    virtual ~PerformanceSink() = default;
    virtual void stroke (const Stroke&) noexcept = 0;
    virtual void release (const Release&) noexcept = 0;
    virtual void bend (const Bend&) noexcept {}
    virtual void kill (const Kill&) noexcept {}
};

} // namespace tkt
