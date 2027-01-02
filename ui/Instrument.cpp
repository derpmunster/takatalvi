#include "Instrument.h"
#include <algorithm>
#include <cmath>
#include <memory>

namespace ui {

using P = juce::Point<float>;

//============================================================================== outlines
static float areaOf (const Outline& o) noexcept
{
    float a = 0;
    for (std::size_t i = 0; i < o.size(); ++i)
    {
        const auto p = o[i], q = o[(i + 1) % o.size()];
        a += p.x * q.y - q.x * p.y;
    }
    return a * 0.5f;
}

static Outline sameWay (Outline o)
{
    if (areaOf (o) < 0) std::reverse (o.begin(), o.end());
    return o;
}

Outline cornered (const std::vector<Corner>& c)
{
    Outline out;
    for (std::size_t i = 0; i < c.size(); ++i)
    {
        const P p { c[i].x, c[i].y };
        const auto& before = c[(i + c.size() - 1) % c.size()];
        const auto& after = c[(i + 1) % c.size()];
        const P a = P (before.x, before.y) - p, b = P (after.x, after.y) - p;
        const float la = a.getDistanceFromOrigin(), lb = b.getDistanceFromOrigin();
        if (c[i].r <= 0)
        {
            out.push_back (p);
            continue;
        }
        const float half = std::acos (juce::jlimit (-1.0f, 1.0f, a.getDotProduct (b) / la / lb)) * 0.5f;
        const float t = juce::jmin (c[i].r / std::tan (half), 0.48f * la, 0.48f * lb);
        const P from = p + a * (t / la), to = p + b * (t / lb);
        const int steps = juce::jmax (4, static_cast<int> ((juce::MathConstants<float>::pi - 2.0f * half) / 0.09f));
        const float w = std::sin (half); // the weight that makes a conic an arc of a circle
        for (int s = 0; s < steps; ++s)
        {
            const float u = static_cast<float> (s) / static_cast<float> (steps - 1), v = 1.0f - u;
            const float k = v * v + 2.0f * w * u * v + u * u;
            out.push_back ((from * (v * v) + p * (2.0f * w * u * v) + to * (u * u)) / k);
        }
    }
    return sameWay (std::move (out));
}

Outline curved (std::initializer_list<P> points)
{
    // Centripetal Catmull-Rom.
    const std::vector<P> p (points);
    const std::size_t n = p.size();
    constexpr int steps = 22;
    Outline out;
    for (std::size_t i = 0; i < n; ++i)
    {
        const P p0 = p[(i + n - 1) % n], p1 = p[i], p2 = p[(i + 1) % n], p3 = p[(i + 2) % n];
        const float t1 = std::sqrt (p1.getDistanceFrom (p0)), t2 = t1 + std::sqrt (p2.getDistanceFrom (p1)), t3 = t2 + std::sqrt (p3.getDistanceFrom (p2));
        const auto between = [] (P a, P b, float from, float to, float t) { return a * ((to - t) / (to - from)) + b * ((t - from) / (to - from)); };
        for (int s = 0; s < steps; ++s)
        {
            const float t = t1 + (t2 - t1) * static_cast<float> (s) / static_cast<float> (steps);
            const P a1 = between (p0, p1, 0, t1, t), a2 = between (p1, p2, t1, t2, t), a3 = between (p2, p3, t2, t3, t);
            out.push_back (between (between (a1, a2, 0, t2, t), between (a2, a3, t1, t3, t), t1, t2, t));
        }
    }
    return sameWay (std::move (out));
}

Outline boxed (float x0, float y0, float x1, float y1) { return { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } }; }

Outline disc (P centre, float radius, int sides)
{
    Outline out;
    for (int i = 0; i < sides; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (sides);
        out.push_back (centre + P (std::cos (a), std::sin (a)) * radius);
    }
    return out;
}

bool contains (const Outline& o, P p) noexcept
{
    bool in = false;
    for (std::size_t i = 0, j = o.size() - 1; i < o.size(); j = i++)
        if ((o[i].y > p.y) != (o[j].y > p.y) && p.x < (o[j].x - o[i].x) * (p.y - o[i].y) / (o[j].y - o[i].y) + o[i].x) in = ! in;
    return in;
}

juce::Path pathOf (const Outline& o)
{
    juce::Path p;
    for (std::size_t i = 0; i < o.size(); ++i)
        if (i == 0) p.startNewSubPath (o[i]); else p.lineTo (o[i]);
    p.closeSubPath();
    return p;
}

//============================================================================== places
float Instrument::fretX (float fret) const noexcept { return scale * (1.0f - std::exp2 (-fret / 12.0f)); }

int Instrument::fretAt (float x) const noexcept
{
    if (x <= 0 || x >= boardEnd())
        return 0;
    for (int n = 1; n < frets; ++n)
        if (x <= fretX (static_cast<float> (n))) return n;
    return frets;
}

float Instrument::fingerX (float fret) const noexcept { return fret <= 0 ? 0.0f : (fretX (juce::jmax (0.0f, fret - 1.0f)) + fretX (fret)) * 0.5f; }

int Instrument::stringAt (P p) const noexcept
{
    const float from = p.y / spacing (p.x);
    const int s = juce::roundToInt (static_cast<float> (strings - 1) * 0.5f - from);
    return s >= 0 && s < strings ? s : -1;
}

float Instrument::gauge (int string) const noexcept
{
    return lowGauge * std::pow (highGauge / lowGauge, static_cast<float> (string) / static_cast<float> (strings - 1));
}

juce::Path Instrument::silhouette() const
{
    juce::Path p;
    for (const auto* o : { &body, &head }) p.addPath (pathOf (*o));
    p.addPath (pathOf (heel()));
    p.addPath (pathOf (board()));
    p.setUsingNonZeroWinding (true);
    for (auto hole : holes)
    {
        std::reverse (hole.begin(), hole.end());
        p.addPath (pathOf (hole));
    }
    return p;
}

//============================================================================== the instruments
/** The upper half, from the neck on, and the same below. */
static Outline mirrored (std::vector<Corner> upper)
{
    for (std::size_t i = upper.size(); i-- > 0;)
        if (const auto c = upper[i]; c.y != 0) upper.push_back ({ c.x, -c.y, c.r });
    return cornered (upper);
}

static Outline flipped (Outline o)
{
    for (auto& p : o) p.y = -p.y;
    std::reverse (o.begin(), o.end());
    return o;
}

/** A skull with the neck in its jaw, as manga draws one: a hard brow, sharp cheekbones and clenched teeth. The strings
    run between the teeth and end where the nose begins. */
static void makeSkull (Instrument& i)
{
    i.body = mirrored ({ { 562, -50, 3 }, { 545, -84, 6 }, { 642, -118, 16 }, { 690, -98, 10 }, { 730, -152, 5 }, { 786, -146, 10 }, { 818, -124, 14 },
                         { 868, -160, 46 }, { 930, -150, 60 }, { 974, -100, 60 }, { 988, -36, 80 } });
    const auto socket = cornered ({ { 764, -42, 12 }, { 774, -20, 8 }, { 812, -14, 5 }, { 870, -98, 6 }, { 848, -119, 14 }, { 790, -117, 22 }, { 761, -84, 24 } });
    const auto nostril = cornered ({ { 751, -5, 1 }, { 753, -19, 5 }, { 772, -16, 6 }, { 800, -3, 1 } });
    i.holes = { socket, flipped (socket), nostril, flipped (nostril) };

    // The upper lid is the brow, drawn down towards the nose.
    const P brow { 812, -14 }, over { 0.823f, 0.568f }, eye = brow + P (12.0f, -17.4f) * 2.6f - over * 15.0f;
    Outline iris;
    for (const auto& p : disc (eye, 24, 72)) iris.push_back (p - over * juce::jmax (0.0f, (p - brow).getDotProduct (over) + 6.0f));
    i.eyes = { iris, flipped (iris) };

    i.mouth = mirrored ({ { 572, -60, 8 }, { 588, -72, 8 }, { 628, -73, 8 }, { 642, -62, 8 } });
    for (int s = -1; s <= i.strings + 1; ++s) // and one more at either end
        for (const bool upper : { false, true })
        {
            const auto between = [&] (float x) { return (i.stringY (s, x) + i.stringY (s - 1, x)) * 0.5f; };
            const float y = between (606), w = i.spacing (606) * 0.40f, back = 0.0021f * y * y, r = upper ? 1.0f : -1.0f;
            const float root = upper ? 640.0f - back : 574.0f + back, edge = 607.0f + 1.1f * r;
            i.teeth.push_back (cornered ({ { root, y - w * 0.8f, 2.5f }, { edge + 7 * r, y - w, 5 }, { edge, y - w * 0.84f, 1.8f }, { edge, y + w * 0.84f, 1.8f }, { edge + 7 * r, y + w, 5 }, { root, y + w * 0.8f, 2.5f } }));
        }
}

/** All tuners on one side. The string nearest to that side has the tuner nearest to the nut. */
static std::vector<Instrument::Tuner> inLine (const Instrument& i, float first, float pitch, float lean)
{
    std::vector<Instrument::Tuner> out;
    for (int s = 0; s < i.strings; ++s)
    {
        const float x = -(first + static_cast<float> (s) * pitch);
        out.push_back ({ s, { x, i.stringY (s, 0) - lean * x }, { x - 3.0f, 0 }, 1 });
    }
    return out;
}

/** The lowest strings have theirs below, and the others above. */
static std::vector<Instrument::Tuner> onBothSides (const Instrument& i, int low, float first, float pitch, float fan)
{
    std::vector<Instrument::Tuner> out;
    for (int s = 0; s < i.strings; ++s)
    {
        const bool below = s < low;
        const float x = -(first + static_cast<float> (below ? s : i.strings - 1 - s) * pitch);
        out.push_back ({ s, { x, i.stringY (s, 0) * (1.0f - fan * x / 100.0f) }, { x - 2.0f, 0 }, below ? 1 : -1 });
    }
    return out;
}

/** The keys stand just outside the head, wherever its edge is. */
static void placePegs (Instrument& i)
{
    for (auto& t : i.tuners)
    {
        float edge = t.post.y;
        for (std::size_t k = 0; k < i.head.size(); ++k)
        {
            const P a = i.head[k], b = i.head[(k + 1) % i.head.size()];
            if ((a.x > t.peg.x) == (b.x > t.peg.x)) continue;
            const float y = a.y + (b.y - a.y) * (t.peg.x - a.x) / (b.x - a.x);
            edge = t.side > 0 ? juce::jmax (edge, y) : juce::jmin (edge, y);
        }
        t.peg.y = edge + static_cast<float> (t.side) * 8.5f;
    }
}

static Instrument make (InstrumentKind kind)
{
    using K = InstrumentKind;
    using Pick = Instrument::Pickup::Kind;
    Instrument i;
    i.kind = kind;
    if (isBass (kind))
    {
        i.strings = 5;
        i.scale = 760;
        i.nut = 12.2f;
        i.bridge = 17.6f;
        i.margin = 6.5f;
        i.lowGauge = 4.2f;
        i.highGauge = 2.2f;
    }
    if (kind == K::SixString)
    {
        i.strings = 6;
        i.scale = 629;
        i.nut = 8.6f;
        i.bridge = 11.4f;
        i.lowGauge = 2.4f;
    }
    switch (kind)
    {
        case K::Rhythm:
            i.name = "Rhythm guitar";
            makeSkull (i);
            i.head = cornered ({ { 2, -40, 0 }, { -60, -41, 40 }, { -214, -62, 2.5f }, { -226, -46, 3 }, { -190, -12, 20 }, { -42, 47, 8 }, { 2, 40, 0 } });
            i.tuners = inLine (i, 19, 22.4f, -0.03f);
            i.pickups = { { Pick::Bar, 664 } };
            i.dials = { { { 744, 121 }, 9 } };
            i.kill = { { 786, 131 }, 11 };
            break;
        case K::Heavy:
            i.name = "Heavy guitar";
            i.body = cornered ({ { 560, -54, 16 }, { 532, -126, 24 }, { 596, -184, 34 }, { 806, -192, 30 }, { 868, -150, 18 }, { 886, 40, 60 },
                                 { 872, 156, 18 }, { 812, 196, 30 }, { 640, 180, 200 }, { 540, 190, 60 }, { 452, 128, 30 }, { 520, 58, 26 } });
            i.head = cornered ({ { 2, -40, 0 }, { -14, -54, 14 }, { -120, -60, 60 }, { -168, -44, 10 }, { -178, 34, 10 }, { -120, 62, 60 }, { -14, 54, 14 }, { 2, 40, 0 } });
            i.tuners = onBothSides (i, 5, 30, 31, 0.06f);
            i.pickups = { { Pick::Pole, 662, 44 } };
            i.dials = { { { 778, 128 }, 13 }, { { 822, 110 }, 13 } };
            i.kill = { { 728, 140 }, 13 };
            break;
        case K::Clean:
            i.name = "Clean guitar";
            i.body = curved ({ { 566, -54 }, { 552, -92 }, { 572, -132 }, { 640, -152 }, { 752, -164 }, { 850, -132 }, { 893, -44 }, { 876, 58 },
                               { 806, 142 }, { 700, 168 }, { 598, 146 }, { 520, 140 }, { 450, 118 }, { 446, 84 }, { 510, 58 }, { 560, 52 } });
            i.head = curved ({ { 2, -40 }, { -30, -53 }, { -96, -57 }, { -166, -45 }, { -196, -4 }, { -172, 42 }, { -96, 56 }, { -30, 53 }, { 2, 40 }, { 6, 0 } });
            i.holes = { curved ({ { 772, 84 }, { 806, 62 }, { 836, 60 }, { 838, 82 }, { 812, 108 }, { 780, 112 } }) };
            i.tuners = onBothSides (i, 5, 28, 31, 0.06f);
            i.pickups = { { Pick::Slim, 570, 17, false }, { Pick::Slim, 668, 17 } };
            i.dials = { { { 728, 128 }, 9 }, { { 692, 136 }, 9 } };
            i.kill = { { 652, 136 }, 11 };
            break;
        case K::Industrial:
            i.name = "Industrial guitar";
            i.body = cornered ({ { 560, -52, 3 }, { 560, -118, 4 }, { 600, -158, 4 }, { 668, -158, 3 }, { 680, -146, 3 }, { 770, -146, 3 }, { 782, -158, 3 },
                                 { 842, -158, 4 }, { 884, -116, 4 }, { 884, -30, 3 }, { 866, -12, 3 }, { 866, 50, 3 }, { 884, 68, 3 }, { 884, 128, 4 },
                                 { 846, 166, 4 }, { 560, 166, 4 }, { 536, 142, 4 }, { 468, 142, 4 }, { 430, 104, 4 }, { 430, 74, 4 }, { 520, 54, 3 } });
            i.head = cornered ({ { 2, -40, 0 }, { -16, -56, 3 }, { -150, -56, 3 }, { -176, -30, 3 }, { -176, 30, 3 }, { -150, 56, 3 }, { -16, 56, 3 }, { 2, 40, 0 } });
            i.slot = cornered ({ { -60, -9, 2 }, { -122, -9, 2 }, { -128, -3, 2 }, { -128, 3, 2 }, { -122, 9, 2 }, { -60, 9, 2 } });
            i.holes = { cornered ({ { 584, 92, 3 }, { 596, 80, 3 }, { 640, 80, 3 }, { 652, 92, 3 }, { 652, 134, 3 }, { 640, 146, 3 }, { 596, 146, 3 }, { 584, 134, 3 } }) };
            i.panel = cornered ({ { 622, -138, 3 }, { 656, -138, 3 }, { 670, -124, 3 }, { 780, -124, 3 }, { 794, -138, 3 }, { 832, -138, 3 },
                                  { 862, -108, 3 }, { 862, -76, 3 }, { 636, -76, 3 }, { 622, -90, 3 } });
            i.tuners = onBothSides (i, 5, 30, 30, 0.06f);
            i.pickups = { { Pick::Bar, 662 } };
            i.dials = { { { 806, 112 }, 9 }, { { 838, 112 }, 9 } };
            i.kill = { { 738, 112 }, 14 };
            break;
        case K::SixString: // a raven that comes at you: two wings, and the tail between their tips
            i.name = "Six-string guitar";
            i.body = cornered ({ { 486, -32, 4 }, { 470, -74, 14 }, { 398, -140, 2.5f }, { 530, -134, 60 }, { 612, -104, 50 }, { 704, -150, 40 }, { 852, -206, 2.5f },
                                 { 786, -112, 30 }, { 806, -52, 8 }, { 776, -30, 12 }, { 826, 4, 3 }, { 776, 34, 12 }, { 800, 58, 8 },
                                 { 774, 106, 30 }, { 822, 184, 2.5f }, { 690, 142, 40 }, { 606, 102, 50 }, { 536, 124, 50 }, { 436, 116, 2.5f }, { 476, 66, 12 }, { 486, 32, 4 } });
            i.head = cornered ({ { 2, -27, 0 }, { -24, -38, 10 }, { -150, -50, 30 }, { -214, -84, 2.5f }, { -192, -30, 16 }, { -150, 14, 20 }, { -30, 32, 10 }, { 2, 27, 0 } });
            i.tuners = onBothSides (i, 3, 34, 40, 0.10f);
            i.pickups = { { Pick::Pole, 498, 36, false }, { Pick::Pole, 589, 36 } };
            i.dials = { { { 690, 96 }, 10 }, { { 726, 112 }, 10 } };
            i.kill = { { 650, 84 }, 10 };
            break;
        case K::FingerBass:
            i.name = "Finger bass";
            i.body = curved ({ { 598, -42 }, { 566, -62 }, { 520, -98 }, { 530, -118 }, { 600, -122 }, { 700, -134 }, { 800, -122 }, { 880, -70 }, { 926, 6 },
                               { 888, 78 }, { 800, 126 }, { 700, 134 }, { 600, 132 }, { 500, 142 }, { 404, 120 }, { 398, 102 }, { 480, 78 }, { 580, 46 } });
            i.head = curved ({ { 2, -31 }, { -26, -40 }, { -80, -46 }, { -150, -34 }, { -196, 2 }, { -160, 34 }, { -80, 46 }, { -26, 40 }, { 2, 31 }, { 5, 0 } });
            i.tuners = onBothSides (i, 3, 36, 46, 0.03f);
            i.pickups = { { Pick::Block, 664, 34 } };
            i.dials = { { { 806, 88 }, 11 }, { { 842, 62 }, 11 } };
            break;
        case K::DriveBass:
            i.name = "Drive bass";
            i.body = cornered ({ { 604, -44, 6 }, { 576, -118, 5 }, { 640, -146, 6 }, { 770, -146, 6 }, { 890, -92, 6 }, { 890, -26, 4 }, { 872, -8, 4 },
                                 { 872, 26, 4 }, { 890, 44, 4 }, { 890, 96, 6 }, { 800, 142, 6 }, { 560, 142, 30 }, { 452, 128, 5 }, { 416, 86, 5 }, { 560, 48, 14 } });
            i.head = cornered ({ { 2, -31, 0 }, { -30, -40, 6 }, { -206, -50, 4 }, { -222, -32, 4 }, { -190, 4, 6 }, { -30, 42, 6 }, { 2, 31, 0 } });
            i.plate = cornered ({ { 770, -136, 4 }, { 880, -86, 4 }, { 880, -30, 3 }, { 862, -12, 3 }, { 862, 30, 3 }, { 880, 48, 3 }, { 880, 90, 4 },
                                  { 798, 132, 4 }, { 742, 132, 4 }, { 706, 62, 30 }, { 724, -50, 30 } });
            i.tuners = inLine (i, 30, 37, -0.03f);
            i.pickups = { { Pick::Bar, 690, 40 } };
            i.dials = { { { 828, 88 }, 11 } };
            break;
    }
    placePegs (i);
    return i;
}

const Instrument& Instrument::of (InstrumentKind kind)
{
    static const auto all = []
    {
        std::array<Instrument, kNumInstruments> a;
        for (std::size_t i = 0; i < a.size(); ++i) a[i] = make (static_cast<InstrumentKind> (i));
        return a;
    }();
    return all[static_cast<std::size_t> (kind)];
}

} // namespace ui
