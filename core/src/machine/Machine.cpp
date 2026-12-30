#include "Waves.h"
#include <tkt/Models.h>
#include <tkt/Rng.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <numeric>
#include <utility>

namespace tkt {
namespace {

using machine::Wave;
using machine::Waves;
using std::numbers::pi;

constexpr double kNeper = 8.685889638;    // dB
constexpr float kGone = 2.0e-7f;          // -134 dB

float unit (float x) noexcept { return std::isfinite (x) ? std::clamp (x, 0.0f, 1.0f) : 0.0f; }

/** Goes to its target in about 20 ms and starts softly, so that a knob that jumps does not click. */
struct Slide
{
    double first = 0, now = 0, to = 0;
    void snap() noexcept { first = now = to; }
    bool rests() const noexcept { return first == to && now == to; }
    double next (double k) noexcept
    {
        first += (to - first) * k;
        now += (first - now) * k;
        if (std::abs (to - now) < 1.0e-6 && std::abs (to - first) < 1.0e-6) snap();
        return now;
    }
};

/** Sine, saw and noise under one hand for each string: the stroke starts them, the palm shortens them, and
    frets, slides and bends move them as they move the string.

    A stroke does not cut into what still sounds. That fades to nothing while the pick would lie on the string,
    and the note starts from there, so every stroke hits alike and none clicks.

    What changes slowly is worked out once a tick and drawn as straight lines in between. Ticks are counted from
    each note's own start, never from the host's blocks. While the level is 0 the ticks go on and nothing is
    drawn, so a note that already rings can come in at any time. */
class Machine final : public MachineLayer
{
public:
    Machine() : waves_ (Waves::shared())
    {
        for (int i = 0; i < kNumParams; ++i) setParam (i, param_[static_cast<std::size_t> (i)]);
    }

    void prepare (double sampleRate, int) override
    {
        rate_ = sampleRate;
        grid_ = kGrid * std::clamp (static_cast<int> (std::lround (sampleRate / 48000.0)), 1, kMostTimes);
        tick_ = grid_ / rate_;
        attack_ = std::max (8, static_cast<int> (0.0015 * rate_));
        gainGo_ = share (0.004, 1 / rate_);
        knobGo_ = share (0.004, tick_);
        smoothGo_ = static_cast<float> (share (0.00026, 1 / rate_));
        rateGo_ = share (0.0015, tick_);
        palmFall_ = std::exp (-tick_ / 0.1);
        const double low = std::tan (pi * 900 / rate_);
        noiseLow_ = static_cast<float> (low / (1 + low));
        noiseGain_ = static_cast<float> (std::sqrt (rate_ / 48000)); // the same power in every band at every rate
        reset (1);
    }

    void reset (std::uint64_t seed) noexcept override
    {
        position_ = 0;
        on_ = false;
        for (std::size_t i = 0; i < voices_.size(); ++i)
        {
            voices_[i] = {};
            voices_[i].noise.reset (seed, i);
        }
        for (auto& g : gains_) g.snap();
        for (auto* s : { &octave_, &decay_, &tone_ }) s->snap();
    }

    void setTuning (const Tuning& t) noexcept override { tuning_ = t; }

    void setParam (int index, float normalised) noexcept override
    {
        if (index < 0 || index >= kNumParams || ! std::isfinite (normalised)) return;
        param_[static_cast<std::size_t> (index)] = std::clamp (normalised, 0.0f, 1.0f);
        const auto p = [this] (int i) { return static_cast<double> (param_[static_cast<std::size_t> (i)]); };
        if (index <= Noise)
        {
            // The mix sets the colour and the level the loudness: together the three are always as loud as one.
            const double all = std::sqrt (p (Sine) * p (Sine) + p (Saw) * p (Saw) + p (Noise) * p (Noise));
            const double gain = 4 * p (Level) * p (Level) / std::max (all, 0.1);
            gains_[0].to = kSineGain * gain * p (Sine);
            gains_[1].to = kSawGain * gain * p (Saw);
            gains_[2].to = kNoiseGain * gain * p (Noise);
        }
        else if (index == Octave) octave_.to = std::round (2 * p (Octave)) - 1;
        else if (index == Decay) decay_.to = p (Decay);
        else tone_.to = p (Tone);
    }

    void stroke (const Stroke&) noexcept override;
    void release (const Release&) noexcept override;
    void bend (int string, float cents) noexcept override;
    void process (float* mono, int n) noexcept override;

private:
    enum { Level, Sine, Saw, Noise, Octave, Decay, Tone };
    static constexpr int kGrid = 32, kMostTimes = 4; // samples at 44.1 and 48 kHz; twice and four times that above
    // At level 0.5 each source alone is as loud as the strings, measured on the riff Murtuma.
    static constexpr float kDamp1 = 1.8f, kDamp2 = 0.65f; // the second of the saw's two filters rings a little
    static constexpr double kSineGain = 0.169, kSawGain = 0.122, kNoiseGain = 1.1;

    /** A value that goes to its next one in a straight line within a tick. */
    struct Line
    {
        float now = 0, step = 0, to = 0;
        void go (float next, int samples) noexcept { now = to; to = next; step = (to - now) / static_cast<float> (samples); }
        void jump (float x) noexcept { now = to = x; step = 0; }
    };

    /** The same for the turn of a phase in a sample. */
    struct Turn
    {
        std::uint32_t phase = 0, now = 0, to = 0;
        std::int32_t step = 0;
        void go (std::uint32_t next, int samples) noexcept
        {
            now = to;
            to = next;
            step = static_cast<std::int32_t> ((static_cast<std::int64_t> (to) - static_cast<std::int64_t> (now)) / samples);
        }
        void jump (std::uint32_t x) noexcept { now = to = x; step = 0; }
        std::uint32_t next() noexcept { const auto p = phase; now += static_cast<std::uint32_t> (step); phase += now; return p; }
    };

    /** What the hand has asked for. It sounds when the pick lets go. */
    struct Asked
    {
        double hz = 0, bend = 0, bendAt = 0, bendStep = 0;
        double backIn = 0, bendIn = 0;  ///< seconds until a bend goes back, and until it starts, or 0
        double curve = 1, curveStep = 0, curveFrom = 0, curveTo = 0; ///< a bend that starts and arrives softly, as the string's
        double fall = 0;                ///< octaves down as it is let go
        double first = 0.6, more = 0.25, wait = 0.27; ///< the vibrato's first push, what each one adds, and when it starts

        void curveOver (double octaves, double seconds, double tick) noexcept
        {
            curve = 0;
            curveStep = tick / std::max (seconds, 0.02);
            curveFrom = bend;
            curveTo = octaves;
            bendAt = bend;
        }
        double shake = 0;               ///< how far a vibrato goes, in octaves
        float level = 0, noise = 0, palm = 0, opens = 0;
        bool dead = false;
    };

    struct Voice
    {
        bool active = false, sounding = false, lifted = false, hisses = false;
        int choke = 0;                  ///< samples until the pick lets go and `next` becomes the note
        int chokeLength = 1;
        int attack = 0;                 ///< samples since then, up to attack_
        int left = 0;                   ///< samples in this tick
        Asked note, next;

        double ratio = 1;               ///< pitch now against the fret's own
        double from = 0, glide = 0, glideStep = 0; ///< hammer-ons and slides: octaves away, share still to go
        bool slides = false;
        double shaken = 0;              ///< seconds of vibrato so far
        double handIn = 0;              ///< seconds until a note that falls is damped, or 0
        std::int64_t bentAt = 0;
        double sineOctave = 0, sineOctaveTo = 0, octaveSeen = 0;

        double string = 0;              ///< how much the string itself still rings
        double palmed = 0;              ///< 1 at the stroke, 0 later: a palm takes most at first
        double fall = 0;                ///< nepers a second
        double push = 0, pushHiss = 0;  ///< what a hammer-on still adds
        double open = 0;                ///< the filter: 1 at the stroke, 0 closed

        Line sawLevel, sineLevel, hiss, lowest, cut, cutHiss, blend;
        float level = 0;                ///< of the note, at the end of this tick
        float smoothSaw = 0, smoothSine = 0; ///< the levels without their corners
        Slide weight;                   ///< of the sine: 0 for the upper notes of a chord
        Turn saw, sine;
        std::uint32_t ahead = 0, aheadTo = 0; ///< by how much of a turn the saw leads its phase
        std::int32_t aheadStep = 0;
        int wave = Waves::kSine, was = Waves::kSine;
        float s1 = 0, s2 = 0, s3 = 0, s4 = 0; ///< the saw's filter
        float low = 0, h1 = 0, h2 = 0;  ///< and the noise's
        void hush() noexcept { s1 = s2 = s3 = s4 = low = h1 = h2 = 0; }
        Rng noise;
    };

    /** Nepers a second: what an open string loses by itself, and what the knob takes on top. */
    static double fadeOf (double hz) noexcept { return (4 + 0.07 * std::min (hz, 600.0)) / kNeper; }
    static double shorterAt (double decay) noexcept { return 1600 * (std::exp2 (-10 * decay) - 0x1p-10) / (1 - 0x1p-10) / kNeper; }
    /** A short note starts higher than a long one, so that the knob and the pitch change its length more than its loudness. */
    double evenOf (double hz) const noexcept
    {
        const auto energy = [] (double fall) { return (1 - std::exp (-0.6 * fall)) / (0.6 * fall); }; // in the first 0.3 s
        return std::pow (energy (1 + shorterAt (0.5)) / energy (fadeOf (hz) + shorter_), 0.3);
    }
    static double share (double seconds, double step) noexcept { return 1 - std::exp (-step / seconds); }
    static float ramp (float x) noexcept { return x * x * x * (x * (6 * x - 15) + 10); }
    std::uint32_t turnOf (double hz) const noexcept { return static_cast<std::uint32_t> (std::min (hz / rate_, 0.45) * 4294967296.0); }

    static int partialAt (int fret) noexcept;
    void control() noexcept;
    void turnKnobs() noexcept;
    void rank() noexcept;
    void begin (Voice&) noexcept;
    void aim (Voice&) noexcept;
    void place (Voice&) const noexcept;
    void placeSine (Voice&) const noexcept;
    float tuned (double hz) const noexcept { return static_cast<float> (std::tan (pi * std::min ({ hz, 14000.0, 0.4 * rate_ }) / rate_)); }
    float cutOf (const Voice&) const noexcept;
    std::uint32_t aheadOf (const Voice&) const noexcept;
    float cutHissOf (const Voice&) const noexcept;
    float weightOf (const Voice&) const noexcept;
    float edgeOf (const Voice&) const noexcept;
    float lowestOf (const Voice&) const noexcept;
    double pitchOf (const Voice& v) const noexcept { return v.note.hz * v.ratio; }
    void play (Voice&, float* out, int n) noexcept;
    void draw (Voice&, float* out, const float* gains, int n) noexcept;

    const Waves& waves_;
    Tuning tuning_ = Tuning::guitarStandard();
    std::array<float, kNumParams> param_ { 0, 0.5f, 0.5f, 0.2f, 0, 0.5f, 0.5f };
    std::array<Slide, 3> gains_;
    Slide octave_, decay_, tone_;
    std::array<Voice, kMaxStrings> voices_;
    std::int64_t position_ = 0;
    bool on_ = false;

    double rate_ = 48000, tick_ = 0.0007;
    int grid_ = kGrid, attack_ = 72;
    double gainGo_ = 1, knobGo_ = 1, rateGo_ = 1, palmFall_ = 0;
    float smoothGo_ = 1, noiseLow_ = 1, noiseGain_ = 1;
    // Worked out from the knobs once a tick.
    double octaves_ = 1, shorter_ = 0, hissFall_ = 0, closes_ = 0, floor_ = 700, floorHiss_ = 2400, evenHiss_ = 1;
    float drawn_[3][kGrid * kMostTimes] {}; ///< the gains of sine, saw and noise, sample by sample
};

//============================================================================== the hand
/** A finger that only touches the string at this fret leaves the partial that rests there. */
int Machine::partialAt (int fret) noexcept
{
    int partial = 2;
    double best = 1000;
    for (int n = 2; n <= 8 && fret > 0; ++n)
        for (int m = 1; m < n; ++m)
        {
            if (std::gcd (m, n) != 1) continue;
            const double away = std::abs (fret + 12 * std::log2 (1 - static_cast<double> (m) / n)) + 0.08 * n;
            if (away < best) { best = away; partial = n; }
        }
    return partial;
}

void Machine::stroke (const Stroke& s) noexcept
{
    if (s.string >= std::min (tuning_.strings, kMaxStrings)) return;
    auto& v = voices_[s.string];
    const float velocity = unit (s.velocity), palm = s.art == Articulation::Dead ? 1.0f : unit (s.palm);

    Asked a;
    a.hz = tuning_.frequency (s.string, std::min<int> (s.fret, kMaxFret));
    if (s.art == Articulation::NaturalHarmonic)
        a.hz = tuning_.frequency (s.string, 0) * partialAt (s.fret);
    if (s.finger.shakeCents > 0) a.shake = static_cast<double> (s.finger.shakeCents) / 1200;
    else if (s.art == Articulation::Vibrato) a.shake = (21 + 17 * static_cast<double> (velocity)) / 1200;
    a.palm = palm;
    a.dead = s.art == Articulation::Dead;
    // The strings' own law, so that both answer a player alike.
    a.level = std::pow (0.1f + 0.9f * velocity, 1.25f) * (s.up ? 0.94f : 1.0f) * (1 - 0.25f * palm) * (a.dead ? 0.5f : 1.0f);
    a.noise = a.level;
    a.opens = 0.35f + 0.65f * velocity;
    a.bendAt = std::isfinite (s.bendCents) ? static_cast<double> (s.bendCents) / 1200 : 0;
    a.bendStep = std::abs (a.bendAt) * tick_ / 0.14;
    if (a.bendAt != 0) a.backIn = std::max (0.0, static_cast<double> (s.finger.backSeconds));
    a.fall = std::max (0.0, static_cast<double> (s.finger.fallCents)) / 1200;
    if (s.finger.shakeCents > 0)
    {
        a.first = 0.45;
        a.more = 0.2;
        a.wait = std::max (0.6 * a.wait, (a.bendAt == 0 ? 0 : s.finger.arrives()) + 0.06);
    }
    if (a.bendAt != 0 && (s.finger.bendSeconds > 0 || s.finger.waitSeconds > 0))
    {
        a.curveOver (a.bendAt, s.finger.arrives() - static_cast<double> (s.finger.waitSeconds), tick_);
        a.bendIn = std::max (0.0, static_cast<double> (s.finger.waitSeconds));
    }
    if (s.art == Articulation::Scrape) a.level = 0; // the edge of a pick has no note

    const bool legato = s.art == Articulation::HammerOn || s.art == Articulation::PullOff || s.art == Articulation::Slide;
    const bool falling = std::exchange (v.handIn, 0.0) > 0;
    if (legato && v.active && v.choke == 0 && ! v.lifted && ! falling)
    {
        const float added = s.art == Articulation::Slide ? 0.0f : s.art == Articulation::HammerOn ? 0.3f : 0.42f;
        v.from = std::log2 (pitchOf (v) / a.hz);
        v.slides = s.art == Articulation::Slide;
        v.glide = 1;
        v.shaken = 0;
        v.glideStep = tick_ / (v.slides ? 0.02 + 0.025 * std::abs (v.from) * 12 : 0.004);
        v.string = std::max (v.string, static_cast<double> (added));
        v.push = std::max (0.0, evenOf (a.hz) * static_cast<double> (a.level * added) - static_cast<double> (v.level));
        v.pushHiss = std::max (0.0, evenHiss_ * static_cast<double> (a.noise * added) * 0.5 - static_cast<double> (v.hiss.to));
        v.open = std::max (v.open, static_cast<double> (added));
        a.level = v.note.level;
        v.note = a;
        rank();
        return;
    }

    v.next = a;
    v.lifted = false;
    if (! v.active)
    {
        v.active = true;
        v.sounding = false;
        v.left = 0;
    }
    if (v.choke == 0) // as long as the pick lies on the string: less for a hard stroke
        v.choke = v.chokeLength = std::max (8, static_cast<int> ((0.0022 - 0.001 * static_cast<double> (velocity)) * rate_));
    rank();
}

void Machine::release (const Release& r) noexcept
{
    if (r.string >= kMaxStrings) return;
    auto& v = voices_[r.string];
    if (v.note.fall > 0 && v.choke == 0 && v.active && ! v.lifted)
    {
        if (v.handIn > 0) return;
        v.note.curveOver (v.note.bend - v.note.fall, 0.22, tick_);
        v.note.backIn = 0;
        v.handIn = 0.13;
        return;
    }
    v.lifted = true;
    rank();
}

/** A host moves a slide in small steps. Each takes as long as the time since the last one, so they join up. */
void Machine::bend (int string, float cents) noexcept
{
    if (string < 0 || string >= kMaxStrings || ! std::isfinite (cents)) return;
    auto& v = voices_[static_cast<std::size_t> (string)];
    if (! v.active || v.lifted || v.handIn > 0) return;
    const double to = std::clamp (static_cast<double> (cents) / 1200, -3.0, 3.0), since = static_cast<double> (position_ - v.bentAt) / rate_;
    v.bentAt = position_;
    if (v.choke > 0) { v.next.bend = v.next.bendAt = to; return; }
    v.note.bendAt = to;
    v.note.backIn = 0;
    v.note.curve = 1;
    v.note.bendStep = std::abs (to - v.note.bend) * tick_ / (since > 0.04 ? 0.01 : std::max (since, 0.004));
}

/** The two lowest notes that sound carry the sine, the second one at half: more would only be mud after an amp. */
void Machine::rank() noexcept
{
    if (! on_) return;
    const auto hzOf = [this] (const Voice& v) { return v.choke > 0 ? v.next.hz : pitchOf (v); };
    const auto levelOf = [] (const Voice& v) { return v.choke > 0 ? v.next.level : v.level; };
    for (std::size_t i = 0; i < voices_.size(); ++i)
    {
        auto& v = voices_[i];
        if (! v.active || v.lifted) continue;
        const double hz = hzOf (v);
        const float least = 0.1f * levelOf (v);
        int under = 0;
        for (std::size_t j = 0; j < voices_.size(); ++j)
        {
            const auto& w = voices_[j];
            if (i == j || ! w.active || w.lifted || levelOf (w) <= least) continue;
            const double other = hzOf (w);
            if (other < hz || (other == hz && j < i)) ++under;
        }
        v.weight.to = under == 0 ? 1.0 : under == 1 ? 0.5 : 0.0;
    }
}

//============================================================================== time passes
/** Once a tick, for all voices: the knobs, and which notes are low. */
void Machine::control() noexcept
{
    const bool on = std::any_of (gains_.begin(), gains_.end(), [] (const Slide& g) { return g.now != 0 || g.to != 0; }), wakes = on && ! on_;
    on_ = on;
    if (! octave_.rests() || ! decay_.rests() || ! tone_.rests() || position_ == 0) turnKnobs();
    rank();
    if (wakes)
        for (auto& v : voices_)
            if (v.active && v.left > 0) place (v);
}

void Machine::turnKnobs() noexcept
{
    octaves_ = std::exp2 (octave_.next (knobGo_));
    const double tone = tone_.next (knobGo_);
    floor_ = 90 * std::exp2 (6 * tone);
    floorHiss_ = 600 * std::exp2 (4 * tone);
    const double decay = decay_.next (knobGo_);
    shorter_ = shorterAt (decay);
    const double hiss = 0.006 * std::exp2 (3.6 * decay);
    hissFall_ = 1 / hiss;
    closes_ = 1 / (0.012 * std::exp2 (3.5 * decay));
    // A closed filter leaves little of a noise.
    evenHiss_ = std::clamp (std::sqrt (0.0209 / hiss), 0.5, 2.0) * std::pow (10.0, (11.2 - 26.9 * tone + 9 * tone * tone) / 20);
}

/** Where the octave down would put the sine too low to be heard, it stays an octave higher. */
void Machine::placeSine (Voice& v) const noexcept
{
    v.octaveSeen = octave_.to;
    v.sineOctaveTo = octave_.to;
    while (v.note.hz * std::exp2 (v.sineOctaveTo) < 28) v.sineOctaveTo += 1;
}

// Low notes need more level to be as loud. These are the curve of the loudness meters turned round, for a sine
// and, summed over its harmonics, for a saw.
float Machine::weightOf (const Voice& v) const noexcept
{
    const double hz = pitchOf (v) * std::exp2 (v.sineOctave), u = 38.1 / std::max (hz, 10.0);
    return static_cast<float> (v.weight.now * std::min (1 + u * u, 2.7));
}

float Machine::edgeOf (const Voice& v) const noexcept
{
    return static_cast<float> (std::min (1 + std::pow (22 / std::max (pitchOf (v) * octaves_, 1.0), 1.3), 2.7));
}

/** How much of the saw's first harmonic to leave out: all of it where it only shakes the amp and is not heard. */
float Machine::lowestOf (const Voice& v) const noexcept
{
    return static_cast<float> (std::clamp ((32 - pitchOf (v) * octaves_) / 6, 0.0, 1.0));
}

/** Two filters open with the stroke: one for the saw, which follows the pitch, and one for the noise. */
float Machine::cutOf (const Voice& v) const noexcept
{
    const double hz = pitchOf (v) * octaves_, closed = floor_ * std::pow (hz / 55, 0.35);
    return tuned (std::sqrt (closed * closed + 1.69 * hz * hz) * std::exp2 (3.2 * static_cast<double> (v.note.opens) * v.open));
}

/** A filter that closes holds a wave back more and more, which is heard as a note that sags by 2 or 3 cents. So the
    saw runs ahead by as much as the filter takes from its lowest harmonic that is heard. */
std::uint32_t Machine::aheadOf (const Voice& v) const noexcept
{
    const double harmonic = v.sineOctaveTo > v.octaveSeen ? 2 : 1;
    const double u = std::tan (pi * std::min (harmonic * pitchOf (v) * octaves_ / rate_, 0.45)) / static_cast<double> (v.cut.to), most = 1 - u * u;
    const double late = std::atan2 (static_cast<double> (kDamp1) * u, most) + std::atan2 (static_cast<double> (kDamp2) * u, most);
    return static_cast<std::uint32_t> (late / (2 * pi * harmonic) * 4294967295.0);
}

float Machine::cutHissOf (const Voice& v) const noexcept
{
    return tuned (floorHiss_ * std::exp2 (1.2 * static_cast<double> (v.note.opens) * v.open));
}

/** What is only worked out while the machine is heard, at once and without a way there. */
void Machine::place (Voice& v) const noexcept
{
    const double saw = pitchOf (v) * octaves_;
    v.weight.snap();
    v.sawLevel.jump (v.level * edgeOf (v));
    v.sineLevel.jump (v.level * weightOf (v));
    v.smoothSaw = v.sawLevel.now;
    v.smoothSine = v.sineLevel.now;
    v.lowest.jump (lowestOf (v));
    v.cut.jump (cutOf (v));
    v.ahead = v.aheadTo = aheadOf (v);
    v.cutHiss.jump (cutHissOf (v));
    v.saw.jump (turnOf (saw));
    v.sine.jump (turnOf (pitchOf (v) * std::exp2 (v.sineOctave)));
    v.wave = v.was = Waves::forPitch (saw);
}

/** The pick has let go. */
void Machine::begin (Voice& v) noexcept
{
    v.hush();
    if (v.lifted) // before it even sounded
    {
        v.active = v.sounding = false;
        return;
    }
    v.note = v.next;
    v.sounding = true;
    v.attack = 0;
    v.left = grid_;
    v.from = v.glide = v.push = v.pushHiss = v.shaken = 0;
    v.ratio = std::exp2 (v.note.bend);
    v.string = v.palmed = v.open = 1;
    v.fall = 0;
    placeSine (v);
    v.sineOctave = v.sineOctaveTo;

    v.level = v.note.level * static_cast<float> (evenOf (v.note.hz));
    v.hiss.jump (v.note.noise * static_cast<float> (evenHiss_));
    if (on_) place (v);
    // The saw's edge and the top of the sine come at the moment at which the attack is over, whatever the pitch.
    // A quarter turn lies between the two, so that they add up to the same loudness at any mix.
    const auto attack = static_cast<std::uint32_t> (attack_);
    v.saw.phase = 0u - attack * turnOf (pitchOf (v) * octaves_);
    v.sine.phase = 0x40000000u - attack * turnOf (pitchOf (v) * std::exp2 (v.sineOctave));
    aim (v);
}

/** Where everything will be at the end of the next tick. */
void Machine::aim (Voice& v) noexcept
{
    // The pitch, moved as the string moves it.
    const double was = pitchOf (v) * octaves_;
    bool moves = false;
    double octaves = 0;
    if (v.glide > 0)
    {
        v.glide = std::max (0.0, v.glide - v.glideStep);
        double left = v.glide * v.glide * (3 - 2 * v.glide);
        if (v.slides) // the finger rolls from fret to fret
        {
            const double frets = left * v.from * 12, whole = std::floor (frets), part = frets - whole;
            left = v.from != 0 ? (whole + part * part * part * (part * (6 * part - 15) + 10)) / (v.from * 12) : 0;
        }
        octaves = v.from * left;
        moves = true;
    }
    auto& n = v.note;
    if (v.handIn > 0 && (v.handIn -= tick_) <= 0)
    {
        v.lifted = true;
        rank();
    }
    if (n.backIn > 0 && (n.backIn -= tick_) <= 0) n.curveOver (0, 0.16, tick_);
    if (n.curve < 1 && n.bendIn > 0) n.bendIn -= tick_;
    else if (n.curve < 1)
    {
        n.curve = std::min (1.0, n.curve + n.curveStep);
        n.bend = n.bendAt = n.curveFrom + (n.curveTo - n.curveFrom) * bendCurve (n.curve);
        moves = true;
    }
    else if (n.bend != n.bendAt)
    {
        n.bend += std::clamp (n.bendAt - n.bend, -n.bendStep, n.bendStep);
        if (std::abs (n.bendAt - n.bend) < 1e-9) n.bend = n.bendAt;
        moves = true;
    }
    if (n.shake > 0) // the finger waits, then pulls the string up and lets it back, wider each time
    {
        v.shaken += tick_;
        const double turn = std::max (0.0, (v.shaken - n.wait) * 5.5);
        octaves += n.shake * std::min (1.0, n.first + n.more * std::floor (turn)) * vibratoPush (turn - std::floor (turn));
        moves = true;
    }
    if (moves) v.ratio = std::exp2 (octaves + n.bend);
    if (v.octaveSeen != octave_.to) placeSine (v);
    v.sineOctave += (v.sineOctaveTo - v.sineOctave) * knobGo_;
    if (std::abs (v.sineOctaveTo - v.sineOctave) < 1e-6) v.sineOctave = v.sineOctaveTo;

    // The levels. The string's own fades in dB a second, as measured on the strings, and the knob's on top.
    const double kHz = std::min (n.hz / 1000, 0.6), palm = static_cast<double> (n.palm);
    const double own = fadeOf (n.hz) + (palm * (20 + 120 * kHz + (95 + 60 * kHz) * v.palmed) + (n.dead ? 250 : 0)) / kNeper;
    const double stop = v.lifted ? 175 : 0; // 60 dB in 40 ms
    v.palmed *= palmFall_;
    v.fall += (own + shorter_ * (1 + 1.5 * palm) + stop - v.fall) * rateGo_;
    v.string *= std::exp (-(own + stop) * tick_);
    v.open *= std::exp (-closes_ * (1 + 0.6 * palm) * tick_);
    const double add = 0.4 * v.push, addHiss = 0.4 * v.pushHiss;
    v.push -= add;
    v.pushHiss -= addHiss;
    v.level = v.level * static_cast<float> (std::exp (-v.fall * tick_)) + static_cast<float> (add);
    v.hiss.go (v.hiss.to * static_cast<float> (std::exp (-(hissFall_ * (1 + 0.5 * palm) + stop) * tick_)) + static_cast<float> (addHiss), grid_);
    v.hisses = std::max (v.hiss.now, v.hiss.to) > kGone;

    if (v.level < kGone && v.hiss.to < kGone && v.push + v.pushHiss < static_cast<double> (kGone))
    {
        v.sounding = false;
        v.hush();
        if (v.choke == 0 && (v.lifted || v.string < 1e-5)) v.active = false;
        return;
    }
    v.sounding = true;
    if (! on_) return;

    if (v.choke == 0) v.weight.next (knobGo_);
    v.sawLevel.go (v.level * edgeOf (v), grid_);
    v.sineLevel.go (v.level * weightOf (v), grid_);
    v.lowest.go (lowestOf (v), grid_);
    v.cut.go (cutOf (v), grid_);
    v.ahead = v.aheadTo;
    v.aheadTo = aheadOf (v);
    v.aheadStep = static_cast<std::int32_t> (v.aheadTo - v.ahead) / grid_;
    if (v.hisses) v.cutHiss.go (cutHissOf (v), grid_);
    const double saw = pitchOf (v) * octaves_;
    v.saw.go (turnOf (saw), grid_);
    v.sine.go (turnOf (pitchOf (v) * std::exp2 (v.sineOctave)), grid_);
    v.was = v.wave;
    v.wave = Waves::forPitch (std::max (was, saw));
    v.blend.jump (0);
    v.blend.go (1, grid_);
}

void Machine::play (Voice& v, float* out, int n) noexcept
{
    for (int done = 0; done < n && v.active;)
    {
        int part = n - done;
        if (v.left > 0) part = std::min (part, v.left);
        if (v.choke > 0) part = std::min (part, v.choke);
        if (on_ && v.sounding) draw (v, out + done, &drawn_[0][done], part);
        done += part;
        v.attack = std::min (v.attack + part, attack_);
        if (v.left > 0 && (v.left -= part) == 0)
        {
            v.left = grid_;
            aim (v);
        }
        if (v.choke > 0 && (v.choke -= part) == 0) begin (v);
    }
}

void Machine::draw (Voice& v, float* out, const float* gains, int n) noexcept
{
    constexpr int kRow = kGrid * kMostTimes;
    float hand[kRow];
    std::fill_n (hand, n, 1.0f);
    if (v.attack < attack_)
        for (int i = 0; i < n; ++i) hand[i] = ramp (static_cast<float> (std::min (v.attack + i, attack_)) / static_cast<float> (attack_));
    if (v.choke > 0)
        for (int i = 0; i < n; ++i) hand[i] *= ramp (static_cast<float> (v.choke - i) / static_cast<float> (v.chokeLength));

    const auto &rich = waves_[v.wave], &before = waves_[v.was], &sine = waves_[Waves::kSine];
    const bool blends = v.wave != v.was, rumbles = v.lowest.to > 0 || v.lowest.step != 0;
    float s1 = v.s1, s2 = v.s2, s3 = v.s3, s4 = v.s4, smoothSaw = v.smoothSaw, smoothSine = v.smoothSine, low = v.low, h1 = v.h1, h2 = v.h2;
    auto saw = v.saw, weight = v.sine;
    auto ahead = v.ahead;

    for (int i = 0; i < n; ++i)
    {
        v.sawLevel.now += v.sawLevel.step;
        smoothSaw += (v.sawLevel.now - smoothSaw) * smoothGo_;
        v.sineLevel.now += v.sineLevel.step;
        smoothSine += (v.sineLevel.now - smoothSine) * smoothGo_;

        ahead += static_cast<std::uint32_t> (v.aheadStep);
        const auto at = saw.next() + ahead;
        float x = rich (at);
        if (blends)
        {
            v.blend.now += v.blend.step;
            const float y = before (at);
            x = y + (x - y) * v.blend.now;
        }
        if (rumbles)
        {
            v.lowest.now += v.lowest.step;
            x -= sine (at) * v.lowest.now;
        }
        x *= smoothSaw * gains[kRow + i];

        v.cut.now += v.cut.step;
        const float g = v.cut.now, d1 = 1 + g * (g + kDamp1), d2 = 1 + g * (g + kDamp2), one = 1 / (d1 * d2);
        const float a = one * d2 * (s1 + g * (x - s2)), b = s2 + g * a;
        s1 = 2 * a - s1;
        s2 = 2 * b - s2;
        const float c = one * d1 * (s3 + g * (b - s4));
        float y = s4 + g * c;
        s3 = 2 * c - s3;
        s4 = 2 * y - s4;

        if (v.hisses)
        {
            const float white = v.noise.bipolar();
            const float half = (white - low) * noiseLow_, under = low + half;
            low = under + half;
            v.hiss.now += v.hiss.step;
            v.cutHiss.now += v.cutHiss.step;
            const float in = (white - under) * noiseGain_ * v.hiss.now * gains[2 * kRow + i];
            const float h = v.cutHiss.now, e = (h1 + h * (in - h2)) / (1 + h * (h + kDamp1)), f = h2 + h * e;
            h1 = 2 * e - h1;
            h2 = 2 * f - h2;
            y += f;
        }

        out[i] += (y + sine (weight.next()) * smoothSine * gains[i]) * hand[i]; // after the filters, which would ring on
    }
    v.s1 = s1; v.s2 = s2; v.s3 = s3; v.s4 = s4;
    v.smoothSaw = smoothSaw;
    v.smoothSine = smoothSine;
    v.low = low; v.h1 = h1; v.h2 = h2;
    v.saw = saw;
    v.ahead = ahead;
    v.sine = weight;
}

void Machine::process (float* mono, int n) noexcept
{
    std::fill_n (mono, n, 0.0f);
    while (n > 0)
    {
        const int at = static_cast<int> (position_ % grid_), run = std::min (n, grid_ - at);
        if (at == 0) control();
        if (on_)
            for (int i = 0; i < run; ++i)
                for (std::size_t k = 0; k < gains_.size(); ++k)
                    drawn_[k][i] = static_cast<float> (gains_[k].next (gainGo_));
        for (auto& v : voices_)
            if (v.active) play (v, mono, run);
        position_ += run;
        mono += run;
        n -= run;
    }
}

} // namespace

std::unique_ptr<MachineLayer> makeMachine() { return std::make_unique<Machine>(); }

} // namespace tkt
