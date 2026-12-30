#include "InstrumentStrings.h"
#include "Look.h"
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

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
        if (struck || s.fret != now.fret) s.changed = s.whole = true;
        s.fret = now.fret;
        s.palm = now.palm;
        s.bendTo = now.bendCents;
        if (other) s.bend = s.bendTo; // a new note begins where it is
    }
    if (! other)
        return;
    s.changed = s.whole = true;
    s.rings = now.rings;
    const float low = 1.0f - static_cast<float> (string) / static_cast<float> (instrument_->strings - 1);
    if (struck)
    {
        s.swing = (3.4f + 5.6f * low) * (0.35f + 0.65f * now.velocity) * (1.0f - 0.5f * now.palm);
        s.glow = 1;
        s.struck = now.velocity;
    }
    else if (! s.known && now.rings)
        s.glow = 1;
    s.known = true;
    // A hand that damps the string stops it nearly at once; one that is only touched by the palm goes on for a moment.
    s.tau = ! s.rings ? 0.05f : (0.6f + 0.9f * low) * (1.0f - 0.85f * s.palm);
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
            s.changed = s.whole = true;
        }
        if (std::abs (s.bend - s.bendTo) > 0.5f)
        {
            s.bend += (s.bendTo - s.bend) * (1.0f - std::exp (-dt / 0.03f));
            if (std::abs (s.bend - s.bendTo) <= 0.5f) s.bend = s.bendTo;
            s.changed = s.whole = true;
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

/** How far the finger's light reaches to each side. */
float Strings::reach (int string) const noexcept
{
    const auto& i = *instrument_;
    const float place = at (string).place();
    return juce::jmin (i.spacing (i.fingerX (place)) * 0.46f, (i.fretX (place) - i.fretX (juce::jmax (0.0f, place - 1.0f))) * 0.42f);
}

juce::Rectangle<float> Strings::extent (int string, float x0) const
{
    const auto& i = *instrument_;
    const auto& s = at (string);
    const float x1 = i.scale + bridgeReach + 2, y0 = i.stringY (string, 0), y1 = i.stringY (string, i.scale);
    const float room = juce::jmax (s.swing + i.gauge (string), i.spacing (i.scale) * 0.5f) + 1.0f;
    const float p = push (string);
    return juce::Rectangle<float>::leftTopRightBottom (x0, juce::jmin (y0, y1) - room + juce::jmin (0.0f, p), x1, juce::jmax (y0, y1) + room + juce::jmax (0.0f, p));
}

juce::Rectangle<float> Strings::takeChange (int string)
{
    auto& s = at (string);
    if (! std::exchange (s.changed, false))
        return {};
    const float place = s.place();
    auto now = std::exchange (s.whole, false) || place <= 0 ? extent (string) : extent (string, instrument_->fingerX (place) - reach (string) - 2.0f);
    for (const auto& t : instrument_->tuners) // its light reaches up to the tuner
        if (t.string == string && (s.glow < 1 || s.drawn.isEmpty())) now = now.getUnion (juce::Rectangle<float> (t.post, P (0, now.getCentreY())).expanded (3.0f));
    return s.drawn.isEmpty() ? s.drawn = now : now.getUnion (std::exchange (s.drawn, now));
}

void Strings::drawBed (juce::Graphics& g) const
{
    const auto& i = *instrument_;
    juce::Path bed;
    const bool white = i.kind == InstrumentKind::Heavy || i.kind == InstrumentKind::Clean || i.kind == InstrumentKind::FingerBass; // the head
    for (const auto& t : i.tuners)
    {
        const float w = i.gauge (t.string) * 0.88f + 2.2f, end = i.scale + bridgeReach;
        bed.addLineSegment ({ t.post, { 0, i.stringY (t.string, 0) } }, white ? w + 3.0f : w);
        bed.addLineSegment ({ { 0, i.stringY (t.string, 0) }, { end, i.stringY (t.string, end) } }, w);
    }
    bed.setUsingNonZeroWinding (true);
    g.setColour (halo);
    g.fillPath (bed);
}

void Strings::draw (juce::Graphics& g, juce::Rectangle<float> area, const Pixels& pixels) const
{
    const auto& i = *instrument_;
    for (int s = 0; s < i.strings; ++s)
    {
        if (area.getX() < 0) // on the head they spread out
            drawString (g, s, pixels);
        else if (extent (s).intersects (area))
        {
            const juce::Graphics::ScopedSaveState state (g); // no more lines of the screen than it has itself
            if (g.reduceClipRegion (extent (s).getSmallestIntegerContainer())) drawString (g, s, pixels);
        }
    }
    for (int s = 0; s < i.strings; ++s)
        if (extent (s).intersects (area)) drawFinger (g, s);
}

void Strings::drawString (juce::Graphics& g, int string, const Pixels& pixels) const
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

    if (s.swing > 0) drawSwing (g, string, from, to, lit, pixels);
    else             loud.addLineSegment ({ from, to }, gauge);
    loud.addLineSegment ({ to, behind }, gauge);
    g.setColour (lit);
    g.fillPath (loud);
}

/** A moving string is one bold line that goes to and fro, and the fine lines that it leaves behind between the two ends
    of its swing. They are so nearly level that it is many times quicker to find their height in each column of the
    screen than to fill their outlines. */
void Strings::drawSwing (juce::Graphics& g, int string, P from, P to, juce::Colour colour, const Pixels& pixels) const
{
    const auto& s = at (string);
    const float gauge = instrument_->gauge (string) * 0.88f, scale = pixels.perMm;
    const P a = from * scale + pixels.zero, b = to * scale + pixels.zero;
    const float swing = s.swing * scale, room = swing * 1.4f + (gauge * 0.5f + 0.6f) * scale + 1.0f;
    const int x0 = static_cast<int> (std::floor (a.x)), y0 = static_cast<int> (std::floor (juce::jmin (a.y, b.y) - room));
    const int width = static_cast<int> (std::ceil (b.x)) - x0, height = static_cast<int> (std::ceil (juce::jmax (a.y, b.y) + room)) - y0;
    if (width < 2 || height < 2) return;

    constexpr int most = 7;
    const int lines = string * 2 < instrument_->strings ? most : 5;
    std::array<float, most> way {}, sway {};
    for (int l = 0; l < lines; ++l)
    {
        const float c = 2.0f * static_cast<float> (l) / static_cast<float> (lines - 1) - 1.0f;
        way[static_cast<std::size_t> (l)] = swing * c * (0.88f + 0.12f * std::cos (tau * (2.0f * s.phase + 0.3f * static_cast<float> (l))));
        sway[static_cast<std::size_t> (l)] = 0.35f * swing * (1.0f - std::abs (c)) * std::cos (tau * s.phase);
    }

    juce::Image strip (juce::Image::ARGB, width, height, true, juce::SoftwareImageType());
    {
        const juce::Image::BitmapData data (strip, juce::Image::BitmapData::writeOnly);
        std::vector<float> dark (static_cast<std::size_t> (height)), bright (dark.size());
        const auto cover = [height] (std::vector<float>& column, float middle, float half)
        {
            const float top = juce::jmax (0.0f, middle - half), bottom = juce::jmin (static_cast<float> (height), middle + half);
            for (int y = static_cast<int> (top); static_cast<float> (y) < bottom; ++y)
                column[static_cast<std::size_t> (y)] += juce::jmin (bottom, static_cast<float> (y + 1)) - juce::jmax (top, static_cast<float> (y));
        };
        const float half = (0.16f + 0.05f * gauge) * scale, length = b.x - a.x;
        const float there = std::cos (tau * s.phase), fro = std::sin (tau * s.phase * 2.0f);
        for (int x = 0; x < width; ++x)
        {
            const float u = juce::jlimit (0.0f, 1.0f, (static_cast<float> (x + x0) + 0.5f - a.x) / length);
            const float middle = a.y + (b.y - a.y) * u - static_cast<float> (y0), first = std::sin (tau * 0.5f * u), second = std::sin (tau * u);
            std::fill (dark.begin(), dark.end(), 0.0f);
            std::fill (bright.begin(), bright.end(), 0.0f);
            cover (dark, middle, swing * first + (gauge * 0.5f + 0.6f) * scale);
            for (std::size_t l = 0; l < static_cast<std::size_t> (lines); ++l) cover (bright, middle + way[l] * first + sway[l] * second, half);
            cover (bright, middle + swing * (0.86f * there * first + 0.22f * fro * second), gauge * 0.5f * scale);
            for (std::size_t y = 0; y < dark.size(); ++y)
                if (dark[y] > 0 || bright[y] > 0)
                {
                    const float over = juce::jmin (1.0f, bright[y]) * 255.0f, under = 0.8f * dark[y] * (255.0f - over);
                    const auto mix = [over, under] (float c, float n) { return static_cast<juce::uint8> (c * over + n * under + 0.5f); };
                    const juce::PixelARGB pixel (mix (1, 1), mix (colour.getFloatRed(), halo.getFloatRed()), mix (colour.getFloatGreen(), halo.getFloatGreen()), mix (colour.getFloatBlue(), halo.getFloatBlue()));
                    reinterpret_cast<juce::PixelARGB*> (data.getPixelPointer (x, static_cast<int> (y)))->set (pixel);
                }
        }
    }
    g.setOpacity (1.0f);
    g.drawImageTransformed (strip, juce::AffineTransform::translation (static_cast<float> (x0) - pixels.zero.x, static_cast<float> (y0) - pixels.zero.y).scaled (1.0f / scale));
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
        const float x = i.fingerX (place), r = reach (string), wire = i.fretX (place);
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
