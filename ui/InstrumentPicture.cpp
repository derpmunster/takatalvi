#include "InstrumentPicture.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace ui {

using P = juce::Point<float>;
using Line = std::vector<P>;

namespace {

constexpr float pi = juce::MathConstants<float>::pi;

/** 0 before a, 1 after b, also with a beyond b. */
float smoothstep (float a, float b, float x) noexcept
{
    const float t = juce::jlimit (0.0f, 1.0f, (x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}

//============================================================================== how far it is to the edge
/** Solid parts that lie over each other count as one, and holes are cut out of them. */
struct Shape
{
    std::vector<Outline> solids, holes;

    bool contains (P p) const noexcept
    {
        const auto in = [p] (const Outline& o) { return ui::contains (o, p); };
        return std::any_of (solids.begin(), solids.end(), in) && std::none_of (holes.begin(), holes.end(), in);
    }
    /** The edges that can be seen: those of one part that lie inside another are gone. */
    std::vector<std::pair<P, P>> edges() const
    {
        std::vector<std::pair<P, P>> out;
        for (const auto& o : holes)
            for (std::size_t i = 0; i < o.size(); ++i) out.emplace_back (o[i], o[(i + 1) % o.size()]);
        for (const auto& o : solids)
            for (std::size_t i = 0; i < o.size(); ++i)
            {
                const P a = o[i], b = o[(i + 1) % o.size()];
                std::vector<float> cuts { 0.0f, 1.0f };
                for (const auto& other : solids)
                    for (std::size_t k = 0; k < other.size() && &other != &o; ++k)
                    {
                        const P c = other[k], d = other[(k + 1) % other.size()], u = b - a, v = d - c, w = c - a;
                        const float cross = u.x * v.y - u.y * v.x;
                        if (std::abs (cross) < 1e-9f) continue;
                        const float t = (w.x * v.y - w.y * v.x) / cross, s = (w.x * u.y - w.y * u.x) / cross;
                        if (t > 0 && t < 1 && s >= 0 && s <= 1) cuts.push_back (t);
                    }
                std::sort (cuts.begin(), cuts.end());
                for (std::size_t k = 0; k + 1 < cuts.size(); ++k)
                {
                    const P from = a + (b - a) * cuts[k], to = a + (b - a) * cuts[k + 1], middle = (from + to) * 0.5f;
                    if (std::none_of (solids.begin(), solids.end(), [&] (const Outline& other) { return &other != &o && ui::contains (other, middle); }))
                        out.emplace_back (from, to);
                }
            }
        return out;
    }
};

/** Millimetres to the nearest edge, positive inside, on a grid. */
class Depth
{
public:
    explicit Depth (const Shape& shape)
    {
        const auto edges = shape.edges();
        juce::Rectangle<float> all;
        for (std::size_t i = 0; i < edges.size(); ++i)
        {
            const juce::Rectangle<float> r (edges[i].first, edges[i].second);
            all = i == 0 ? r : juce::Rectangle<float>::leftTopRightBottom (juce::jmin (all.getX(), r.getX()), juce::jmin (all.getY(), r.getY()), juce::jmax (all.getRight(), r.getRight()), juce::jmax (all.getBottom(), r.getBottom()));
        }
        area = all;
        origin_ = all.getPosition() - P (3 * step, 3 * step);
        w_ = static_cast<int> (all.getWidth() / step) + 8;
        h_ = static_cast<int> (all.getHeight() / step) + 8;
        d_.assign (static_cast<std::size_t> (w_ * h_), 1e6f);
        std::vector<int> nearest (d_.size(), -1);

        const auto away = [&] (int edge, int x, int y)
        {
            const auto& [a, b] = edges[static_cast<std::size_t> (edge)];
            const P p = place (x, y), u = b - a, v = p - a;
            const float t = juce::jlimit (0.0f, 1.0f, v.getDotProduct (u) / juce::jmax (1e-9f, u.getDotProduct (u)));
            return p.getDistanceFrom (a + u * t);
        };
        const auto offer = [&] (int edge, int x, int y)
        {
            const auto i = index (x, y);
            if (nearest[i] == edge) return;
            if (const float d = away (edge, x, y); d < d_[i]) { d_[i] = d; nearest[i] = edge; }
        };
        for (int e = 0; e < static_cast<int> (edges.size()); ++e)
        {
            const auto& [a, b] = edges[static_cast<std::size_t> (e)];
            const int steps = static_cast<int> (a.getDistanceFrom (b) / step) + 1;
            for (int s = 0; s <= steps; ++s)
            {
                const P p = (a + (b - a) * (static_cast<float> (s) / static_cast<float> (steps)) - origin_) / step;
                for (int y = static_cast<int> (p.y) - 1; y <= static_cast<int> (p.y) + 2; ++y)
                    for (int x = static_cast<int> (p.x) - 1; x <= static_cast<int> (p.x) + 2; ++x) offer (e, x, y);
            }
        }
        // Each cell asks its neighbours for their nearest edge, twice there and back.
        const auto ask = [&] (int x, int y, int dx, int dy)
        {
            if (x + dx < 0 || x + dx >= w_ || y + dy < 0 || y + dy >= h_) return;
            if (const int e = nearest[index (x + dx, y + dy)]; e >= 0) offer (e, x, y);
        };
        for (int round = 0; round < 2; ++round)
        {
            for (int y = 0; y < h_; ++y)
            {
                for (int x = 0; x < w_; ++x) for (const auto& [dx, dy] : { std::pair { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 } }) ask (x, y, dx, dy);
                for (int x = w_; --x >= 0;) ask (x, y, 1, 0);
            }
            for (int y = h_; --y >= 0;)
            {
                for (int x = w_; --x >= 0;) for (const auto& [dx, dy] : { std::pair { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 } }) ask (x, y, dx, dy);
                for (int x = 0; x < w_; ++x) ask (x, y, -1, 0);
            }
        }
        // Which side: only near the edge does it have to be looked up, and from there it spreads along the row.
        for (int y = 0; y < h_; ++y)
        {
            bool in = false, known = false;
            for (int x = 0; x < w_; ++x)
            {
                auto& d = d_[index (x, y)];
                if (d < 1.5f * step || ! known)
                {
                    in = shape.contains (place (x, y));
                    known = d >= 1.5f * step;
                }
                if (! in) d = -d;
            }
        }
    }

    float at (P p) const noexcept
    {
        const P q = (p - origin_) / step;
        const int x = juce::jlimit (0, w_ - 2, static_cast<int> (std::floor (q.x))), y = juce::jlimit (0, h_ - 2, static_cast<int> (std::floor (q.y)));
        const float u = juce::jlimit (0.0f, 1.0f, q.x - static_cast<float> (x)), v = juce::jlimit (0.0f, 1.0f, q.y - static_cast<float> (y));
        const float* row = d_.data() + index (x, y);
        return (row[0] * (1 - u) + row[1] * u) * (1 - v) + (row[w_] * (1 - u) + row[w_ + 1] * u) * v;
    }

    /** The lines that lie `first`, `first` + `gap`, ... inside the edge. */
    std::vector<Line> levels (float first, float last, float gap) const
    {
        const int count = static_cast<int> (std::ceil ((last - first) / gap));
        std::vector<std::vector<int>> cells (static_cast<std::size_t> (juce::jmax (0, count)));
        for (int y = 0; y + 1 < h_; ++y)
            for (int x = 0; x + 1 < w_; ++x)
            {
                const float* c = d_.data() + index (x, y);
                const auto [low, high] = std::minmax ({ c[0], c[1], c[w_], c[w_ + 1] });
                for (int i = juce::jmax (0, static_cast<int> (std::ceil ((low - first) / gap))); i < count && first + static_cast<float> (i) * gap < high; ++i)
                    cells[static_cast<std::size_t> (i)].push_back (y * w_ + x);
            }
        std::vector<Line> out;
        for (int i = 0; i < count; ++i) trace (cells[static_cast<std::size_t> (i)], first + static_cast<float> (i) * gap, out);
        return out;
    }

    juce::Rectangle<float> area;
    static constexpr float step = 0.5f;

private:
    std::size_t index (int x, int y) const noexcept { return static_cast<std::size_t> (y * w_ + x); }
    P place (int x, int y) const noexcept { return origin_ + P (static_cast<float> (x), static_cast<float> (y)) * step; }

    /** One level through these cells, joined up. The sides of the cells are numbered: 2 n is the upper one of cell n,
        and 2 n + 1 its left one. */
    void trace (const std::vector<int>& cells, float level, std::vector<Line>& out) const
    {
        struct Node { P place; std::array<int, 2> next { -1, -1 }; bool done = false; };
        std::unordered_map<int, Node> nodes;
        nodes.reserve (cells.size() * 2);
        const auto join = [&] (int a, int b)
        {
            for (const auto& [from, to] : { std::pair { a, b }, { b, a } })
                for (auto& n : nodes[from].next)
                    if (n < 0) { n = to; break; }
        };
        for (const int cell : cells)
        {
            const float* c = d_.data() + cell;
            const float v[4] { c[0] - level, c[1] - level, c[w_ + 1] - level, c[w_] - level }; // round the cell
            const int side[4] { 2 * cell, 2 * (cell + 1) + 1, 2 * (cell + w_), 2 * cell + 1 };
            static constexpr float cx[4] { 0, 1, 1, 0 }, cy[4] { 0, 0, 1, 1 };
            int hit[4], hits = 0;
            for (int k = 0; k < 4; ++k)
            {
                const int l = (k + 1) % 4;
                if ((v[k] > 0) == (v[l] > 0)) continue;
                const float t = v[k] / (v[k] - v[l]);
                nodes[side[k]].place = place (cell % w_, cell / w_) + P (cx[k] + (cx[l] - cx[k]) * t, cy[k] + (cy[l] - cy[k]) * t) * step;
                hit[hits++] = side[k];
            }
            for (int k = 0; k + 1 < hits; k += 2) join (hit[k], hit[k + 1]);
        }
        for (const int cell : cells)
            for (const int start : { 2 * cell, 2 * cell + 1 })
            {
                const auto found = nodes.find (start);
                if (found == nodes.end() || found->second.done) continue;
                Line line;
                for (int at = start; at >= 0;)
                {
                    auto& n = nodes[at];
                    n.done = true;
                    line.push_back (n.place);
                    at = -1;
                    for (const int next : n.next)
                        if (next >= 0 && ! nodes[next].done) { at = next; break; }
                }
                line.push_back (line.front());
                out.push_back (std::move (line));
            }
    }

    P origin_;
    int w_ = 0, h_ = 0;
    std::vector<float> d_;
};

//============================================================================== chance
/** Soft hills and valleys of about -1 to 1. */
class Noise
{
public:
    explicit Noise (std::uint32_t seed) : seed_ (seed) {}
    /** `wide` and `high` are the size of the coarsest grain. */
    float operator() (P p, float wide, float high, int octaves, float gain = 0.5f) const noexcept
    {
        float sum = 0, part = 1, all = 0;
        for (int o = 0; o < octaves; ++o, part *= gain, wide *= 0.5f, high *= 0.5f)
        {
            sum += part * layer (p.x / wide, p.y / high, static_cast<std::uint32_t> (o));
            all += part;
        }
        return sum / all;
    }

private:
    float corner (int x, int y, std::uint32_t octave) const noexcept
    {
        auto h = seed_ * 0x9e3779b1u + octave * 0x85ebca77u + static_cast<std::uint32_t> (x) * 0xc2b2ae3du + static_cast<std::uint32_t> (y) * 0x27d4eb2fu;
        float sum = 0;
        for (int i = 0; i < 3; ++i) // three of them together are nearly a bell curve of width 1
        {
            h ^= h >> 15u; h *= 0x2c1b3c6du; h ^= h >> 12u; h *= 0x297a2d39u; h ^= h >> 15u;
            sum += static_cast<float> (h & 0xffffu) / 32768.0f - 1.0f;
        }
        return sum;
    }
    float layer (float x, float y, std::uint32_t octave) const noexcept
    {
        const float fx = std::floor (x), fy = std::floor (y);
        const int ix = static_cast<int> (fx), iy = static_cast<int> (fy);
        const auto soft = [] (float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); };
        const float u = soft (x - fx), v = soft (y - fy);
        return (corner (ix, iy, octave) * (1 - u) + corner (ix + 1, iy, octave) * u) * (1 - v) + (corner (ix, iy + 1, octave) * (1 - u) + corner (ix + 1, iy + 1, octave) * u) * v;
    }
    const std::uint32_t seed_;
};

float between (juce::Random& r, float a, float b) { return a + (b - a) * r.nextFloat(); }
/** About a bell curve. */
float bell (juce::Random& r, float middle, float width) { return middle + width * (r.nextFloat() + r.nextFloat() + r.nextFloat() - 1.5f) * 2.0f; }
/** Mostly short, now and then long. */
float seldomLong (juce::Random& r, float typical) { return -typical * std::log (1.0f - 0.999f * r.nextFloat()) * (0.6f + 0.8f * r.nextFloat()); }

//============================================================================== light
/** How bright a part is at a place, from its height there and the lamp. */
struct Light
{
    const Depth& depth;
    float edge, rise;                                                ///< the edge rises this high over this width
    bool dome = false;                                               ///< in a round, not in a slope
    std::function<float (float d, P)> bumps {};
    float reach = 0.5f;                                              ///< the slope is taken over this distance: more is softer
    bool lane = true;                                                ///< quieter under the strings

    float height (P p) const
    {
        const float d = juce::jmax (0.0f, depth.at (p)), t = juce::jmin (1.0f, d / edge);
        return rise * (dome ? std::sqrt (juce::jmax (0.0f, 1.0f - (1.0f - t) * (1.0f - t))) : t) + (bumps != nullptr ? bumps (d, p) : 0.0f);
    }
    float operator() (P p) const
    {
        const float gx = (height (p + P (reach, 0)) - height (p - P (reach, 0))) / (2.0f * reach);
        const float gy = (height (p + P (0, reach)) - height (p - P (0, reach))) / (2.0f * reach);
        const float n = 1.0f / std::sqrt (gx * gx + gy * gy + 1.0f), nx = -gx * n, ny = -gy * n;
        const float tx = 470.0f - p.x, ty = -400.0f - p.y, tz = 300.0f - height (p), far = std::sqrt (tx * tx + ty * ty + tz * tz);
        float v = juce::jlimit (0.0f, 1.0f, (nx * tx + ny * ty + n * tz) / far) * std::pow (500.0f / far, 1.6f);
        v += 0.55f * juce::jlimit (0.0f, 1.0f, nx * 0.52f + ny * 0.80f + n * 0.30f - 0.32f); // a faint light from below draws the far edge
        if (lane && p.x > 0)
        {
            const float side = 48.0f + (p.x - 520.0f) * 0.02f;
            v *= 1.0f - 0.42f * smoothstep (side + 7.0f, side - 3.0f, std::abs (p.y));
        }
        return v;
    }
};

//============================================================================== the graver
/** At even steps along a line. */
Line along (const Line& line, float step)
{
    Line out;
    if (line.empty()) return out;
    float whole = 0;
    for (std::size_t i = 1; i < line.size(); ++i) whole += line[i].getDistanceFrom (line[i - 1]);
    const int n = juce::jmax (1, static_cast<int> (whole / step));
    const float every = whole / static_cast<float> (n);
    out.push_back (line.front());
    float gone = 0, wanted = every;
    for (std::size_t i = 1; i < line.size(); ++i)
    {
        const float piece = line[i].getDistanceFrom (line[i - 1]);
        while (piece > 0 && gone + piece >= wanted - 1e-4f && static_cast<int> (out.size()) < n)
        {
            out.push_back (line[i - 1] + (line[i] - line[i - 1]) * juce::jlimit (0.0f, 1.0f, (wanted - gone) / piece));
            wanted += every;
        }
        gone += piece;
    }
    out.push_back (line.back());
    return out;
}

using Shade = std::function<float (P)>;

class Graver
{
public:
    explicit Graver (std::vector<InstrumentPicture::Mark>& m) : marks_ (m) {}

    void fill (juce::Path p, juce::Colour c) { put (std::move (p), c, 0); }
    void line (juce::Path p, float width, juce::Colour c = InstrumentPicture::ink) { put (std::move (p), c, width); }
    void outline (const juce::Path& p, float width)
    {
        fill (p, InstrumentPicture::night);
        line (p, width);
    }
    /** Parts that lie over each other get one outline round all of them. */
    void outline (const Shape& s, float width)
    {
        juce::Path edges, inside;
        for (const auto* list : { &s.solids, &s.holes })
            for (const auto& o : *list) edges.addPath (pathOf (o));
        line (edges, 2.0f * width);
        for (const auto& o : s.solids) inside.addPath (pathOf (o));
        for (auto o : s.holes)
        {
            std::reverse (o.begin(), o.end());
            inside.addPath (pathOf (o));
        }
        fill (inside, InstrumentPicture::night);
        edges.clear();
        for (const auto& o : s.holes) edges.addPath (pathOf (o));
        line (edges, width);
    }

    /** A line of changing width, as one filled shape for each stretch that is wide enough to print. */
    static void swell (juce::Path& out, Line p, std::vector<float> widths, float least = 0.16f)
    {
        // A ring begins where nothing is printed, or has no beginning.
        const bool ring = p.size() > 3 && p.front().getDistanceFrom (p.back()) < 1e-3f;
        const auto thin = std::find_if (widths.begin(), widths.end(), [&] (float w) { return w <= least; });
        const bool whole = ring && thin == widths.end();
        if (ring && ! whole)
        {
            const auto by = thin - widths.begin();
            p.pop_back();
            widths.pop_back();
            std::rotate (p.begin(), p.begin() + (by % static_cast<std::ptrdiff_t> (p.size())), p.end());
            std::rotate (widths.begin(), widths.begin() + (by % static_cast<std::ptrdiff_t> (widths.size())), widths.end());
            p.push_back (p.front());
            widths.push_back (widths.front());
        }
        const std::size_t n = p.size();
        for (std::size_t i = 0; i < n;)
        {
            if (widths[i] <= least) { ++i; continue; }
            std::size_t j = i;
            while (j + 1 < n && widths[j + 1] > least) ++j;
            if (j > i)
            {
                const auto side = [&] (std::size_t k, float sign)
                {
                    const P after = k + 1 < n ? p[k + 1] : whole ? p[1] : p[k], before = k > 0 ? p[k - 1] : whole ? p[n - 2] : p[k];
                    const P d = after - before;
                    const float length = juce::jmax (1e-6f, d.getDistanceFromOrigin()), w = widths[k] * ((k == i || k == j) && ! whole ? 0.15f : 0.5f) * sign;
                    return p[k] + P (-d.y, d.x) * (w / length);
                };
                out.startNewSubPath (side (i, 1));
                for (std::size_t k = i + 1; k <= j; ++k) out.lineTo (side (k, 1));
                for (std::size_t k = j + 1; k-- > i;) out.lineTo (side (k, -1));
                out.closeSubPath();
            }
            i = j + 1;
        }
    }

    /** The stretches of a line that lie deeper than `inset`, in steps. */
    static std::vector<Line> cut (const Line& whole, const Depth& depth, float inset, float step = 2.4f)
    {
        std::vector<Line> out;
        const auto points = along (whole, step);
        if (points.empty()) return out;
        Line now;
        P before = points.front();
        float last = depth.at (before) - inset;
        const bool ring = points.size() > 3 && before.getDistanceFrom (points.back()) < 1e-3f, beginsInside = last > 0;
        const auto finish = [&] { if (now.size() > 1) out.push_back (now); now.clear(); };
        for (const auto p : points)
        {
            const float d = depth.at (p) - inset;
            if ((d > 0) != (last > 0))
            {
                now.push_back (before + (p - before) * (last / (last - d)));
                if (d <= 0) finish();
            }
            if (d > 0) now.push_back (p);
            before = p;
            last = d;
        }
        finish();
        if (ring && beginsInside && out.size() > 1) // its first stretch goes on from its last
        {
            out.back().insert (out.back().end(), out.front().begin() + 1, out.front().end());
            out.erase (out.begin());
        }
        return out;
    }

    struct Press { float gain = 1, base = 0, most = 0.82f; };
    static void hatch (juce::Path& out, const std::vector<Line>& lines, const Depth& depth, float inset, float gap, const Shade& tone, Press press)
    {
        std::vector<float> widths;
        for (const auto& whole : lines)
            for (const auto& l : cut (whole, depth, inset))
            {
                widths.clear();
                for (const auto p : l) widths.push_back (gap * juce::jlimit (0.0f, press.most, press.base + press.gain * tone (p)));
                swell (out, l, widths);
            }
    }

private:
    void put (juce::Path p, juce::Colour c, float width)
    {
        if (p.isEmpty()) return;
        if (width <= 0) p.setUsingNonZeroWinding (true);
        marks_.push_back ({ std::move (p), c, width });
    }
    std::vector<InstrumentPicture::Mark>& marks_;
};

/** Parallel lines across an area, at an angle. */
std::vector<Line> straight (juce::Rectangle<float> area, float angle, float gap)
{
    const P c = area.getCentre(), u { std::cos (angle), std::sin (angle) }, n { -u.y, u.x };
    const float r = std::hypot (area.getWidth(), area.getHeight()) * 0.5f + 5.0f;
    std::vector<Line> out;
    for (float k = -r; k < r; k += gap) out.push_back ({ c + n * k - u * r, c + n * k + u * r });
    return out;
}

/** The same inside a small box, already cut to it. */
void strokes (juce::Path& out, juce::Rectangle<float> area, float angle, float gap)
{
    for (const auto& l : straight (area, angle, gap))
    {
        const juce::Line<float> line (l.front(), l.back());
        P a, b;
        int found = 0;
        for (const auto& [p, q] : { std::pair { area.getTopLeft(), area.getTopRight() }, { area.getTopRight(), area.getBottomRight() }, { area.getBottomRight(), area.getBottomLeft() }, { area.getBottomLeft(), area.getTopLeft() } })
            if (P at; line.intersects (juce::Line<float> (p, q), at)) (found++ == 0 ? a : b) = at;
        if (found < 2 || a.getDistanceFrom (b) < 1.0f) continue;
        out.startNewSubPath (a);
        out.lineTo (b);
    }
}

//============================================================================== the bodies
Shape bodyOf (const Instrument& i) { return { { i.body, i.heel() }, i.holes }; }

/** Matte black: cut facets round the edge, and almost nothing on the flat. */
void stone (Graver& g, const Shape& shape)
{
    const Depth depth (shape);
    const Light light { depth, 15, 15, false, [] (float d, P) { return juce::jlimit (0.0f, 34.0f, d - 15.0f) * 0.20f; } };
    g.outline (shape, 1.3f);
    juce::Path rim, flat, edge;
    Graver::hatch (rim, depth.levels (1.6f, 15.0f, 1.9f), depth, 0, 1.9f, [&] (P p) { return std::pow (light (p), 1.6f); }, { 1.15f, -0.02f });
    g.fill (rim, InstrumentPicture::ink);
    for (const auto& l : depth.levels (15.0f, 15.1f, 1.0f))
    {
        const auto even = along (l, 1.5f);
        for (std::size_t i = 0; i < even.size(); ++i)
            if (i == 0) edge.startNewSubPath (even[i]); else edge.lineTo (even[i]);
        edge.closeSubPath();
    }
    g.line (edge, 0.7f);
    Graver::hatch (flat, straight (depth.area.reduced (15.0f), -0.62f, 3.4f), depth, 16.5f, 3.4f, [&] (P p) { return std::pow (juce::jmin (1.2f, light (p)), 1.7f); }, { 0.60f, -0.045f });
    g.fill (flat, InstrumentPicture::ink);
}

/** Bone: level lines round the skull and its hollows, as frost would settle on it, and teeth. */
void bone (Graver& g, const Instrument& inst, Shape shape)
{
    shape.holes.push_back (inst.mouth);
    const Depth depth (shape);
    const auto lump = [] (float x, float y, float wide, float high) { return std::exp (-juce::square (x / wide) - juce::square (y / high)); };
    const Light light { depth, 22, 19, true, [&] (float, P p)
    {
        const float y = std::abs (p.y), brow = 846.0f + 0.36f * (y - 20.0f);
        return 22.0f * std::sqrt (juce::jmax (0.0f, 1.0f - juce::square ((p.x - 905.0f) / 130.0f) - juce::square (p.y / 190.0f))) // the crown
             + 13.0f * std::exp (-juce::square ((p.x - brow) / 12.0f)) * smoothstep (4, 18, y) * smoothstep (128, 96, y)
             + 15.0f * lump (p.x - 746.0f, y - 114.0f, 26, 24) - 20.0f * lump (p.x - 698.0f, y - 86.0f, 20, 18)     // cheekbone, and what is hollow under it
             - 15.0f * lump (p.x - 846.0f, y - 126.0f, 18, 20) + 8.0f * lump (p.x - 606.0f, y - 92.0f, 40, 14);       // temple and jaw
    }, 1.5f, false };
    const auto tone = [&] (P p) // the crown lies farther from the lamp than an instrument usually goes, and is what one should see
    {
        const float crown = smoothstep (800, 900, p.x), strings = smoothstep (760, 740, p.x) * smoothstep (66, 54, std::abs (p.y));
        return std::pow (light (p) * (1.0f + 0.55f * crown) + 0.06f * crown, 1.5f) * (1.0f - 0.5f * strings);
    };
    constexpr float gap = 2.8f;
    g.outline (shape, 1.4f);
    juce::Path lines;
    Graver::hatch (lines, depth.levels (2.2f, 190.0f, gap), depth, 0, gap, tone, { 1.15f, -0.01f, 0.86f });
    g.fill (lines, InstrumentPicture::ink);

    // The sockets are deep: the light still catches the far wall, and the rest is night.
    juce::Path walls;
    for (const auto& hole : inst.holes)
    {
        const Depth in ({ { hole }, {} });
        const Light far { in, 26, -30, true, {}, 1.5f, false };
        Graver::hatch (walls, in.levels (3.2f, 17.0f, 2.8f), in, 0, 2.8f, [&] (P p) { return std::pow (far (p), 2.0f) * smoothstep (18, 3, in.at (p)); }, { 0.75f });
    }
    g.fill (walls, InstrumentPicture::ink);

    for (const auto& t : inst.teeth)
    {
        const Depth tooth ({ { t }, {} });
        const Light shine { tooth, 5, 6, true, {}, 0.7f, false };
        juce::Path enamel;
        Graver::hatch (enamel, straight (tooth.area, 0, 1.5f), tooth, 0.9f, 1.5f, [&] (P p) { return std::pow (shine (p), 1.3f); }, { 1.0f });
        g.outline (pathOf (t), 0.8f);
        g.fill (enamel, InstrumentPicture::ink);
    }

    juce::Random r (13);
    juce::Path cracks;
    for (const auto& [from, angle, pieces] : { std::tuple { P (990, -34), 4.95f, 17 }, { P (926, -46), 5.6f, 7 }, { P (948, -40), 4.2f, 6 } })
    {
        Line l { from };
        for (int i = 0; i < pieces; ++i) l.push_back (l.back() + P().getPointOnCircumference (between (r, 4, 10), angle + bell (r, 0, 0.55f)));
        for (const auto& part : Graver::cut (l, depth, 0, 2.0f))
        {
            std::vector<float> widths;
            for (std::size_t i = 0; i < part.size(); ++i) widths.push_back (4.4f - 3.6f * static_cast<float> (i) / static_cast<float> (part.size() - 1));
            Graver::swell (cracks, part, widths);
        }
    }
    g.fill (cracks, InstrumentPicture::night);
}

/** Raw wood: the lines are the grain. They rise in one flame and break at the sawn end. */
void timber (Graver& g, const Shape& shape, float gap, bool body)
{
    const Depth depth (shape);
    const Noise noise (8), slow (21), grain (34);
    const Light light { depth, 14, 13, true, [&] (float, P p) { return 3.2f * noise (p, 110, 80, 2); } };
    std::vector<Line> lines;
    const auto area = depth.area;
    for (float y = area.getY() - 60; y < area.getBottom() + 60; y += gap)
    {
        Line l;
        for (float x = area.getX() - 2; x < area.getRight() + 2; x += 3.0f)
        {
            float to = y + 46.0f * slow ({ x, y }, 380, 200, 2);
            if (body) // where the saw met the heart of the tree
                to -= 30.0f * std::exp (-juce::square ((x - 770.0f) / 92.0f)) * std::exp (-juce::square ((y - 60.0f) / 95.0f));
            l.push_back ({ x, to });
        }
        lines.push_back (std::move (l));
    }
    g.outline (shape, 1.6f);
    juce::Path wood, cracks;
    Graver::hatch (wood, lines, depth, 1.0f, gap, [&] (P p) { return juce::jlimit (0.03f, 1.0f, light (p) * (0.60f + 0.62f * grain (p, 70, 4, 3))); }, { 0.98f });
    g.fill (wood, InstrumentPicture::ink);
    if (! body) return;
    for (const auto& [y, length, seed] : { std::tuple { -150.0f, 60.0f, 50 }, { 150.0f, 120.0f, 350 }, { 84.0f, 70.0f, 284 }, { 24.0f, 40.0f, 224 } })
    {
        juce::Random r (seed);
        Line l;
        float at = y;
        for (float x = 890; x > 890 - length; x -= 7.0f, at += bell (r, 0, 1.0f)) l.push_back ({ x, at });
        for (const auto& part : Graver::cut (l, depth, 0, 4.0f))
        {
            std::vector<float> widths;
            for (std::size_t i = 0; i < part.size(); ++i) widths.push_back (4.2f - 3.8f * static_cast<float> (i) / static_cast<float> (part.size() - 1));
            Graver::swell (cracks, part, widths);
        }
    }
    g.fill (cracks, InstrumentPicture::night);
}

/** Frost: level lines, as wind draws them in a drift, and hoar grains along the edge. */
void snow (Graver& g, const Shape& shape, float gap)
{
    const Depth depth (shape);
    const Light light { depth, 62, 46, true, {}, 3.5f };
    g.outline (shape, 1.2f);
    juce::Path drift, hoar;
    Graver::hatch (drift, depth.levels (2.4f, 190.0f, gap), depth, 0, gap, [&] (P p) { return std::pow (light (p), 0.8f); }, { 0.86f, 0.02f, 0.86f });
    g.fill (drift, InstrumentPicture::ink);
    juce::Random r (3);
    for (const auto& [a, b] : Shape { shape.solids, {} }.edges())
    {
        const float grains = a.getDistanceFrom (b) * 1.6f;
        for (int i = 0; i < static_cast<int> (grains + r.nextFloat()); ++i)
        {
            const P p = (a + (b - a) * r.nextFloat()).getPointOnCircumference (seldomLong (r, 2.4f), between (r, 0, 2.0f * pi));
            const float s = between (r, 0.35f, 1.1f);
            hoar.addPath (pathOf ({ p + P (-s, 0), p + P (0, -s), p + P (s, 0), p + P (0, s) }));
        }
    }
    g.fill (hoar, InstrumentPicture::ink);
}

/** Metal: level lines from the brush, broken by scars that show the night. */
void iron (Graver& g, const Shape& shape, float gap, int scars, std::uint32_t seed, float gain, bool deep = false)
{
    const Depth depth (shape);
    const Noise noise (seed);
    const Light light { depth, 5, 5 };
    const auto area = depth.area;
    std::vector<Line> lines;
    for (float y = area.getY() + 1; y < area.getBottom(); y += gap) lines.push_back ({ { area.getX(), y }, { area.getRight(), y } });
    g.outline (shape, 1.3f);
    juce::Path brush, dark, bright, bevel;
    Graver::hatch (brush, lines, depth, 1.0f, gap, [&] (P p) { return juce::jlimit (0.0f, 1.0f, light (p) * (1.05f - 1.25f * juce::jlimit (0.0f, 0.75f, noise (p, 90, 60, 4, 0.6f) + 0.12f))); }, { gain });
    g.fill (brush, InstrumentPicture::ink);

    juce::Random r (static_cast<int> (seed));
    const auto scar = [&] (P from, float angle, float length, float width)
    {
        for (const auto& l : Graver::cut ({ from, from + P (std::cos (angle), std::sin (angle)) * length }, depth, 2.0f, 4.0f))
        {
            std::vector<float> wide, thin;
            Line beside;
            for (std::size_t i = 0; i < l.size(); ++i)
            {
                const float w = std::sin (0.25f + (pi - 0.35f) * static_cast<float> (i) / static_cast<float> (l.size() - 1));
                wide.push_back (width * w);
                thin.push_back (w);
                beside.push_back (l[i] + P (-1.9f, 0.6f));
            }
            Graver::swell (dark, l, wide);
            if (width > 3) Graver::swell (bright, beside, thin);
        }
    };
    for (int i = 0; i < scars; ++i)
    {
        const P from { between (r, area.getX(), area.getRight()), between (r, area.getY(), area.getBottom()) };
        const float angle = bell (r, 0.6f, 0.35f);
        scar (from, angle, seldomLong (r, 24), 1.9f);
    }
    for (int i = 0; i < 4 && deep; ++i) // side by side, from one claw
        scar ({ 722.0f + 11.0f * static_cast<float> (i), 66.0f + 3.0f * static_cast<float> (i) }, 1.02f + 0.03f * static_cast<float> (i), 78.0f - 6.0f * static_cast<float> (i), 4.6f);
    g.fill (dark, InstrumentPicture::night);
    g.fill (bright, InstrumentPicture::ink);
    for (const auto& l : depth.levels (4.4f, 4.5f, 1.0f))
    {
        const auto even = along (l, 1.2f);
        for (std::size_t i = 0; i < even.size(); ++i)
            if (i == 0) bevel.startNewSubPath (even[i]); else bevel.lineTo (even[i]);
        bevel.closeSubPath();
    }
    g.line (bevel, 0.7f);
}

/** Dark wood in planks, as a boat is built. The lines follow each plank to the stern. */
void hull (Graver& g, const Shape& shape)
{
    const Depth depth (shape);
    const Noise grain (11);
    const auto half = [] (float x) { return 134.0f * std::sqrt (juce::jlimit (0.0004f, 1.0f, 1.0f - std::pow (juce::jlimit (0.0f, 1.0f, (x - 660.0f) / 272.0f), 2.3f))) + 4.0f; };
    const auto plank = [&] (P p) { const float u = (p.y - 3.0f) / half (p.x) * 4.5f + 9.5f; return u - std::floor (u); };
    const Light light { depth, 12, 11, true, [&] (float, P p) { return 2.4f * plank (p); } };
    g.outline (shape, 1.4f);

    const auto bent = [&] (float v) { Line l; for (float x = 380; x < 931; x += 3.0f) l.push_back ({ x, 3.0f + v * half (x) }); return l; };
    juce::Path wood, seams, edges;
    std::vector<float> widths;
    for (int i = -6; i < 60; ++i)
    {
        const float v = -1.02f + (static_cast<float> (i) + 0.5f) * 2.04f / 54.0f, f = plank ({ 700.0f, 3.0f + v * half (700.0f) });
        for (const auto& l : Graver::cut (bent (v), depth, 1.0f))
        {
            widths.clear();
            for (const auto p : l) widths.push_back (2.04f / 54.0f * half (p.x) * juce::jlimit (0.0f, 0.84f, light (p) * (0.70f + 0.55f * grain (p, 80, 6, 3)) * (0.45f + 0.75f * f)));
            Graver::swell (wood, l, widths);
        }
    }
    g.fill (wood, InstrumentPicture::ink);
    for (int i = 0; i < 10; ++i)
        for (const auto& l : Graver::cut (bent (-1.0f + static_cast<float> (i) * 2.0f / 9.0f), depth, 1.0f, 4.0f))
            for (std::size_t k = 0; k < l.size(); ++k)
            {
                if (k == 0) { seams.startNewSubPath (l[k]); edges.startNewSubPath (l[k] + P (0, 1)); }
                else        { seams.lineTo (l[k]); edges.lineTo (l[k] + P (0, 1)); }
            }
    g.line (seams, 2.1f, InstrumentPicture::night);
    g.line (edges, 0.7f);
}

//============================================================================== the hardware
void bolt (Graver& g, P at, float r, float angle)
{
    juce::Path cross;
    const P slot = P (std::cos (angle), std::sin (angle)) * (r * 0.62f);
    cross.startNewSubPath (at - slot);
    cross.lineTo (at + slot);
    g.outline (pathOf (disc (at, r)), 0.9f);
    g.line (cross, 1.0f);
}

juce::Path rounded (juce::Rectangle<float> r, float corner)
{
    juce::Path p;
    p.addRoundedRectangle (r, corner);
    return p;
}

/** An opening in the metal, and the circuit under it. */
void circuit (Graver& g, const Instrument& inst)
{
    const auto shape = pathOf (inst.panel);
    g.outline (shape, 1.2f);
    const Depth depth ({ { inst.panel }, {} });
    juce::Path traces, pads;
    for (int k = 0; k < 12; ++k)
    {
        const float i = static_cast<float> (k), y = -134.0f + 5.2f * i, x = 628.0f + 8.0f * static_cast<float> (k % 3), s = k % 2 != 0 ? 5.0f : -5.0f;
        const Line way { { x, y }, { x + 34 + 7 * i, y }, { x + 39 + 7 * i, y + s }, { x + 92 + 6 * i, y + s }, { x + 97 + 6 * i, y }, { 866, y } };
        for (const auto& l : Graver::cut (way, depth, 4.0f, 1.0f))
        {
            for (std::size_t n = 0; n < l.size(); ++n)
                if (n == 0) traces.startNewSubPath (l[n]); else traces.lineTo (l[n]);
            for (const auto end : { l.front(), l.back() }) pads.addEllipse (juce::Rectangle<float> (3.6f, 3.6f).withCentre (end));
        }
    }
    g.line (traces, 0.75f);
    g.fill (pads, InstrumentPicture::ink);
    for (const auto& chip : { juce::Rectangle<float> (690, -110, 36, 18), { 752, -114, 24, 24 }, { 808, -120, 24, 26 }, { 646, -120, 16, 22 } })
    {
        juce::Path legs, face;
        g.fill (rounded (chip.expanded (1.5f), 1.5f), InstrumentPicture::night);
        g.outline (rounded (chip, 0.1f), 0.9f);
        for (float x = chip.getX() + 2; x < chip.getRight() - 1; x += 3.4f)
        {
            legs.addLineSegment ({ x, chip.getY(), x, chip.getY() - 3 }, 0.9f);
            legs.addLineSegment ({ x, chip.getBottom(), x, chip.getBottom() + 3 }, 0.9f);
        }
        strokes (face, chip.reduced (1.5f), -0.7f, 2.6f);
        g.fill (legs, InstrumentPicture::ink);
        g.line (face, 0.45f);
    }
}

constexpr std::array<int, 10> marked { 3, 5, 7, 9, 12, 15, 17, 19, 21, 24 };

/** Our own marks on the board, one kind for each instrument. */
std::vector<Outline> inlays (const Instrument& inst, int n)
{
    const float x = inst.fingerX (static_cast<float> (n)), w = inst.fretX (static_cast<float> (n)) - inst.fretX (static_cast<float> (n - 1)), h = inst.half (x);
    const bool twice = n % 12 == 0;
    switch (inst.kind)
    {
        case InstrumentKind::Rhythm: // a splinter from the low side, two at the octave
        {
            const float s = juce::jmin (w * 0.30f, 8.0f);
            std::vector<Outline> out { { { x - s * 0.5f, h - 2.5f }, { x + s * 0.9f, h - 2.5f }, { x + s * 0.2f, h - 27 } } };
            if (twice) out.push_back ({ { x - s * 0.9f, -h + 2.5f }, { x + s * 0.5f, -h + 2.5f }, { x - s * 0.2f, -h + 27 } });
            return out;
        }
        case InstrumentKind::Heavy: // axe cuts
        {
            const float s = juce::jmin (w * 0.12f, 3.0f);
            const auto one = [&] (float dx) { return Outline { { x + dx - s, -13 }, { x + dx + s * 0.4f, -15 }, { x + dx + s * 1.6f, 13 }, { x + dx + s * 0.2f, 15 } }; };
            return twice ? std::vector<Outline> { one (-s * 2.2f), one (s * 1.6f) } : std::vector<Outline> { one (-s * 0.3f) };
        }
        case InstrumentKind::Clean: // three grains of snow, five at the octave
        {
            const float r = juce::jmin (w * 0.13f, 2.8f);
            std::vector<Outline> out;
            for (int i = twice ? -2 : -1; i <= (twice ? 2 : 1); ++i)
                out.push_back (disc ({ x + (i % 2 != 0 ? r * 1.1f : -r * 1.1f), static_cast<float> (i) * (twice ? 12.0f : 9.0f) }, i % 2 != 0 ? r : r * 0.7f, 16));
            return out;
        }
        case InstrumentKind::Industrial: // a machined slot with a gap
        {
            const float s = juce::jmin (w * 0.3f, 7.0f);
            std::vector<Outline> out { boxed (x - s, h - 13, x + s, h - 10.4f), boxed (x - s, h - 8.4f, x + s * 0.2f, h - 5.8f) };
            if (twice) { out.push_back (boxed (x - s, -h + 5.8f, x + s, -h + 8.4f)); out.push_back (boxed (x - s * 0.2f, -h + 10.4f, x + s, -h + 13)); }
            return out;
        }
        case InstrumentKind::FingerBass: // boat nails
        {
            std::vector<Outline> out;
            for (const float y : twice ? std::vector<float> { -18, -8, 8, 18 } : std::vector<float> { -6, 6 }) out.push_back (disc ({ x, y }, 2.3f, 16));
            return out;
        }
        case InstrumentKind::DriveBass: // a steel wedge
        {
            const float s = juce::jmin (w * 0.34f, 10.0f);
            if (! twice) return { { { x - s, -4 }, { x + s, -7 }, { x + s, 7 }, { x - s, 4 } } };
            std::vector<Outline> out;
            for (const float y : { -11.0f, 11.0f }) out.push_back ({ { x - s, y - 3 }, { x + s, y - 5.5f }, { x + s, y + 5.5f }, { x - s, y + 3 } });
            return out;
        }
    }
    return {};
}

/** Lines along the strings, cut to a small outline. */
void ruled (juce::Path& out, const Outline& o, float gap)
{
    const auto box = pathOf (o).getBounds();
    for (float y = box.getY() + gap * 0.5f; y < box.getBottom(); y += gap)
    {
        float from = 1e6f, to = -1e6f;
        for (std::size_t i = 0; i < o.size(); ++i)
        {
            const P a = o[i], b = o[(i + 1) % o.size()];
            if ((a.y > y) == (b.y > y)) continue;
            const float x = a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y);
            from = juce::jmin (from, x);
            to = juce::jmax (to, x);
        }
        if (to <= from) continue;
        out.startNewSubPath (from, y);
        out.lineTo (to, y);
    }
}

/** The board stays dark, so that the strings and the lit places read. */
void neck (Graver& g, const Instrument& inst)
{
    g.outline (pathOf (inst.board()), 1.1f);
    juce::Path wires, shine, marks, lines;
    for (int n = 1; n <= Instrument::frets; ++n)
    {
        const float x = inst.fretX (static_cast<float> (n)), h = inst.half (x);
        wires.startNewSubPath (x, -h);
        wires.lineTo (x, h);
        shine.startNewSubPath (x + 1.6f, -h);
        shine.lineTo (x + 1.6f, h);
    }
    g.line (wires, 1.1f, juce::Colour (0xffa9bad2));
    g.line (shine, 0.35f);
    for (const int n : marked)
        for (const auto& o : inlays (inst, n))
        {
            marks.addPath (pathOf (o));
            ruled (lines, o, 1.5f);
        }
    g.line (marks, 0.6f);
    g.line (lines, 0.6f);
    g.fill (pathOf (boxed (-5, -inst.half (0), 0, inst.half (0))), InstrumentPicture::ink);
}

void pickup (Graver& g, const Instrument& inst, const Instrument::Pickup& u)
{
    using Kind = Instrument::Pickup::Kind;
    const float h = inst.half (u.x) + (u.kind == Kind::Slim ? 1.0f : 5.0f);
    const auto shell = juce::Rectangle<float> (u.width, 2 * h).withCentre ({ u.x, 0 }).expanded (1.5f);
    g.fill (rounded (shell.expanded (2.2f), 3.7f), InstrumentPicture::night);
    g.outline (rounded (shell, 1.5f), 1.2f);
    juce::Path wound;
    for (float x = shell.getX() + 3; x < shell.getRight() - 1.5f; x += 2.6f)
    {
        Line l;
        std::vector<float> widths;
        for (float y = shell.getY() + 1.5f; y < shell.getBottom() - 1.4f; y += 3.0f)
        {
            l.push_back ({ x, y });
            widths.push_back (2.6f * (0.05f + 0.16f * smoothstep (h, -h, y)));
        }
        Graver::swell (wound, l, widths, 0.12f);
    }
    g.fill (wound, InstrumentPicture::ink);

    if (u.kind == Kind::Bar)
    {
        juce::Path blades;
        for (const float d : { -u.width * 0.22f, u.width * 0.22f }) blades.addRectangle (juce::Rectangle<float> (3.2f, 2 * h - 14).withCentre ({ u.x + d, 0 }));
        g.fill (blades, InstrumentPicture::ink);
        return;
    }
    juce::Path poles, middles;
    for (int s = 0; s < inst.strings; ++s)
        for (const float side : { -1.0f, 1.0f })
        {
            if (u.kind == Kind::Slim && side > 0) continue;
            const P off = u.kind == Kind::Slim ? P() : u.kind == Kind::Pole ? P (side * u.width * 0.23f, 0) : P (0, side * 4.2f);
            const P at = P (u.x, inst.stringY (s, u.x)) + off;
            poles.addEllipse (juce::Rectangle<float> (5.4f, 5.4f).withCentre (at));
            middles.addEllipse (juce::Rectangle<float> (2.2f, 2.2f).withCentre (at));
        }
    g.outline (poles, 0.8f);
    g.fill (middles, InstrumentPicture::ink);
}

void bridge (Graver& g, const Instrument& inst)
{
    const float b = inst.scale, h = inst.half (b), w = inst.spacing (b) * 0.42f;
    const juce::Rectangle<float> base (b - 9, -h - 4, 42, 2 * h + 8);
    g.fill (rounded (base.expanded (2.0f), 2.0f), InstrumentPicture::night);
    g.outline (rounded (base, 0.1f), 1.2f);
    for (int s = 0; s < inst.strings; ++s)
    {
        const float y = inst.stringY (s, b), back = 4.0f * static_cast<float> (s) / static_cast<float> (inst.strings);
        const juce::Rectangle<float> saddle (b - 5, y - w, 30 - back, 2 * w);
        juce::Path lines;
        g.outline (rounded (saddle, 0.1f), 0.9f);
        for (float at = y - w + 1; at < y + w; at += 1.5f)
        {
            Line l;
            std::vector<float> widths;
            for (float x = saddle.getX() + 0.6f; x < saddle.getRight() - 0.5f; x += 2.4f)
            {
                l.push_back ({ x, at });
                widths.push_back (1.5f * (0.10f + 0.62f * smoothstep (b + 26, b - 4, x) * smoothstep (y + w, y - w, at)));
            }
            Graver::swell (lines, l, widths);
        }
        g.fill (lines, InstrumentPicture::ink);
        bolt (g, { b + 17 - back, y }, 2.3f, static_cast<float> (s));
    }
}

void dial (Graver& g, const Instrument::Dial& d)
{
    juce::Path grip, hand;
    for (int i = 0; i < 40; ++i)
    {
        const float a = 2.0f * pi * static_cast<float> (i) / 40.0f;
        grip.startNewSubPath (d.place.getPointOnCircumference (d.radius * 0.74f, a));
        grip.lineTo (d.place.getPointOnCircumference (d.radius, a));
    }
    hand.startNewSubPath (d.place);
    hand.lineTo (d.place - P (d.radius * 0.3f, d.radius * 0.6f));
    g.fill (pathOf (disc (d.place, d.radius + 1.8f)), InstrumentPicture::night);
    g.outline (pathOf (disc (d.place, d.radius)), 1.0f);
    g.line (grip, 0.6f);
    g.outline (pathOf (disc (d.place, d.radius * 0.70f)), 0.7f);
    g.line (hand, 1.4f);
}

void keys (Graver& g, const Instrument& inst)
{
    const float w = inst.strings == 9 ? 6.0f : 9.0f;
    juce::Path stems, wings, grips;
    for (const auto& t : inst.tuners)
    {
        stems.addRectangle (juce::Rectangle<float>::leftTopRightBottom (t.peg.x - 1.5f, juce::jmin (t.post.y, t.peg.y), t.peg.x + 1.5f, juce::jmax (t.post.y, t.peg.y)));
        wings.addRoundedRectangle (juce::Rectangle<float> (2 * w + 2, 11.2f).withCentre (t.peg), 1.0f);
        for (float x = t.peg.x + w * 0.1f; x < t.peg.x + w; x += 1.9f)
        {
            grips.startNewSubPath (x, t.peg.y - 4.4f);
            grips.lineTo (x, t.peg.y + 4.4f);
        }
    }
    g.outline (stems, 0.7f);
    g.outline (wings, 0.9f);
    g.line (grips, 0.55f);
}

void posts (Graver& g, const Instrument& inst)
{
    const float r = inst.strings == 9 ? 4.0f : 6.3f;
    juce::Path around, round, middle;
    for (const auto& t : inst.tuners)
        for (const auto& [path, size] : { std::pair { &around, r + 1.4f }, { &round, r }, { &middle, r * 0.5f } })
            path->addEllipse (juce::Rectangle<float> (2 * size, 2 * size).withCentre (t.post));
    g.fill (around, InstrumentPicture::night);
    g.outline (round, 1.0f);
    g.line (middle, 0.7f);
}

} // namespace

//==============================================================================
InstrumentPicture::InstrumentPicture (const Instrument& inst)
{
    Graver g (marks_);
    const Shape body = bodyOf (inst), head { { inst.head }, inst.slot.empty() ? std::vector<Outline> {} : std::vector<Outline> { inst.slot } };
    keys (g, inst);
    switch (inst.kind)
    {
        case InstrumentKind::Rhythm:     stone (g, head); bone (g, inst, body); break;
        case InstrumentKind::Heavy:      timber (g, head, 2.6f, false); timber (g, body, 3.0f, true); break;
        case InstrumentKind::Clean:      snow (g, head, 3.6f); snow (g, body, 4.0f); break;
        case InstrumentKind::Industrial:
            iron (g, head, 2.4f, 24, 4, 0.72f);
            iron (g, body, 2.4f, 70, 6, 0.72f, true);
            circuit (g, inst);
            for (const auto& p : { P (612, -128), P (846, -146), P (578, 152), P (846, 150), P (450, 92), P (556, 128), P (874, -40), P (874, 80), P (668, 130) }) bolt (g, p, 4.2f, p.x);
            break;
        case InstrumentKind::FingerBass: timber (g, head, 2.4f, false); hull (g, body); break;
        case InstrumentKind::DriveBass:
            stone (g, head);
            stone (g, body);
            iron (g, { { inst.plate }, {} }, 2.2f, 26, 5, 0.85f);
            for (const auto& p : { P (784, -118), P (866, -78), P (866, 82), P (802, 118), P (752, 118), P (738, -40) }) bolt (g, p, 5.0f, p.x);
            break;
    }
    neck (g, inst);
    for (const auto& u : inst.pickups) pickup (g, inst, u);
    bridge (g, inst);
    for (const auto& d : inst.dials) dial (g, d);
    posts (g, inst);
}

void InstrumentPicture::draw (juce::Graphics& g) const
{
    for (const auto& m : marks_)
    {
        g.setColour (m.colour);
        if (m.width > 0) g.strokePath (m.path, juce::PathStrokeType (m.width));
        else             g.fillPath (m.path);
    }
}

juce::Rectangle<float> InstrumentPicture::bounds() const
{
    juce::Rectangle<float> all;
    for (const auto& m : marks_) all = all.isEmpty() ? m.path.getBounds() : all.getUnion (m.path.getBounds());
    return all.expanded (2.0f);
}

} // namespace ui
