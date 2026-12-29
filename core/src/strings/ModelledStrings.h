#pragma once
#include "StringSpec.h"
#include <tkt/Rng.h>
#include <tkt/StringInstrument.h>
#include <cstdint>

namespace tkt {

/** Struck strings as banks of partials (D16), with what touches them: pick, palm, frets, winding.

    One Voice per string. Each partial is a complex number turned and shrunk every sample, so pitch
    and fades may change at any time without a click: only coefficients change, never the state.

    Everything that moves is updated on a grid counted from the start of the stream, never from the
    host's blocks. That is what makes the output the same at every block size. */
class ModelledStrings final : public StringInstrument
{
public:
    explicit ModelledStrings (const InstrumentSpec& spec) noexcept : spec_ (spec), tuning_ (spec.tuning) {}

    void prepare (double sampleRate, int maxBlock) override;
    void reset (std::uint64_t seed) noexcept override;
    void setTuning (const Tuning& t) noexcept override { tuning_ = t; }
    void stroke (const Stroke&) noexcept override;
    void release (const Release&) noexcept override;
    void bend (int string, float cents) noexcept override;
    void process (float* mono, int n) noexcept override;

private:
    static constexpr int kPlane = 16;       // a second swing beside the lowest partials, in the first lanes
    static constexpr int kPartials = 128;
    static constexpr int kLanes = kPlane + kPartials;
    static constexpr int kGrid = 32;        // samples at 44.1 and 48 kHz; twice and four times that above
    static constexpr int kRings = 6, kKicks = 16;

    /** What a stroke gives the partials. Rates are nepers a sample. */
    struct Partials
    {
        alignas (16) float level[kLanes], turn[kLanes], open[kLanes], palm[kLanes], hand[kLanes];
        int lanes = 0;
    };

    struct Ring { float re = 0, im = 0, c = 0, s = 0; };          // a short damped sine: something hard was touched
    struct Kick { std::int64_t at = 0; int ring = 0; float level = 0; };
    struct Burst                                                    // band-passed noise that dies away
    {
        float level = 0, fall = 0, g = 0, k = 1, a1 = 0, s1 = 0, s2 = 0;
    };

    struct Voice
    {
        alignas (16) float re[kLanes], im[kLanes], c[kLanes], s[kLanes];
        Partials now, next;
        int live = 0;                       // lanes still sounding
        int contact = 0;                    // samples until the pick lets go; `next` then becomes `now`
        float contactLow = 0, contactHigh = 0;
        bool active = false, lifted = false, moved = false;
        float palm = 0, palmNext = 0, hand = 0;
        double ratio = 1;                   // pitch now against the fret's own
        double from = 0, glide = 0, glideStep = 0; // slides and hammer-ons: octaves away, share still to go
        double bend = 0, bendAt = 0, sharp = 0;    // octaves: now, where it is going, and the stroke's own
        double bendStep = 0;                // octaves a tick
        std::int64_t bentAt = 0;            // clock of the last bend()
        double hz = 0;                      // of the fret, without bends
        bool slides = false, wound = false;
        float struck = 0;                   // level of the last stroke
        std::int64_t clock = 0;
        Ring rings[kRings];
        Kick kicks[kKicks];
        int kickCount = 0, nextRing = 0;
        Burst pick, slide;
        bool contactSound = false;
        Rng strokeRng, noiseRng;            // decisions apart from audio noise, or the rate would change the playing
    };

    const StringSpec& specOf (int string) const noexcept;
    void shape (Partials&, const Stroke&, const StringSpec&, double hz, Rng&, float strength, float energy, bool picked) noexcept;
    void strikeContacts (Voice&, const Stroke&, const StringSpec&, double hz, float level) noexcept;
    void commit (Voice&) noexcept;
    void tick (Voice&) noexcept;
    void tune (Voice&) noexcept;
    void render (Voice&, float* out, int n) noexcept;
    void renderContacts (Voice&, float* out, int n) noexcept;
    int ring (Voice&, double hz, double seconds) noexcept;
    void kick (Voice&, std::int64_t at, int ring, float level) noexcept;
    void burst (Burst&, double hz, double width, double seconds, float level) noexcept;

    const InstrumentSpec& spec_;
    Tuning tuning_;
    Voice voices_[kMaxStrings];
    double rate_ = 48000;
    int grid_ = kGrid;
    std::int64_t position_ = 0;
};

} // namespace tkt
