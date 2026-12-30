// Parts of this file (the palm's n-squared law, the signed pickup comb, the way strokes differ from each other,
// the scrape's knock for every turn of the winding with its speeds, and two fingers that take turns) are adapted
// from TapparSAW's engine/GuitarString.h, GuitarPickup.h and Guitar.h, under this licence:
//
// MIT License
//
// Copyright (c) 2026 the TapparSAW author
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
#include "ModelledStrings.h"
#include "F4.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <numbers>
#include <numeric>
#include <utility>

namespace tkt {

using std::numbers::pi;
static constexpr double kNeper = 8.685889638; // dB
static constexpr double kTopHz = 6500;        // the last partial; recordings hold nothing of the string above
static constexpr float kGone = 1.0e-7f;       // -140 dB
static constexpr float kSteepest = 2.0f;      // radians a sample: 14 kHz at 44.1 kHz
static constexpr double kBite = 450;          // dB a second: how fast a thumb takes what it stops
static constexpr double kScrape = 14;         // a scrape is about as loud as a chug
static constexpr double kFirst = 0.45;        // seconds of a note over which kinds and techniques are equally loud

namespace {
/** How a stroke and a pickup meet a string of one length: what partial k at f Hz gets from them. */
struct Meeting
{
    const InstrumentSpec& spec;
    double place, q, coils, corner;

    double operator() (int k, double f) const noexcept
    {
        const double comb = 0.5 * (std::sin (k * pi * (q - coils)) + std::sin (k * pi * (q + coils)));
        const double heard = comb + std::copysign (0.06, comb);
        const double u = f / corner, r = f / spec.coilHz, c = f / spec.cableHz;
        double pick = std::sin (k * pi * place) / k * std::pow (1 + u * u, -spec.pickSlope);
        if (spec.hammer > 0) pick *= std::sqrt (1 + spec.hammer * k * k);
        const double coil = 1 / std::sqrt ((1 - r * r) * (1 - r * r) + r * r / (spec.coilQ * spec.coilQ)) / std::sqrt (1 + c * c);
        return pick * heard * coil;
    }
};

}

//============================================================================== setting up
void ModelledStrings::prepare (double sampleRate, int)
{
    rate_ = sampleRate;
    grid_ = kGrid * std::max (1, static_cast<int> (std::lround (sampleRate / 48000.0)));
    reset (1);
}

void ModelledStrings::reset (std::uint64_t seed) noexcept
{
    position_ = 0;
    second_ = false;
    seed_ = seed;
    lastStroke_ = std::numeric_limits<std::int64_t>::min() / 2; // a rest: the first finger begins
    for (std::size_t i = 0; i < kMaxStrings; ++i)
    {
        auto& v = voices_[i];
        v = {};
        v.strokeRng.reset (seed, 2 * i);
        v.noiseRng.reset (seed, 2 * i + 1);
    }
}

/** The spec whose pitch lies nearest the string's tuning. */
const StringSpec& ModelledStrings::specOf (int string) const noexcept
{
    const int note = tuning_.midi[static_cast<std::size_t> (string)];
    int best = std::min (string, spec_->count - 1);
    if (tuning_.strings != spec_->count)
        for (int i = 0; i < spec_->count; ++i)
            if (std::abs (spec_->strings[i].midi - note) < std::abs (spec_->strings[best].midi - note)) best = i;
    return spec_->strings[best];
}

//============================================================================== a stroke
/** Fills in every partial: its pitch, how loud the stroke makes it, and how it fades. */
void ModelledStrings::shape (Partials& p, const Stroke& s, const StringSpec& string, double hz, Rng& rng, float strength, float energy, bool picked, const Way& way) noexcept
{
    const double openHz = tuning_.frequency (s.string, 0), chosenHz = 440.0 * std::exp2 ((string.midi - 69) / 12.0);
    const double shorter = std::exp2 (s.fret / 12.0);
    // The palm takes the higher partials, so the pitch is heard from lower ones, and the hand's weight pulls those up.
    const double tuned = spec_->tunedOn * (1 - 0.55 * std::clamp (static_cast<double> (s.palm), 0.0, 1.0));
    const double B = std::min (0.01, string.stiffness * (chosenHz / openHz) * (chosenHz / openHz) * shorter * shorter);

    // This stroke's own hand: a little nearer the bridge or the neck, flatter or on the edge of the pick.
    // Always the same number of draws, whatever the stroke, so that one stroke never shifts the next.
    const double wander = rng.gaussian(), edge = rng.gaussian(), lean = rng.gaussian(), wear = rng.gaussian();
    const double palm = std::clamp (static_cast<double> (s.palm), 0.0, 1.0);
    const auto fold = [] (double x) { x = std::min (x, 1.0); return std::max (0.02, x > 0.5 ? 1 - x : x); };
    const auto meet = [&] (const InstrumentSpec& spec, double reach, double sharpness)
    {
        const double nominal = spec.pickNear + spec.pickSpan * std::clamp (static_cast<double> (s.position), 0.0, 1.0);
        return Meeting { spec, fold (nominal * std::exp2 (0.12 * wander + (s.up ? -0.06 : 0.0)) * shorter * reach),
                         spec.pickupPlace * shorter, 0.5 * spec.pickupCoils * shorter,
                         spec.pickHz * std::pow (0.45 + 0.9 * static_cast<double> (strength), 1.2) * std::exp2 (0.28 * edge + (s.up ? 0.1 : 0.0)) * (picked ? 1.0 : 0.6) * sharpness };
    };
    auto meeting = meet (*spec_, way.reach, way.edge);
    if (way.partial > 0) // the thumb is just beside the pick, and nobody picks where the partial stands still
    {
        const double turns = way.thumb ? way.partial * way.node : std::round (way.partial * meeting.place);
        if (way.thumb || std::abs (way.partial * meeting.place - turns) < 0.15) meeting.place = std::max (0.02, (std::max (turns, 1.0) - 0.15) / way.partial);
    }
    // Any other kind, and every touched string, is made as loud as the first kind's plain stroke.
    const bool weighed = spec_ != kinds_[0] || way.partial > 0;
    const auto plain = meet (*kinds_[0], 1, 1);
    double like[kPartials] {}, likeSum = 0;
    const double square = spec_->fadeSquare * (string.wound ? 1.0 : spec_->plainSquare);
    const double pull = spec_->palmPull * std::pow (hz / 140.0, spec_->palmPitch) * (string.wound ? 1.0 : 1.4);

    // The same fret always has the same character: its generator starts from the string and the fret.
    Rng fret (static_cast<std::uint64_t> (s.string) * 64 + s.fret, 77);

    const double nyquist = std::min (kTopHz, 0.45 * rate_);
    double sum = 0;
    int n = 0;
    for (int k = 1; k <= kPartials; ++k)
    {
        const double touch = rng.gaussian(), own = std::exp2 (0.25 * fret.bipolar());
        const double f = hz * k * std::sqrt ((1 + B * k * k) / (1 + B * tuned * tuned));
        const auto i = static_cast<std::size_t> (kPlane + k - 1);
        if (f > nyquist) { p.level[i] = 0; continue; } // the draws above still happen
        n = k;

        const double flesh = 1 / (1 + palm * spec_->palmFlesh * (f / 1000) * (f / 1000));
        const double steady = meeting (k, f) * flesh;
        sum += steady * steady;
        // Each partial strays by itself, the higher the more: 0.3 dB on the first, 3 dB from the eighth up.
        const double stray = std::exp2 ((0.5 * std::min (1.0, 0.1 + 0.13 * (k - 1)) * touch) + 0.12 * lean * std::log2 (static_cast<double> (k)));
        p.level[i] = static_cast<float> (steady * stray);
        if (weighed)
        {
            const double usual = plain (k, f) * flesh;
            likeSum += usual * usual;
            like[k - 1] = usual * stray;
        }

        const double kHz = f / 1000;
        const double x = pull * k * k;
        p.turn[i] = static_cast<float> (2 * pi * f / rate_);
        p.open[i] = static_cast<float> ((spec_->fadeLow + spec_->fadeLinear * kHz + square * kHz * kHz) * own * (1 + 0.1 * wear) / kNeper / rate_);
        p.palm[i] = static_cast<float> (x / std::sqrt (1 + x * x / (spec_->palmMost * spec_->palmMost)) / kNeper / rate_);
        p.hand[i] = static_cast<float> (1100 * std::pow (std::max (f, 60.0) / 60, 0.25) / kNeper / rate_);
        if (s.art == Articulation::Dead)
            p.palm[i] += static_cast<float> (330 * std::pow (f / 250, 0.35) / kNeper / rate_);
    }
    p.lanes = (kPlane + n + 3) / 4 * 4;
    for (int i = kPlane + n; i < p.lanes; ++i) p.level[i] = p.turn[i] = p.open[i] = p.palm[i] = p.hand[i] = 0;

    // As loud as the last string: the strength decides, not where the pick happened to land.
    float gain = energy / static_cast<float> (std::sqrt (std::max (sum, 1e-20)));
    float bite[kPlane] {};
    if (weighed)
    {
        const double held = s.art == Articulation::Dead ? 1 : palm;
        const auto loud = [&] (double level, std::size_t i) // what is heard of a partial in the first moments, not only at the start
        {
            const double d = 2 * kFirst * rate_ * (static_cast<double> (p.open[i]) + held * static_cast<double> (p.palm[i]));
            return level * level * (d > 1e-6 ? (1 - std::exp (-d)) / d : 1.0);
        };
        double want = 0, have = 0;
        for (int k = 1; k <= n; ++k) want += loud (like[k - 1], static_cast<std::size_t> (kPlane + k - 1));
        if (way.partial > 0) touch (p, n, way, bite);
        for (int k = 1; k <= n; ++k)
        {
            const auto i = static_cast<std::size_t> (kPlane + k - 1);
            have += loud (static_cast<double> (p.level[i]), i);
        }
        gain = energy * way.share * static_cast<float> (std::sqrt (want / std::max (have * likeSum, 1e-30)));
    }
    for (int i = kPlane; i < p.lanes; ++i) p.level[i] *= gain;

    // The string's second plane: weaker, slower to fade, a few hundredths of a hertz away. A held note swells.
    for (int i = 0; i < kPlane; ++i)
    {
        const double side = fret.bipolar(), far = fret.uniform();
        const int j = kPlane + i;
        const bool there = i < n;
        const double share = 0.16 * (1 - palm);
        const double beat = std::copysign (0.04 + 0.12 * far, side) * (1 + 0.2 * i);
        p.level[i] = there ? p.level[j] * static_cast<float> (share) : 0;
        p.turn[i] = there ? p.turn[j] + static_cast<float> (2 * pi * beat / rate_) : 0;
        p.open[i] = there ? 0.5f * p.open[j] : 0;
        p.palm[i] = there ? p.palm[j] : 0;
        p.hand[i] = there ? p.hand[j] : 0;
        if (there) p.level[j] *= static_cast<float> (1 - share);
        if (bite[i] != 0) // under a thumb this place holds what is cut short, beside what stays
        {
            p.level[i] = bite[i] * gain;
            p.open[i] = p.open[j] + static_cast<float> (kBite / kNeper / rate_);
        }
    }
}

/** The partial that a finger brings out where it touches the open string. The frets lie close to the nodes, not on
    them; the finger finds the nearest one, and of two alike the one that rings better. */
ModelledStrings::Way ModelledStrings::touchFinger (int fret) const noexcept
{
    Way way;
    way.partial = 2; // nothing asked for: the octave, in the middle of the string
    way.node = 0.5;
    double best = 1000;
    for (int n = 2; n <= 8 && fret > 0; ++n)
        for (int m = 1; m < n; ++m)
        {
            if (std::gcd (m, n) != 1) continue;
            const double share = static_cast<double> (m) / n, away = std::abs (fret + 12 * std::log2 (1 - share)) + 0.08 * n;
            if (away < best) { best = away; way.partial = n; way.node = share; }
        }
    way.share = 0.6f;
    return way;
}

/** The partial that the side of the thumb brings out, right behind the pick: the nearer the bridge, the higher.
    Fretting shortens the string under a hand that stays, so the same hand gives a lower one there. */
ModelledStrings::Way ModelledStrings::touchThumb (const Stroke& s, double hz) const noexcept
{
    double place = (spec_->pickNear + spec_->pickSpan * std::clamp (static_cast<double> (s.position), 0.0, 1.0) + 0.012) * std::exp2 (s.fret / 12.0);
    place = std::min (place, 1.0);
    if (place > 0.5) place = 1 - place;
    const int most = std::clamp (static_cast<int> (1400 / hz), 3, 24); // higher ones die before they are heard as a squeal
    Way way;
    way.partial = std::clamp (static_cast<int> (std::lround (1 / std::max (place, 0.01))), 3, most);
    way.node = 1.0 / way.partial;
    way.thumb = true;
    way.edge = 1.1;
    way.share = 0.6f;
    return way;
}

/** A light touch stops every partial that moves where it is, and leaves those that have a node there. A finger waits
    until they are gone. A thumb has passed after a moment: a little of each stays, the start is whole. */
void ModelledStrings::touch (Partials& p, int n, const Way& way, float* bite) const noexcept
{
    const auto rings = std::abs (p.level[std::min (kPlane + way.partial, kLanes) - 1]);
    const double least = std::pow (std::sin (pi / way.partial), 2);
    for (int k = 1; k <= n; ++k)
    {
        if (k % way.partial == 0) continue;
        const int i = kPlane + k - 1;
        const double moves = std::pow (std::sin (k * pi * way.node), 2);
        if (! way.thumb)
        {
            p.level[i] = std::copysign (std::min (0.4f * std::abs (p.level[i]), 0.8f * rings), p.level[i]);
            p.open[i] += static_cast<float> (1100 * std::max (0.6, moves) / kNeper / rate_);
            continue;
        }
        const float whole = std::abs (p.level[i]);
        const float cut = std::min (0.5f * whole, 0.35f * rings), stays = std::min (whole * static_cast<float> (std::pow (10.0, -std::min (46.0, 30 * moves / least) / 20)), (k == 1 ? 0.04f : 0.07f) * rings);
        if (k <= kPlane)
        {
            bite[k - 1] = std::copysign (cut, p.level[i]);
            p.level[i] = std::copysign (stays, p.level[i]);
        }
        else // up here a partial has one place only
        {
            p.level[i] = std::copysign (0.6f * cut, p.level[i]); // skin takes the top first
            p.open[i] += static_cast<float> (kBite / kNeper / rate_);
        }
    }
}

void ModelledStrings::stroke (const Stroke& asked) noexcept
{
    if (asked.string >= std::min (tuning_.strings, kMaxStrings))
        return;
    Stroke s = asked;
    s.fret = std::min<std::uint8_t> (s.fret, kMaxFret);
    auto& v = voices_[s.string];
    const auto& string = specOf (s.string);

    const bool legato = s.art == Articulation::HammerOn || s.art == Articulation::PullOff || s.art == Articulation::Slide;
    const bool scrape = s.art == Articulation::Scrape;
    if (spec_->hand != Hand::Pick) s.up = false;
    Way way;
    if (s.art == Articulation::NaturalHarmonic) { way = touchFinger (s.fret); s.fret = 0; }

    const float velocity = std::clamp (s.velocity, 0.0f, 1.0f);
    const float heavier = v.strokeRng.gaussian(), late = v.strokeRng.bipolar(), sharp = v.strokeRng.gaussian();
    const double hz = tuning_.frequency (s.string, s.fret);
    const float energy = static_cast<float> (spec_->level) * std::pow (0.1f + 0.9f * velocity, 1.25f) * static_cast<float> (std::pow (10.0, string.trimDb / 20)) * std::exp2 (0.14f * heavier) * (s.up ? 0.94f : 1.0f);
    ++v.strokes;
    v.scrape.leaving = true;
    v.shake.depth = 0;
    for (auto& other : voices_) // a finger shakes a note on its own, not a chord
        if (other.shake.own && other.shake.wait > 0) other.shake.depth = 0;

    const bool rings = v.active && v.contact == 0 && v.portions == 0 && ! v.lifted && v.live > 0;
    // A dead note is a hand lying lightly along the string, not a palm at the bridge.
    if (s.art == Articulation::Dead) s.palm = 0.6f;

    const double was = v.hz * v.ratio;
    v.active = true;
    v.lifted = false;
    v.wound = string.wound;
    v.bend = 0;
    v.bendAt = static_cast<double> (s.bendCents) / 1200; // moved into place by tick()
    v.bendStep = std::abs (v.bendAt) * (grid_ / rate_) / 0.14; // a bend takes the string there in a seventh of a second
    const double arrives = v.bendAt == 0 ? 0 : s.finger.arrives();
    v.backIn = v.bendAt != 0 ? std::max (0.0, static_cast<double> (s.finger.backSeconds)) : 0;
    v.curve = 1;
    v.bendIn = 0;
    if (v.bendAt != 0 && (s.finger.bendSeconds > 0 || s.finger.waitSeconds > 0))
    {
        curveTo (v, v.bendAt, s.finger.arrives() - static_cast<double> (s.finger.waitSeconds));
        v.bendIn = std::max (0.0, static_cast<double> (s.finger.waitSeconds));
    }
    v.fall = std::max (0.0, static_cast<double> (s.finger.fallCents)) / 1200;
    v.handIn = 0;
    v.palmNext = s.art == Articulation::Dead ? 1.0f : std::clamp (s.palm, 0.0f, 1.0f);

    if (legato && rings)
    {
        // The string keeps ringing at a new length. A finger that lands or pulls away adds a little of its own.
        const float share = s.art == Articulation::Slide ? 0.0f : s.art == Articulation::HammerOn ? 0.3f : 0.42f;
        s.position = 0.9f;
        shape (v.next, s, string, hz, v.strokeRng, velocity * 0.7f, energy * share, false, {});
        v.slides = s.art == Articulation::Slide;
        v.from = std::log2 (was / hz);
        const double seconds = v.slides ? 0.02 + 0.025 * std::abs (v.from) * 12 : 0.004;
        v.glide = 1;
        v.crossed = 0;
        v.damped = 0;
        v.brush = 0;
        v.glideStep = grid_ / (seconds * rate_);
        v.struck = energy;
        v.hz = hz;
        v.sharp = 0;
        v.contact = 0;
        if (s.finger.shakeCents > 0) startShake (v, s.string, velocity, static_cast<double> (s.finger.shakeCents), arrives);
        else startTouch (v, s);
        commit (v);
        if (! v.slides)
            kick (v, v.clock, ring (v, 900, 0.0018), energy * 0.1f * static_cast<float> (spec_->click));
        else if (v.wound)
            burst (v.slide, 1500 + 60 * std::abs (v.from) * 12, 0.5, seconds, energy * 0.035f);
        return;
    }

    if (s.art == Articulation::PinchHarmonic) way = touchThumb (s, hz);
    const double gently = 1.3 - 0.6 * static_cast<double> (velocity);
    if (spec_->hand == Hand::Finger)
    {
        // Two fingers take turns. The second is a little weaker and rounder, and plucks a little further out.
        second_ = position_ - lastStroke_ < static_cast<std::int64_t> (0.7 * rate_) && ! second_;
        lastStroke_ = position_;
        if (second_) { way.share *= 0.92f; way.edge *= 0.87; way.reach = 1.035; }
    }
    shape (v.next, s, string, hz, v.strokeRng, velocity, energy, true, way); // for a scrape too: every stroke makes the same draws
    if (scrape) { v.next.lanes = 0; v.palmNext = 0; startScrape (v, s, energy); }
    if (s.art == Articulation::Vibrato || s.finger.shakeCents > 0) startShake (v, s.string, velocity, static_cast<double> (s.finger.shakeCents), arrives);

    // The pick lies on the string for a moment before it slips off: less for a hard stroke. A finger takes longer.
    const double contact = 0.0022 - 0.001 * static_cast<double> (velocity) + 0.0002 * static_cast<double> (late) + spec_->hold * gently;
    v.contact = std::max (8, static_cast<int> (contact * rate_));
    // Skin is on the string as the pick leaves a harmonic, too, and most of all under a thumb.
    const double loose = spec_->loose * (spec_->hand == Hand::Finger ? gently : 1);
    loosen (v, way.partial > 0 ? std::max (loose, way.thumb ? 2 * kSoft : kSoft) : loose);
    v.contactLow = static_cast<float> (32 / kNeper / v.contact);
    v.contactHigh = static_cast<float> (50 / kNeper / v.contact);
    // A hard stroke stretches the string: it starts a little sharp and settles. Fingers press unevenly.
    v.sharp = 3.5 / 1200 * static_cast<double> (velocity * velocity);
    if (s.art != Articulation::Vibrato && s.finger.shakeCents <= 0) startTouch (v, s);
    v.glide = 0;
    v.slides = false;
    v.hz = hz;
    v.struck = energy;
    v.from = s.fret == 0 ? 0 : std::clamp (1.2 * static_cast<double> (sharp), -3.0, 3.0) / 1200; // read by commit()
    strikeContacts (v, s, string, hz, scrape ? 0.0f : energy, way.partial == 0);
    tune (v);
}

/** Spreads a stroke over a few time constants of `seconds`, in portions like the answer of two equal low passes.
    That turns and weakens each partial by a known amount, which is made up for here: only the start gets rounder. */
void ModelledStrings::loosen (Voice& v, double seconds) noexcept
{
    v.portions = v.portionsNext = 0;
    if (seconds <= 0) return;
    v.every = std::max (1, static_cast<int> (std::lround (seconds * rate_ / 8)));
    v.keep = std::exp (-v.every / (seconds * rate_));
    v.portionsNext = static_cast<int> (12 * seconds * rate_ / v.every); // what is left then is 80 dB down
    const double a = v.keep, whole = 1 / ((1 - a) * (1 - a));
    for (int i = 0; i < v.next.lanes; ++i)
        v.next.level[i] *= static_cast<float> ((1 - 2 * a * std::cos (static_cast<double> (v.next.turn[i]) * v.every) + a * a) * whole);
}

/** The next portion of a stroke. Added at the zero of the swing like a whole one, so nothing jumps. */
void ModelledStrings::letGo (Voice& v) noexcept
{
    const double before = v.free;
    v.freeing += (1 - v.keep) * (1 - v.freeing);
    v.free += (1 - v.keep) * (v.freeing - v.free);
    if (--v.portions == 0) v.free = 1;
    v.until = v.every;
    const float part = static_cast<float> (v.free - before);
    for (int i = 0; i < v.next.lanes; ++i) v.re[i] += v.next.level[i] * part;
}

/** The pick has let go (or a finger has landed): the string takes its new shape. */
void ModelledStrings::commit (Voice& v) noexcept
{
    const int before = v.live, after = v.next.lanes;
    for (int i = 0; i < std::max (before, after); ++i)
    {
        if (i >= before) v.re[i] = v.im[i] = 0;
        if (i < after)
        {
            if (v.portionsNext == 0) v.re[i] += v.next.level[i]; // from the zero of its swing, so nothing jumps
            v.now.turn[i] = v.next.turn[i];
            v.now.open[i] = v.next.open[i];
            v.now.palm[i] = v.next.palm[i];
            v.now.hand[i] = v.next.hand[i];
        }
        else // a longer string's highest partials have no place on this one
            v.now.open[i] = v.now.hand[i] = static_cast<float> (2000 / kNeper / rate_);
    }
    v.live = std::max (before, after);
    v.contact = 0;
    if (v.portionsNext > 0)
    {
        v.portions = v.portionsNext;
        v.portionsNext = 0;
        v.freeing = v.free = 0;
        letGo (v);
    }
    v.palm = v.palmNext;
    v.hand = 0;
    v.moved = true;
    if (v.glide <= 0) v.ratio = std::exp2 (v.from + v.sharp + v.bend);
    else v.ratio = std::exp2 (v.from + v.bend);
    tune (v);
}

void ModelledStrings::release (const Release& r) noexcept
{
    if (r.string >= kMaxStrings) return;
    auto& v = voices_[r.string];
    if (! v.active || v.lifted) return;
    v.lifted = true;
    v.scrape.leaving = true;
    if (v.fall > 0 && v.contact == 0)
    {
        // The finger lets the pressure go on its way down the neck, and the note dies on the way.
        curveTo (v, v.bend - v.fall, 0.22);
        v.backIn = 0;
        v.handIn = 0.13;
        return;
    }
    // The hand coming down on the string: a dull knock, no more.
    if (v.live > 0 && v.contact == 0)
    {
        double loud = 0;
        for (int i = kPlane; i < std::min (v.live, kPlane + 24); ++i)
            loud += static_cast<double> (v.re[i] * v.re[i] + v.im[i] * v.im[i]);
        kick (v, v.clock, ring (v, 95 + 25 * static_cast<double> (v.strokeRng.uniform()), 0.009), 0.12f * static_cast<float> (std::sqrt (loud)));
    }
}

/** A host moves a slide in small steps, one a block or a tick. The string takes as long over each as the
    host took since the last one, so the steps join up to a line. */
void ModelledStrings::bend (int string, float cents) noexcept
{
    if (string < 0 || string >= kMaxStrings) return;
    auto& v = voices_[string];
    if (! v.active || v.lifted) return;
    const double to = std::clamp (static_cast<double> (cents) / 1200, -3.0, 3.0);
    v.bendAt = to;
    v.curve = 1;
    v.backIn = 0;
    const double since = static_cast<double> (v.clock - v.bentAt) / rate_;
    v.bentAt = v.clock;
    if (v.contact > 0) { v.bend = to; return; } // the pick still holds the string: it starts there
    const double seconds = since > 0.04 ? 0.01 : std::max (since, 0.004);
    v.bendStep = std::abs (to - v.bend) * (grid_ / rate_) / seconds;
}

//============================================================================== what touches the string
int ModelledStrings::ring (Voice& v, double hz, double seconds) noexcept
{
    const int i = v.nextRing;
    v.nextRing = (i + 1) % kRings;
    const double w = 2 * pi * hz / rate_, r = std::exp (-1 / (seconds * rate_));
    v.rings[i].c = static_cast<float> (r * std::cos (w));
    v.rings[i].s = static_cast<float> (r * std::sin (w));
    v.contactSound = true;
    return i;
}

void ModelledStrings::kick (Voice& v, std::int64_t at, int ringIndex, float level) noexcept
{
    if (v.kickCount < kKicks) v.kicks[v.kickCount++] = { at, ringIndex, level };
    v.contactSound = true;
}

void ModelledStrings::burst (Burst& b, double hz, double width, double seconds, float level) noexcept
{
    const double g = std::tan (pi * std::min (hz, 0.4 * rate_) / rate_);
    b.g = static_cast<float> (g);
    b.k = static_cast<float> (width);
    b.a1 = static_cast<float> (1 / (1 + g * (g + width)));
    b.fall = static_cast<float> (std::exp (-1 / (seconds * rate_)));
    b.level = level * static_cast<float> (std::sqrt (rate_ / 48000)); // the same power in the band at every rate
}

void ModelledStrings::strikeContacts (Voice& v, const Stroke& s, const StringSpec& string, double hz, float level, bool frets) noexcept
{
    auto& rng = v.strokeRng;
    const float a = rng.uniform(), b = rng.uniform(), c = rng.uniform(), d = rng.uniform(), e = rng.uniform(), f = rng.uniform();
    const auto letGo = v.clock + v.contact;
    const float palm = std::clamp (s.palm, 0.0f, 1.0f), force = std::clamp (s.velocity, 0.0f, 1.0f);
    v.kickCount = 0; // a stroke this soon after another one takes its place

    // The pick touches the string and then snaps off it. A pickup hears that dully, some 35 dB down.
    const float click = level * static_cast<float> (spec_->click) * (0.6f + 0.8f * a) * (0.4f + 0.6f * force);
    kick (v, v.clock, ring (v, spec_->tap * (1500 + 500 * static_cast<double> (b)), 0.0006), 0.25f * click);
    kick (v, letGo, ring (v, spec_->tap * (1250 + 500 * static_cast<double> (c)), 0.0011), click);
    kick (v, letGo, ring (v, spec_->tap * (2350 + 900 * static_cast<double> (b)), 0.0007), 0.8f * click);

    // The side of the hand and the pick push the string and the guitar down: the drum in a chug.
    const float thud = level * static_cast<float> (spec_->thud) * (0.25f + 0.75f * palm) * force * (0.8f + 0.4f * d);
    kick (v, letGo, ring (v, 78 + 14 * static_cast<double> (e), 0.028), thud);

    // The pick drags along the winding before it lets go.
    if (string.wound)
        burst (v.pick, 2300 + 900 * static_cast<double> (f), 0.8, 0.004, level * static_cast<float> (spec_->winding) * (0.5f + a) * force);

    // The thumb throws the string on the frets, and it bounces there twice before it is free. A knock takes a
    // fifth of a millisecond: metal on metal, but nothing over the pickup's reach.
    if (spec_->hand == Hand::Slap)
    {
        const int metal = ring (v, 1700 + 700 * static_cast<double> (d), 0.0016);
        float knock = level * static_cast<float> (spec_->slap) * (0.35f + 0.65f * force) * (1 - 0.55f * palm) * (0.8f + 0.4f * c);
        const auto apart = static_cast<std::int64_t> (std::lround (0.000045 * rate_));
        double at = 0;
        for (int i = 0; i < 3; ++i, at += 0.45 + 0.1 * static_cast<double> (rng.bipolar()), knock *= -0.45f)
            for (int j = 0; j < 4 && frets; ++j)
                kick (v, letGo + static_cast<std::int64_t> (at / hz * rate_) + j * apart, metal, knock * (j == 0 || j == 3 ? 0.125f : 0.375f));
        return;
    }

    // Struck hard, a slack low string swings wide enough to slap the frets for its first few turns.
    const float hard = (force - 0.72f) / 0.28f, slack = static_cast<float> (std::clamp (1.6 - hz / 80, 0.0, 1.0));
    if (hard > 0 && slack > 0)
    {
        const int metal = ring (v, 1500 + 900 * static_cast<double> (d), 0.0012);
        float swing = level * static_cast<float> (spec_->slap) * hard * slack * (1 - 0.55f * palm) * (0.35f + 1.3f * c);
        double at = 0.55 + 0.1 * static_cast<double> (e);
        for (int i = 0; i < 5; ++i, at += 1.0 + 0.04 * static_cast<double> (rng.bipolar()), swing *= 0.55f)
            kick (v, letGo + static_cast<std::int64_t> (at / hz * rate_), metal, swing);
    }
    else
        for (int i = 0; i < 5; ++i) rng.next();
}

//============================================================================== time passes
void ModelledStrings::tick (Voice& v) noexcept
{
    const double dt = grid_ / rate_;

    if (v.contact == 0)
    {
        if (v.lifted && v.handIn > 0) v.handIn -= dt;
        else if (v.lifted && v.hand < 1) { v.hand = std::min (1.0f, v.hand + static_cast<float> (dt / 0.004)); v.moved = true; }
        const float step = static_cast<float> (dt / 0.005);
        if (v.palm != v.palmNext) { v.palm = v.palm < v.palmNext ? std::min (v.palmNext, v.palm + step) : std::max (v.palmNext, v.palm - step); v.moved = true; }

        double octaves = 0;
        if (v.glide > 0)
        {
            v.glide = std::max (0.0, v.glide - v.glideStep);
            double left = v.glide * v.glide * (3 - 2 * v.glide);
            if (v.slides) // the finger rolls from fret to fret
            {
                const double frets = left * v.from * 12, whole = std::floor (frets), part = frets - whole;
                for (const int passed = static_cast<int> (std::abs (v.from) * 12 + 0.5 - std::abs (frets)); v.crossed < passed;) crossFret (v);
                left = v.from != 0 ? (whole + part * part * part * (part * (6 * part - 15) + 10)) / (v.from * 12) : 0;
            }
            octaves = v.from * left;
            if (v.glide <= 0) v.from = 0;
            v.moved = true;
        }
        else
        {
            octaves = v.from;
            if (std::abs (v.sharp) > 1e-6) { v.sharp *= std::exp (-dt / 0.09); octaves += v.sharp; v.moved = true; }
        }
        if (v.damped > 0 || v.brush > 0) // over a few milliseconds: flesh is soft
        {
            const double now = std::min (v.damped, dt / 0.002 / kNeper);
            v.damped -= now;
            v.brush = static_cast<float> (now / grid_);
            v.moved = true;
        }
        if (v.backIn > 0 && (v.backIn -= dt) <= 0) curveTo (v, 0, 0.16);
        if (v.curve < 1 && v.bendIn > 0) v.bendIn -= dt;
        else if (v.curve < 1)
        {
            v.curve = std::min (1.0, v.curve + v.curveStep);
            v.bend = v.bendAt = v.curveFrom + (v.curveTo - v.curveFrom) * bendCurve (v.curve);
            v.moved = true;
        }
        else if (v.bend != v.bendAt)
        {
            v.bend += std::clamp (v.bendAt - v.bend, -v.bendStep, v.bendStep);
            if (std::abs (v.bendAt - v.bend) < 1e-9) v.bend = v.bendAt;
            v.moved = true;
        }
        if (v.shake.depth > 0) { octaves += shaken (v.shake, dt); v.moved = true; }
        v.ratio = std::exp2 (octaves + v.bend);
        if (v.moved) tune (v);
    }
    if (v.scrape.on) steerScrape (v.scrape);

    while (v.live > 0 && v.portions == 0) // what has died away costs nothing, highest partials first
    {
        float e = 0;
        for (int i = v.live - 4; i < v.live; ++i) e = std::max (e, std::abs (v.re[i]) + std::abs (v.im[i]));
        if (e > kGone) break;
        v.live -= 4;
    }

    if (v.contactSound)
    {
        float e = v.pick.level + v.slide.level;
        for (auto& r : v.rings)
        {
            const float left = std::abs (r.re) + std::abs (r.im);
            if (left < kGone) r.re = r.im = 0;
            e = std::max (e, left);
        }
        if (e < kGone && v.kickCount == 0)
        {
            v.contactSound = false;
            for (auto& r : v.rings) r.re = r.im = 0;
            v.pick = v.slide = {};
        }
    }
    if (v.live == 0 && ! v.contactSound && ! v.scrape.on && v.contact == 0)
        v.active = false;
}

/** Coefficients from pitch, palm and hand. Short series: exact to a float for w under 1.2, and close
    enough to stay stable up to kSteepest. A slide far up stops the partials that would go beyond it. */
void ModelledStrings::tune (Voice& v) noexcept
{
    v.moved = false;
    const auto one = F4::all (1), ratio = F4::all (static_cast<float> (v.ratio)), palm = F4::all (v.palm), hand = F4::all (v.hand);
    const auto low = F4::all (v.contact > 0 ? v.contactLow : 0.0f), high = F4::all (v.contact > 0 ? v.contactHigh : 0.0f);
    const auto n = [] (double x) { return F4::all (static_cast<float> (x)); };
    const bool steep = v.ratio > 1.5;
    alignas (16) float turn[4], stop[4] = {};
    for (int i = 0; i < v.live; i += 4)
    {
        auto w = F4::load (v.now.turn + i) * ratio;
        if (steep)
        {
            w.store (turn);
            for (int j = 0; j < 4; ++j)
            {
                stop[j] = turn[j] > kSteepest ? 0.02f : 0.0f; // gone within a few milliseconds
                turn[j] = std::min (turn[j], kSteepest);
            }
            w = F4::load (turn);
        }
        const auto q = w * w;
        auto e = F4::load (v.now.open + i) + palm * F4::load (v.now.palm + i) + hand * F4::load (v.now.hand + i) + low + high * w;
        if (steep) e = e + F4::load (stop);
        if (v.brush > 0) // the lowest partial keeps ringing, the third above it and all higher ones lose the most
        {
            alignas (16) float brushed[4];
            for (int j = 0; j < 4; ++j) brushed[j] = v.brush * static_cast<float> (std::min (1.0, (i < kPlane ? i + j : i + j - kPlane) / 3.0));
            e = e + F4::load (brushed);
        }
        const auto r = one - e * (one - e * (n (0.5) - e * n (1.0 / 6)));
        const auto sine = w * (one + q * (n (-1.0 / 6) + q * (n (1.0 / 120) + q * (n (-1.0 / 5040) + q * (n (1.0 / 362880) + q * n (-1.0 / 39916800))))));
        const auto cosine = one + q * (n (-0.5) + q * (n (1.0 / 24) + q * (n (-1.0 / 720) + q * (n (1.0 / 40320) + q * (n (-1.0 / 3628800) + q * n (1.0 / 479001600))))));
        (r * sine).store (v.s + i);
        (r * cosine).store (v.c + i);
    }
}

void ModelledStrings::render (Voice& v, float* out, int n) noexcept
{
    if (v.live == 0) return;
    alignas (16) float sum[4 * 4 * kGrid]; // the grid is at most four times kGrid long
    const auto zero = F4::all (0);
    for (int i = 0; i < n; ++i) zero.store (sum + 4 * i);

    int k = 0;
    const auto run = [&]<int Many> ()
    {
        for (; k + 4 * Many <= v.live; k += 4 * Many)
        {
            F4 a[Many], b[Many], c[Many], s[Many];
            for (int j = 0; j < Many; ++j) { a[j] = F4::load (v.re + k + 4 * j); b[j] = F4::load (v.im + k + 4 * j); c[j] = F4::load (v.c + k + 4 * j); s[j] = F4::load (v.s + k + 4 * j); }
            for (int i = 0; i < n; ++i)
            {
                auto t = F4::load (sum + 4 * i);
                for (int j = 0; j < Many; ++j)
                {
                    t = t + b[j]; // heard before it turns, so a stroke starts from zero
                    const auto x = a[j] * c[j] - b[j] * s[j];
                    b[j] = a[j] * s[j] + b[j] * c[j];
                    a[j] = x;
                }
                t.store (sum + 4 * i);
            }
            for (int j = 0; j < Many; ++j) { a[j].store (v.re + k + 4 * j); b[j].store (v.im + k + 4 * j); }
        }
    };
    run.template operator()<3>();
    run.template operator()<1>();

    for (int i = 0; i < n; ++i)
        out[i] += (sum[4 * i] + sum[4 * i + 1]) + (sum[4 * i + 2] + sum[4 * i + 3]);
}

//============================================================================== vibrato and the pick along the string
void ModelledStrings::startShake (Voice& v, int string, float velocity, double cents, double after) noexcept
{
    auto& s = v.shake;
    s.own = false;
    s.rng.reset (seed_, 32 * v.strokes + static_cast<std::uint64_t> (string)); // its own: how long it lasts must not move the next stroke
    s.wait = 0.22 + 0.1 * static_cast<double> (s.rng.uniform());
    s.depth = (21 + 17 * static_cast<double> (velocity)) / 1200;
    s.usual = 5.5 + 0.3 * static_cast<double> (s.rng.bipolar());
    s.speed = s.usual;
    s.first = s.reach = 0.6;
    s.more = 0.25;
    s.turn = 0;
    s.count = 0;
    if (cents <= 0) return;
    // As wide as it is written, and it grows into that. A bend arrives first.
    s.depth = cents / 1200;
    s.first = s.reach = 0.45;
    s.more = 0.2;
    s.wait = std::max (0.6 * s.wait, after + 0.06);
}

/** A finger never only holds a note. It lands a little under the pitch and settles, and once the note has rung for a
    while on its own it starts to shake it, less and slower than a written vibrato. */
void ModelledStrings::startTouch (Voice& v, const Stroke& s) noexcept
{
    if (touch_ <= 0 || s.fret == 0 || s.palm > 0.15f || s.art == Articulation::Dead || s.art == Articulation::Scrape || s.art == Articulation::NaturalHarmonic)
        return;
    for (const auto& other : voices_)
        if (&other != &v && other.active && ! other.lifted) return;
    const double touch = static_cast<double> (touch_);
    auto& k = v.shake;
    k.rng.reset (seed_, 32 * v.strokes + static_cast<std::uint64_t> (s.string));
    k.wait = 0.28 + 0.2 * static_cast<double> (k.rng.uniform());
    k.depth = touch * (34 + 14 * static_cast<double> (k.rng.uniform())) / 1200; // players' own: 25 to 60 cents
    k.usual = k.speed = 4.9 + 0.4 * static_cast<double> (k.rng.bipolar());
    k.first = k.reach = 0.3;
    k.more = 0.14;
    k.turn = 0;
    k.count = 0;
    k.own = true;
    if (s.art == Articulation::Open || s.art == Articulation::PalmMute || s.art == Articulation::PinchHarmonic)
        v.sharp -= touch * (5 + 7 * static_cast<double> (k.rng.uniform())) / 1200;
}

/** The string lands on the next fret of a slide: a small knock, and the finger and the fret take from every partial but
    the lowest. Recordings lose 6 to 10 dB between 500 Hz and 2.5 kHz over a slide, most of it on the first frets. */
void ModelledStrings::crossFret (Voice& v) noexcept
{
    v.damped += 5.0 / (1 + v.crossed) / kNeper;
    ++v.crossed;
    kick (v, v.clock, ring (v, 1700, 0.0012), v.struck * 0.012f * static_cast<float> (spec_->click));
}

/** A bend that takes its own time: it starts and arrives softly. */
void ModelledStrings::curveTo (Voice& v, double octaves, double seconds) const noexcept
{
    v.curve = 0;
    v.curveStep = grid_ / rate_ / std::max (seconds, 0.02);
    v.curveFrom = v.bend;
    v.curveTo = octaves;
    v.bendAt = v.bend;
}

double ModelledStrings::shaken (Shake& s, double seconds) noexcept
{
    if (s.wait > 0) { s.wait -= seconds; return 0; }
    s.turn += s.speed * seconds;
    if (s.turn >= 1) // back at rest: the only place where the next push may differ
    {
        s.turn -= 1;
        ++s.count;
        s.speed = s.usual * (1 + 0.09 * static_cast<double> (s.rng.bipolar()));
        s.reach = std::min (1.0, s.first + s.more * s.count) * (1 + 0.13 * static_cast<double> (s.rng.bipolar()));
    }
    return s.depth * s.reach * vibratoPush (s.turn);
}

/** The speed over the winding, 90 to 950 turns a second, is TapparSAW's. */
void ModelledStrings::startScrape (Voice& v, const Stroke& s, float level) noexcept
{
    const auto last = v.scrape;
    auto& k = v.scrape;
    k = {};
    k.gain = last.gain; // one scrape may cut into another: its sound goes on from there
    k.carry = last.carry;
    k.s1 = last.s1; k.s2 = last.s2; k.c1 = last.c1; k.c2 = last.c2; k.z = last.z;
    k.on = true;
    k.wound = v.wound;
    const auto stream = 32 * v.strokes + static_cast<std::uint64_t> (s.string);
    k.turns.reset (seed_, stream);
    k.hiss.reset (seed_, stream + 16);
    const auto dice = [&] (double much) { return std::exp2 (much * static_cast<double> (k.turns.bipolar())); };
    k.step = grid_ / (0.5 * dice (0.15) * rate_);
    const double slow = 90 * dice (0.3), fast = 950 * dice (0.3);
    k.bend = 1.2 * dice (0.3);
    k.from = s.up ? slow : fast;
    k.octaves = std::log2 (s.up ? fast / slow : slow / fast);
    k.fromHz = s.up ? 900 : 3400;
    k.hzOctaves = std::log2 (s.up ? 3400.0 / 900 : 900.0 / 3400);
    double through = 0; // as loud through every pickup: the scrape's band on its way, and what the coil lets by
    for (const auto& [centre, share] : { std::pair { 3000.0, 0.55 }, std::pair { 2000.0, 0.3 }, std::pair { 1300.0, 0.15 } })
        for (double hz = 500; hz < 10000; hz *= 1.5)
        {
            const double x = hz / centre, f = hz / spec_->coilHz, c = hz / spec_->cableHz;
            const double band = 0.36 * x * x / ((1 - x * x) * (1 - x * x) + 0.36 * x * x);
            through += share * hz / 5000 * band / (((1 - f * f) * (1 - f * f) + f * f / (spec_->coilQ * spec_->coilQ)) * (1 + c * c));
        }
    k.level = level * static_cast<float> (kScrape / std::sqrt (through));
    const double g = std::tan (pi * std::min (spec_->coilHz, 0.4 * rate_) / rate_);
    k.cg = static_cast<float> (g);
    k.ca = static_cast<float> (1 / (1 + g * (g + 1 / spec_->coilQ)));
    k.cable = static_cast<float> (1 - std::exp (-2 * pi * spec_->cableHz / rate_));
    steerScrape (k);
}

void ModelledStrings::steerScrape (Scrape& k) noexcept
{
    const double way = std::pow (std::min (k.at, 1.0), k.bend);
    k.pace = k.from * std::exp2 (k.octaves * way) / rate_;
    const double g = std::tan (pi * std::min (k.fromHz * std::exp2 (k.hzOctaves * way), 0.4 * rate_) / rate_);
    k.g = static_cast<float> (g);
    k.k = 0.6f;
    k.a1 = static_cast<float> (1 / (1 + g * (g + 0.6)));

    // Fast is loud. It comes in and goes out over a few hundredths of a second, sooner when the hand is taken off.
    const double quick = k.octaves < 0 ? 1 - way : way;
    const double goal = static_cast<double> (k.level) * (0.4 + 0.6 * quick) * std::clamp (k.at / 0.03, 0.0, 1.0) * std::clamp ((1 - k.at) / 0.12, 0.0, 1.0);
    k.slope = static_cast<float> (((k.leaving ? static_cast<double> (k.gain) * 0.8 : goal) - static_cast<double> (k.gain)) / grid_);
    k.at += k.step;

    if ((k.leaving || k.at > 1) && k.gain < kGone && std::max ({ std::abs (k.s1), std::abs (k.s2), std::abs (k.c1), std::abs (k.c2), std::abs (k.z) }) < kGone)
        k.on = false;
}

void ModelledStrings::renderScrape (Scrape& k, float* out, int n) noexcept
{
    const float knock = k.wound ? static_cast<float> (rate_ / 48000) : 0.0f, hiss = (k.wound ? 0.1f : 0.05f) * static_cast<float> (std::sqrt (rate_ / 48000));
    for (int i = 0; i < n; ++i)
    {
        float in = k.carry + k.gain * hiss * k.hiss.bipolar();
        k.carry = 0;
        const double pace = k.pace * k.uneven;
        k.turn += pace;
        if (k.turn >= 1) // the wire was met between two samples, and is heard in both
        {
            k.turn = std::min (k.turn - 1, pace);
            const float share = static_cast<float> (k.turn / pace), hit = k.gain * knock * (0.4f + 1.2f * k.turns.uniform());
            in += hit * share;
            k.carry = hit * (1 - share);
            k.uneven = 1 + 0.35 * static_cast<double> (k.turns.bipolar());
        }
        k.gain += k.slope;

        const float v1 = k.a1 * (k.s1 + k.g * (in - k.s2)), v2 = k.s2 + k.g * v1;
        k.s1 = 2 * v1 - k.s1;
        k.s2 = 2 * v2 - k.s2;
        const float c1 = k.ca * (k.c1 + k.cg * (k.k * v1 - k.c2)), c2 = k.c2 + k.cg * c1;
        k.c1 = 2 * c1 - k.c1;
        k.c2 = 2 * c2 - k.c2;
        k.z += k.cable * (c2 - k.z);
        out[i] += k.z;
    }
}

void ModelledStrings::renderContacts (Voice& v, float* out, int n) noexcept
{
    for (int done = 0; done < n;)
    {
        const auto now = v.clock + done;
        int part = n - done;
        for (int j = 0; j < v.kickCount;)
        {
            if (v.kicks[j].at > now) { part = static_cast<int> (std::min<std::int64_t> (part, v.kicks[j].at - now)); ++j; continue; }
            v.rings[v.kicks[j].ring].re += v.kicks[j].level;
            v.kicks[j] = v.kicks[--v.kickCount];
        }
        // Ring by ring in a fixed order, so that where the parts are cut cannot change a sum.
        for (auto& r : v.rings)
        {
            if (r.re == 0 && r.im == 0) continue;
            float re = r.re, im = r.im;
            for (int i = 0; i < part; ++i)
            {
                out[done + i] += im;
                const float x = re * r.c - im * r.s;
                im = re * r.s + im * r.c;
                re = x;
            }
            r.re = re;
            r.im = im;
        }
        done += part;
    }

    if (v.pick.level <= 0 && v.slide.level <= 0) return;
    for (int i = 0; i < n; ++i) // both draw from one generator, so they take turns sample by sample
        for (auto* b : { &v.pick, &v.slide })
        {
            if (b->level <= 0) continue;
            const float in = b->level * v.noiseRng.bipolar();
            const float v1 = b->a1 * (b->s1 + b->g * (in - b->s2)), v2 = b->s2 + b->g * v1;
            b->s1 = 2 * v1 - b->s1;
            b->s2 = 2 * v2 - b->s2;
            out[i] += b->k * v1;
            b->level *= b->fall;
            if (b->level < 1e-8f) *b = {};
        }
}

void ModelledStrings::process (float* mono, int n) noexcept
{
    std::fill_n (mono, n, 0.0f);
    while (n > 0)
    {
        const int run = std::min (n, grid_ - static_cast<int> (position_ % grid_));
        for (auto& v : voices_)
        {
            if (! v.active) continue;
            for (int done = 0; done < run;)
            {
                const int part = v.contact > 0 ? std::min (run - done, v.contact) : v.portions > 0 ? std::min (run - done, v.until) : run - done;
                render (v, mono + done, part);
                if (v.contactSound) renderContacts (v, mono + done, part);
                if (v.scrape.on) renderScrape (v.scrape, mono + done, part);
                v.clock += part;
                done += part;
                if (v.contact > 0)
                {
                    if ((v.contact -= part) == 0) commit (v);
                }
                else if (v.portions > 0 && (v.until -= part) == 0)
                    letGo (v);
            }
        }
        position_ += run;
        mono += run;
        n -= run;
        if (position_ % grid_ == 0)
            for (auto& v : voices_)
                if (v.active) tick (v);
    }
}

} // namespace tkt
