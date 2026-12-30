#include "Lightning.h"
#include "Look.h"
#include <algorithm>
#include <cmath>

namespace ui {

static constexpr float decay = 1.1f, leastEnergy = 0.03f; ///< seconds, and what nobody would see any more

void Lightning::use (const Instrument& i)
{
    instrument_ = &i;
    bolts_.clear();
    energy_ = 0;
    hit_ = {};
    changed_ = true;
}

void Lightning::setOn (bool on)
{
    if (std::exchange (on_, on) == on) return;
    bolts_.clear();
    energy_ = 0;
    hit_ = {};
    changed_ = true;
}

void Lightning::strike (int, P place, float velocity, float palm)
{
    if (! on_) return;
    hit_.place = hit_.strings == 0 ? place : (hit_.place * static_cast<float> (hit_.strings) + place) / static_cast<float> (hit_.strings + 1);
    hit_.velocity = juce::jmax (hit_.velocity, velocity);
    hit_.palm = juce::jmax (hit_.palm, palm);
    ++hit_.strings;
}

void Lightning::advance (double seconds, const Strings& strings)
{
    if (! on_ || instrument_ == nullptr) return;
    sinceLarge_ += seconds;
    if (energy_ <= 0 && bolts_.empty() && hit_.strings == 0) return;
    clock_ += seconds;
    if (hit_.strings == 0 && clock_ < frame) return;
    if (clock_ < frame * 0.5) return; // the rest of a strum may still come
    energy_ *= std::exp (-static_cast<float> (clock_) / decay);
    untilSpark_ -= clock_;
    clock_ = 0;
    changed_ = true;

    for (auto& b : bolts_) --b.left;
    std::erase_if (bolts_, [] (const Bolt& b) { return b.left <= 0; });
    for (auto& b : bolts_) shape (b);

    const auto& i = *instrument_;
    if (const auto hit = std::exchange (hit_, {}); hit.strings > 0)
    {
        const float force = juce::jmin (1.0f, 1.15f * hit.velocity) * (1.0f - 0.35f * hit.palm) * (hit.strings > 1 ? 1.0f : 0.8f);
        energy_ = juce::jmin (1.0f, juce::jmax (energy_, force) + 0.12f * force);
        side_ = 1 - side_;
        const float up = side_ == 0 ? -1.0f : 1.0f;
        // From under a palm it spits to all sides.
        for (int n = hit.palm > 0.5f ? 3 : 1; --n >= 0;)
        {
            const float a = between (-1.1f, 1.1f), far = between (60, 120) * (0.5f + force);
            add (hit.place, hit.place + P (-std::sin (a) * far, up * (n % 2 == 0 ? 1.0f : -1.0f) * std::cos (a) * far), 2.2f + 3.0f * force, 2, false);
        }
        if (force > 0.36f && sinceLarge_ >= (hit.palm > 0.5f ? 2.0 : 1.0) * leastBetweenLarge)
        {
            // One that leaves the picture above or below the neck, and with a whole chord one more from the eye.
            sinceLarge_ = 0;
            ++large_;
            const float x = between (view_.getX() + 60, i.boardEnd() - 90), edge = large_ % 2 == 0 ? view_.getY() : view_.getBottom();
            add (hit.place, { x, edge }, 3.0f + 4.5f * force, 4, true);
            if (hit.strings > 2 && ! i.eyes.empty())
            {
                const auto eye = pathOf (i.eyes[static_cast<std::size_t> (large_ % 2)]).getBounds().getCentre();
                add (eye, { between (i.boardEnd() - 260, i.boardEnd() - 40), -edge }, 2.6f + 3.0f * force, 3, true);
            }
        }
        untilSpark_ = 0.25;
    }
    else if (untilSpark_ <= 0 && energy_ > 0.12f)
    {
        // It still crackles along a string that rings.
        std::array<int, tkt::kMaxStrings> lit {};
        int count = 0;
        for (int s = 0; s < i.strings; ++s) if (strings.isLit (s)) lit[static_cast<std::size_t> (count++)] = s;
        if (count > 0)
        {
            const int s = lit[static_cast<std::size_t> (random_.nextInt (count))];
            const float from = i.fingerX (strings.finger (s)), a = between (from, i.scale - 120), b = juce::jmin (i.scale, a + between (90, 220));
            add ({ a, i.stringY (s, a) }, { b, i.stringY (s, b) }, 1.4f + 1.6f * energy_, 2, false);
        }
        untilSpark_ = between (0.15f, 0.45f);
    }
    if (energy_ < leastEnergy) energy_ = 0;
}

void Lightning::add (P from, P to, float width, int frames, bool forks)
{
    if (bolts_.size() >= 10) return;
    bolts_.push_back ({ from, to, width, frames, frames, forks, {} });
    shape (bolts_.back());
}

/** Straight pieces that turn sharply. */
std::vector<Lightning::P> Lightning::jagged (P from, P to)
{
    const P way = to - from;
    const float length = juce::jmax (1.0f, way.getDistanceFromOrigin());
    const P across { -way.y / length, way.x / length };
    const int pieces = juce::jlimit (3, 14, juce::roundToInt (length / 34.0f));
    std::vector<P> out { from };
    float side = random_.nextBool() ? 1.0f : -1.0f;
    for (int n = 1; n < pieces; ++n, side = -side)
    {
        const float t = (static_cast<float> (n) + between (-0.35f, 0.35f)) / static_cast<float> (pieces), wide = juce::jmin (30.0f, length * 0.11f);
        out.push_back (from + way * t + across * (side * between (0.25f, 1.0f) * wide));
    }
    out.push_back (to);
    return out;
}

void Lightning::shape (Bolt& b)
{
    b.lines.clear();
    b.lines.push_back (jagged (b.from, b.to));
    if (! b.forks) return;
    const auto main = b.lines.front();
    const P way = (b.to - b.from) * 0.32f;
    for (std::size_t n = 2; n + 2 < main.size(); n += 3)
        b.lines.push_back (jagged (main[n], main[n] + way.rotatedAboutOrigin (between (0.4f, 0.9f) * (random_.nextBool() ? 1.0f : -1.0f)) * between (0.6f, 1.1f)));
}

//============================================================================== the picture
/** Broad where it begins, with sharp corners, and nothing at its end. */
static void sharp (juce::Path& out, const std::vector<juce::Point<float>>& p, float width, float more)
{
    std::vector<juce::Point<float>> back;
    const auto n = p.size();
    for (std::size_t i = 0; i < n; ++i)
    {
        const auto a = i > 0 ? p[i] - p[i - 1] : p[1] - p[0], b = i + 1 < n ? p[i + 1] - p[i] : a;
        const auto d = a / juce::jmax (1e-3f, a.getDistanceFromOrigin()) + b / juce::jmax (1e-3f, b.getDistanceFromOrigin());
        const float length = juce::jmax (0.5f, d.getDistanceFromOrigin()), t = static_cast<float> (i) / static_cast<float> (n - 1);
        const float half = 0.5f * (width * (1.0f - t) * (i % 2 == 0 ? 1.15f : 0.85f) + more);
        const juce::Point<float> side { -d.y * half / length, d.x * half / length };
        if (i == 0) out.startNewSubPath (p[i] + side); else out.lineTo (p[i] + side);
        back.push_back (p[i] - side);
    }
    for (std::size_t i = n; i-- > 0;) out.lineTo (back[i]);
    out.closeSubPath();
}

/** The eyes trail fire, away from the nose. */
void Lightning::drawFire (juce::Graphics& g, float glow) const
{
    if (! on_ || instrument_ == nullptr) return;
    if (const float heat = energy_ * glow; heat > 0.15f)
    {
        juce::Path fire;
        for (std::size_t e = 0; e < instrument_->eyes.size(); ++e)
        {
            const auto box = pathOf (instrument_->eyes[e]).getBounds();
            const float up = e == 0 ? -1.0f : 1.0f;
            for (int n = 0; n < 4; ++n)
            {
                const float at = 0.2f + 0.2f * static_cast<float> (n), length = (70.0f + 55.0f * static_cast<float> ((n * 7) % 4)) * heat;
                const P from { box.getX() + box.getWidth() * at, box.getCentreY() + up * box.getHeight() * 0.32f };
                fire.startNewSubPath (from - P (3.2f, 0));
                fire.quadraticTo (from + P (length * 0.10f, up * length * 0.5f), from + P (length * 0.45f, up * length));
                fire.quadraticTo (from + P (length * 0.16f + 4.0f, up * length * 0.5f), from + P (3.2f, 0));
                fire.closeSubPath();
            }
        }
        g.setColour (colours::night);
        g.strokePath (fire, juce::PathStrokeType (2.4f));
        g.setColour (colours::accent);
        g.fillPath (fire);
    }
}

void Lightning::draw (juce::Graphics& g) const
{
    for (const auto& b : bolts_)
    {
        const float width = b.width * (0.35f + 0.65f * static_cast<float> (b.left) / static_cast<float> (b.of));
        for (const auto& [colour, times, more] : { std::tuple { colours::accent.withAlpha (0.16f), 2.2f, 10.0f }, { colours::night, 1.0f, 5.0f }, { colours::accent, 1.0f, 2.6f }, { colours::frost, 0.75f, 0.3f } })
        {
            juce::Path p;
            for (std::size_t l = 0; l < b.lines.size(); ++l) sharp (p, b.lines[l], width * times * (l == 0 ? 1.0f : 0.55f), more * (l == 0 ? 1.0f : 0.7f));
            g.setColour (colour);
            g.fillPath (p);
        }
    }
}

/** Wedges from beyond the edges towards the bridge. `reach` is how far in they come. */
static void speedLines (juce::Graphics& g, juce::Rectangle<float> view, float reach, juce::Colour colour)
{
    const juce::Point<float> middle { 560, 0 };
    juce::Random r (31);
    juce::Path p;
    constexpr int count = 96;
    for (int n = 0; n < count; ++n)
    {
        const float a = juce::MathConstants<float>::twoPi * (static_cast<float> (n) + 0.8f * r.nextFloat()) / static_cast<float> (count);
        const float in = 0.62f + 0.3f * r.nextFloat(), wide = 0.004f + 0.012f * r.nextFloat() * r.nextFloat();
        const juce::Point<float> u { std::cos (a), std::sin (a) };
        if (std::abs (u.y) < 0.16f) continue; // the neck and its numbers stay clear
        // To the edge of the view along this direction; the wedge begins there and ends on the way in.
        const float x = u.x > 0 ? (view.getRight() - middle.x) / u.x : u.x < 0 ? (view.getX() - middle.x) / u.x : 1e6f;
        const float y = u.y > 0 ? (view.getBottom() - middle.y) / u.y : u.y < 0 ? (view.getY() - middle.y) / u.y : 1e6f;
        const float edge = juce::jmin (x, y), tip = edge * (1.0f - (1.0f - in) * reach);
        const auto far = middle + u * (edge + 20.0f), side = juce::Point<float> (-u.y, u.x) * ((edge + 20.0f) * wide);
        p.addTriangle (far - side, far + side, middle + u * tip);
    }
    g.setColour (colour);
    g.fillPath (p);
}

void Lightning::drawBehind (juce::Graphics& g) const
{
    speedLines (g, view_, 0.7f + energy_, colours::panel.interpolatedWith (colours::edge, juce::jmin (1.0f, 1.4f * energy_)));
}

} // namespace ui
