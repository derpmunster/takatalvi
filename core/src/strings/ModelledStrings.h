#pragma once
#include "StringSpec.h"
#include <tkt/Rng.h>
#include <tkt/StringInstrument.h>
#include <cstdint>
#include <span>

namespace tkt {

/** Struck strings as banks of partials (D16), with what touches them: pick, palm, frets, winding.

    One Voice per string. Each partial is a complex number turned and shrunk every sample, so pitch
    and fades may change at any time without a click: only coefficients change, never the state.

    Everything that moves is updated on a grid counted from the start of the stream, never from the
    host's blocks. That is what makes the output the same at every block size. */
class ModelledStrings final : public StringInstrument
{
public:
    /** One spec for each kind of the instrument, in the order of setKind()'s numbers. They outlive it. */
    explicit ModelledStrings (std::span<const InstrumentSpec* const> kinds, int kind = 0) noexcept
        : kinds_ (kinds), spec_ (kinds[0]), tuning_ (kinds[0]->tuning) { ModelledStrings::setKind (kind); }

    void prepare (double sampleRate, int maxBlock) override;
    void reset (std::uint64_t seed) noexcept override;
    void setTuning (const Tuning& t) noexcept override { tuning_ = t; }
    /** The pickup and the hand are part of what a stroke gives its partials, so what rings keeps its own. */
    void setTouch (float touch) noexcept override { touch_ = touch; }
    void setKind (int kind) noexcept override { if (kind >= 0 && kind < static_cast<int> (kinds_.size())) spec_ = kinds_[static_cast<std::size_t> (kind)]; }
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

    /** What a stroke is played with beside its own numbers. */
    struct Way
    {
        int partial = 0;                    // a finger or the thumb touches the string at a node of this partial; 0 for neither
        double node = 0;                    // where, as a share of the sounding length
        bool thumb = false;                 // a pinch: a moment's touch, not a stop
        double reach = 1, edge = 1;         // against the hand's usual place and sharpness
        float share = 1;                    // loudness against a plain stroke
    };
    /** A finger that shakes the string: pushed up and let back, never down, no two pushes alike. */
    struct Shake
    {
        double wait = 0, depth = 0;         // seconds before it starts; octaves
        double usual = 0;                   // pushes a second
        double turn = 0, speed = 0, reach = 0; // this push: how far through it is, its own speed, share of the depth
        double first = 0.6, more = 0.25;    // the first push as a share of the depth, and what each one adds
        int count = 0;
        bool own = false;                   // the finger's own idea: only for a note that rings alone
        Rng rng;
    };
    /** The edge of the pick dragged along the winding: every turn of the wire is a small knock. */
    struct Scrape
    {
        bool on = false, leaving = false, wound = false;
        double at = 0, step = 0;            // how far along, and how much of it a tick is
        double from = 0, octaves = 0, bend = 1; // turns of the wire a second at first, how far that moves, and how evenly
        double fromHz = 0, hzOctaves = 0;   // and where the scrape is brightest
        double turn = 0, pace = 0, uneven = 1;
        float level = 0, gain = 0, slope = 0, carry = 0;
        float g = 0, k = 1, a1 = 0, s1 = 0, s2 = 0;     // the scrape's own band
        float cg = 0, ca = 0, c1 = 0, c2 = 0;           // the coil
        float cable = 0, z = 0;
        Rng turns, hiss;                    // apart, or the rate would change the playing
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
        double curve = 1, curveStep = 0, curveFrom = 0, curveTo = 0; // a bend with a time of its own: how far through it is
        double backIn = 0, bendIn = 0, fall = 0, handIn = 0; // seconds until it comes back, and until it starts; octaves as it is let go; seconds until the hand is down
        double hz = 0;                      // of the fret, without bends
        bool slides = false, wound = false;
        int crossed = 0;                    // frets under the finger so far in a slide
        float brush = 0;                    // and how fast they do, nepers a sample
        double damped = 0;                  // nepers that they still have to take from the high partials
        float struck = 0;                   // level of the last stroke
        std::int64_t clock = 0;
        Ring rings[kRings];
        Kick kicks[kKicks];
        int kickCount = 0, nextRing = 0;
        Burst pick, slide;
        int portions = 0, portionsNext = 0; // a finger lets go little by little: portions of `next` still to come; 0 for a pick
        int every = 1, until = 0;           // samples from one to the next
        double keep = 0, freeing = 0, free = 0;
        Shake shake;
        Scrape scrape;
        std::uint64_t strokes = 0;
        bool contactSound = false;
        Rng strokeRng, noiseRng;            // decisions apart from audio noise, or the rate would change the playing
    };

    const StringSpec& specOf (int string) const noexcept;
    void shape (Partials&, const Stroke&, const StringSpec&, double hz, Rng&, float strength, float energy, bool picked, const Way&) noexcept;
    Way touchFinger (int fret) const noexcept;
    Way touchThumb (const Stroke&, double hz) const noexcept;
    void touch (Partials&, int n, const Way&, float* bite) const noexcept;
    void startShake (Voice&, int string, float velocity, double cents, double after) noexcept;
    void startTouch (Voice&, const Stroke&) noexcept;
    void curveTo (Voice&, double octaves, double seconds) const noexcept;
    void crossFret (Voice&) noexcept;
    static double shaken (Shake&, double seconds) noexcept;
    void startScrape (Voice&, const Stroke&, float level) noexcept;
    void steerScrape (Scrape&) noexcept;
    void renderScrape (Scrape&, float* out, int n) noexcept;
    void strikeContacts (Voice&, const Stroke&, const StringSpec&, double hz, float level, bool frets) noexcept;
    void loosen (Voice&, double seconds) noexcept;
    static void letGo (Voice&) noexcept;
    void commit (Voice&) noexcept;
    void tick (Voice&) noexcept;
    void tune (Voice&) noexcept;
    void render (Voice&, float* out, int n) noexcept;
    void renderContacts (Voice&, float* out, int n) noexcept;
    int ring (Voice&, double hz, double seconds) noexcept;
    void kick (Voice&, std::int64_t at, int ring, float level) noexcept;
    void burst (Burst&, double hz, double width, double seconds, float level) noexcept;

    float touch_ = 0;
    std::span<const InstrumentSpec* const> kinds_;
    const InstrumentSpec* spec_;
    Tuning tuning_;
    Voice voices_[kMaxStrings];
    double rate_ = 48000;
    int grid_ = kGrid;
    std::int64_t position_ = 0;
    std::uint64_t seed_ = 1;
    std::int64_t lastStroke_ = 0;           // two fingers take turns over all the strings
    bool second_ = false;
};

} // namespace tkt
