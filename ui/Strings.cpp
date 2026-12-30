#include "Strings.h"
#include "Look.h"
#include <cmath>
#include <utility>

namespace ui {

using P = juce::Point<float>;

static constexpr float tau = juce::MathConstants<float>::twoPi;
static const juce::Colour still { 0xffdce8f6 }, halo { 0xff080c17 };
static constexpr float leastSwing = 0.22f; ///< millimetres: less than this nobody sees
static constexpr float bridgeReach = 10.0f; ///< the string goes on behind its saddle

void Strings::use (const Instrument& i)
{
    instrument_ = &i;
    strings_.fill ({});
}

void Strings::set (int string, const PlayModel::Sounding& now)
{
    auto& s = at (string);
    const bool struck = s.known && now.strokes != s.strokes;
    const bool other = struck || ! s.known || now.rings != s.rings;
    s.strokes = now.strokes;
    if (struck || now.rings)
    {
        if (struck || s.fret != now.fret) s.changed = true;
        s.fret = now.fret;
        s.palm = now.palm;
        s.bendTo = now.bendCents;
        if (other) s.bend = s.bendTo; // a new note begins where it is
    }
    if (! other)
        return;
    s.changed = true;
    s.rings = now.rings;
    const float low = 1.0f - static_cast<float> (string) / static_cast<float> (instrument_->strings - 1);
    if (struck)
    {
        s.swing = (1.9f + 2.7f * low) * (0.35f + 0.65f * now.velocity) * (1.0f - 0.6f * now.palm);
        s.glow = 1;
    }
    else if (! s.known && now.rings)
        s.glow = 1;
    s.known = true;
    // A hand that damps the string stops it nearly at once; one that is only touched by the palm goes on for a moment.
    s.tau = ! s.rings ? 0.05f : (0.5f + 0.9f * low) * (1.0f - 0.85f * s.palm);
}

void Strings::advance (double seconds)
{
    const auto dt = static_cast<float> (seconds);
    for (auto& s : strings_)
    {
        if (s.swing > 0)
        {
            s.swing *= std::exp (-dt / s.tau);
            s.phase += 7.0f * dt;
            s.phase -= std::floor (s.phase);
            if (s.swing < leastSwing) s.swing = 0;
            s.changed = true;
        }
        if (! s.rings && s.glow > 0)
        {
            s.glow = juce::jmax (0.0f, s.glow - dt / 0.18f);
            s.changed = true;
        }
        if (std::abs (s.bend - s.bendTo) > 0.5f)
        {
            s.bend += (s.bendTo - s.bend) * (1.0f - std::exp (-dt / 0.03f));
            if (std::abs (s.bend - s.bendTo) <= 0.5f) s.bend = s.bendTo;
            s.changed = true;
        }
    }
}

/** How far the finger has pushed the string aside, towards the middle of the neck. */
float Strings::push (int string) const noexcept
{
    const auto& s = at (string);
    if (! s.isPushed()) return 0;
    const float way = s.bend / 100.0f * 3.2f;
    return 2 * string < instrument_->strings ? -way : way;
}

juce::Rectangle<float> Strings::extent (int string) const
{
    const auto& i = *instrument_;
    const auto& s = at (string);
    const float x0 = -8, x1 = i.scale + bridgeReach + 2, y0 = i.stringY (string, 0), y1 = i.stringY (string, i.scale);
    const float room = juce::jmax (s.swing + i.gauge (string), i.spacing (i.scale) * 0.5f) + 1.0f;
    const float p = push (string);
    return juce::Rectangle<float>::leftTopRightBottom (x0, juce::jmin (y0, y1) - room + juce::jmin (0.0f, p), x1, juce::jmax (y0, y1) + room + juce::jmax (0.0f, p));
}

juce::Rectangle<float> Strings::takeChange (int string)
{
    auto& s = at (string);
    if (! std::exchange (s.changed, false))
        return {};
    auto now = extent (string);
    for (const auto& t : instrument_->tuners) // its light reaches up to the tuner
        if (t.string == string && (s.glow < 1 || s.drawn.isEmpty())) now = now.getUnion (juce::Rectangle<float> (t.post, P (0, now.getCentreY())).expanded (3.0f));
    return s.drawn.isEmpty() ? s.drawn = now : now.getUnion (std::exchange (s.drawn, now));
}

void Strings::draw (juce::Graphics& g, juce::Rectangle<float> area) const
{
    const auto& i = *instrument_;
    juce::Path shade;
    for (const auto& t : i.tuners) // a thin night line keeps each off what is under it
    {
        const float w = i.gauge (t.string) * 0.88f + 2.2f, end = i.scale + bridgeReach;
        shade.addLineSegment ({ t.post, { 0, i.stringY (t.string, 0) } }, w);
        if (push (t.string) == 0) shade.addLineSegment ({ { 0, i.stringY (t.string, 0) }, { end, i.stringY (t.string, end) } }, w);
    }
    shade.setUsingNonZeroWinding (true);
    g.setColour (halo);
    g.fillPath (shade);
    for (int s = 0; s < i.strings; ++s)
        if (area.getX() < 0 || extent (s).intersects (area)) drawString (g, s); // on the head they spread out
    for (int s = 0; s < i.strings; ++s)
        if (extent (s).intersects (area)) drawFinger (g, s);
}

void Strings::drawString (juce::Graphics& g, int string) const
{
    const auto& i = *instrument_;
    const auto& s = at (string);
    const float gauge = i.gauge (string) * 0.88f, end = i.scale + bridgeReach, place = s.place();
    const float x0 = s.glow > 0 && place > 0 ? i.fretX (place) : 0.0f, side = s.glow > 0 ? push (string) : 0.0f;
    const P nut { 0, i.stringY (string, 0) }, from { x0, i.stringY (string, x0) + side }, to { i.scale, i.stringY (string, i.scale) }, behind { end, i.stringY (string, end) };
    const auto light = colours::accent.interpolatedWith (juce::Colour (0xff6f8fae), 0.55f * s.palm);
    const auto lit = still.interpolatedWith (light, s.glow);

    juce::Path quiet, loud;
    const bool open = x0 <= 0;
    for (const auto& t : i.tuners)
        if (t.string == string) quiet.addLineSegment ({ t.post, nut }, gauge);
    if (! open) quiet.addLineSegment ({ nut, from }, gauge);
    g.setColour (still);
    g.fillPath (quiet);

    if (s.swing <= 0)
    {
        loud.addLineSegment ({ from, to }, gauge);
        loud.addLineSegment ({ to, behind }, gauge);
        g.setColour (lit);
        g.fillPath (loud);
        return;
    }

    // A moving string is a bundle of fine lines between the two ends of its swing.
    constexpr int steps = 28;
    std::array<float, steps + 1> x {}, y {}, first {}, second {};
    for (std::size_t k = 0; k < x.size(); ++k)
    {
        const float u = static_cast<float> (k) / static_cast<float> (steps);
        x[k] = from.x + (to.x - from.x) * u;
        y[k] = from.y + (to.y - from.y) * u;
        first[k] = s.swing * std::sin (tau * 0.5f * u);
        second[k] = 0.35f * s.swing * std::sin (tau * u) * std::cos (tau * s.phase);
    }
    const auto band = [&] (juce::Path& path, float low, float high, float middle, float half)
    {
        for (std::size_t k = 0; k < x.size(); ++k)
        {
            const P p { x[k], y[k] + low * first[k] + middle * second[k] - half };
            if (k == 0) path.startNewSubPath (p); else path.lineTo (p);
        }
        for (std::size_t k = x.size(); k-- > 0;) path.lineTo ({ x[k], y[k] + high * first[k] + middle * second[k] + half });
        path.closeSubPath();
    };
    juce::Path swept;
    band (swept, -1, 1, 0, gauge * 0.5f + 0.6f);
    g.setColour (halo.withAlpha (0.8f));
    g.fillPath (swept);
    const int lines = string * 2 < i.strings ? 7 : 5;
    const float half = 0.22f + 0.07f * gauge;
    for (int l = 0; l < lines; ++l)
    {
        const float c = 2.0f * static_cast<float> (l) / static_cast<float> (lines - 1) - 1.0f, wander = c * (0.88f + 0.12f * std::cos (tau * (2.0f * s.phase + 0.3f * static_cast<float> (l))));
        band (loud, wander, wander, 1.0f - std::abs (c), half);
    }
    loud.addLineSegment ({ to, behind }, gauge);
    loud.setUsingNonZeroWinding (true);
    g.setColour (lit);
    g.fillPath (loud);
}

void Strings::drawFinger (juce::Graphics& g, int string) const
{
    const auto& i = *instrument_;
    const auto& s = at (string);
    if (s.glow <= 0)
        return;
    const auto light = colours::accent.withAlpha (s.glow);
    if (const float place = s.place(); place > 0.02f)
    {
        const float x = i.fingerX (place), width = i.fretX (place) - i.fretX (juce::jmax (0.0f, place - 1.0f));
        const float r = juce::jmin (i.spacing (x) * 0.46f, width * 0.42f), wire = i.fretX (place);
        const P c { x, i.stringY (string, x) + push (string) * x / wire };
        const auto spot = [c] (float radius) { return juce::Rectangle<float> (2 * radius, 2 * radius).withCentre (c); };
        g.setColour (halo.withAlpha (s.glow));
        g.fillEllipse (spot (r + 1.5f));
        g.setColour (light);
        if (s.palm >= 0.5f) g.drawEllipse (spot (r - 0.7f), 1.5f);
        else                g.fillEllipse (spot (r));
    }
    if (s.palm > 0.05f)
    {
        // The palm lies on it, right before the bridge.
        juce::Path palm;
        for (int k = 0; k < 6; ++k)
        {
            const float x = i.scale - 14.0f - 6.5f * static_cast<float> (k), h = i.spacing (x) * 0.36f, y = i.stringY (string, x);
            palm.addLineSegment ({ x + 1.6f, y - h, x - 1.6f, y + h }, 1.3f);
        }
        g.setColour (light.withMultipliedAlpha (0.35f + 0.65f * s.palm));
        g.fillPath (palm);
    }
}

} // namespace ui
