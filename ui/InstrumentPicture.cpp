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

    /** Any other height over an area, for the outline of where it is above 0. */
    Depth (juce::Rectangle<float> over, const std::function<float (P)>& height) : area (over), origin_ (over.getPosition()), w_ (static_cast<int> (over.getWidth() / step)), h_ (static_cast<int> (over.getHeight() / step))
    {
        d_.reserve (static_cast<std::size_t> (w_ * h_));
        for (int y = 0; y < h_; ++y)
            for (int x = 0; x < w_; ++x) d_.push_back (x == 0 || y == 0 || x == w_ - 1 || y == h_ - 1 ? -1.0f : height (place (x, y)));
    }
    juce::Path above (float level = 0) const
    {
        juce::Path p;
        for (const auto& l : levels (level, level + 0.5f, 1.0f)) p.addPath (pathOf (l));
        p.setUsingNonZeroWinding (false);
        return p;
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

    void fill (juce::Path p, juce::Colour c) { p.setUsingNonZeroWinding (true); put (std::move (p), c, 0); }
    void fillAsIs (juce::Path p, juce::Colour c) { put (std::move (p), c, 0); }
    /** What follows is seen only inside this, until it is called with nothing. */
    /** Each with a ring of night, so that a line they lie on stays behind them. */
    void grains (const juce::Path& p)
    {
        line (p, 2.4f, InstrumentPicture::night);
        fill (p, InstrumentPicture::ink);
    }
    void only (juce::Path p = {}) { within_ = p.isEmpty() ? nullptr : std::make_shared<const juce::Path> (std::move (p)); }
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
        marks_.push_back ({ std::move (p), c, width, within_ });
    }
    std::vector<InstrumentPicture::Mark>& marks_;
    std::shared_ptr<const juce::Path> within_;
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

//------------------------------------------------------------------------------ as manga inks it
/** A shape cut out of the night: white, with a second line round it at a distance. */
void cutOut (Graver& g, const Shape& shape)
{
    juce::Path edges;
    for (const auto& o : shape.solids) edges.addPath (pathOf (o));
    g.line (edges, 11.0f);
    g.line (edges, 8.0f, InstrumentPicture::night);
    g.fill (edges, InstrumentPicture::ink);
    juce::Path holes;
    for (const auto& o : shape.holes) holes.addPath (pathOf (o));
    g.fill (holes, InstrumentPicture::night);
}

/** All of it in one path, with the holes left out. */
juce::Path filled (const Shape& s)
{
    juce::Path p;
    for (const auto& o : s.solids) p.addPath (pathOf (o));
    for (auto o : s.holes)
    {
        std::reverse (o.begin(), o.end());
        p.addPath (pathOf (o));
    }
    return p;
}

/** A sheet of dots, the larger the darker. `tone` is 0 to 1. */
juce::Path screentone (juce::Rectangle<float> area, float pitch, const Shade& tone)
{
    juce::Path out;
    int row = 0;
    for (float y = area.getY(); y < area.getBottom(); y += pitch * 0.5f, ++row)
        for (float x = area.getX() + (row % 2 != 0 ? pitch * 0.5f : 0.0f); x < area.getRight(); x += pitch)
            if (const float r = pitch * std::sqrt (juce::jlimit (0.0f, 0.42f, 0.5f * tone ({ x, y })) / pi); r > 0.35f)
                out.addEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre ({ x, y }));
    return out;
}

/** The height of a round edge, `wide` across. */
float dome (float depth, float wide, float high) noexcept { return high * std::sqrt (juce::jmax (0.0f, 1.0f - juce::square (1.0f - juce::jlimit (0.0f, 1.0f, depth / wide)))); }

/** A white shape with its shade: dots, and black where it is darkest. Gives back how bright each place is; the lamp is
    above, to the left. */
Depth inked (Graver& g, const Shape& shape, const Depth& depth, const std::function<float (P)>& height, float black = 0.06f)
{
    cutOut (g, shape);
    const Depth h (depth.area.expanded (12.0f), height);
    const Depth light (depth.area.expanded (4.0f), [&] (P p)
    {
        constexpr float e = 3.0f;
        const float gx = (h.at (p + P (e, 0)) - h.at (p - P (e, 0))) / (2 * e), gy = (h.at (p + P (0, e)) - h.at (p - P (0, e))) / (2 * e);
        return (gx * 0.38f + gy * 0.72f + 0.58f) / std::sqrt (gx * gx + gy * gy + 1.0f);
    });
    g.only (filled (shape));
    g.fill (screentone (light.area, 4.8f, [&] (P p) { return smoothstep (0.50f, 0.0f, light.at (p)); }), InstrumentPicture::night);
    g.fillAsIs (Depth (light.area, [&] (P p) { return black - light.at (p); }).above(), InstrumentPicture::night);
    g.only();
    juce::Path edges; // or a hair of white would shine through where black meets black
    for (const auto* list : { &shape.solids, &shape.holes })
        for (const auto& o : *list) edges.addPath (pathOf (o));
    g.line (edges, 1.2f, InstrumentPicture::night);
    return light;
}

/** One stroke of a pen that is pressed at `from` and lifted at `to`, bent by `bow`. */
void stroke (juce::Path& out, P from, P to, float width, float bow = 0)
{
    const P along = to - from, across { -along.y, along.x };
    const P side = across * (0.5f * width / juce::jmax (1e-3f, along.getDistanceFromOrigin())), middle = (from + to) * 0.5f + across * bow;
    out.startNewSubPath (from - side);
    out.quadraticTo (middle - side * 0.6f, to);
    out.quadraticTo (middle + side * 0.6f, from + side);
    out.closeSubPath();
}

/** Strokes side by side from one line of places to another. */
void strokesBetween (juce::Path& out, juce::Random& r, P a0, P a1, P b0, P b1, int count, float width, float bow = 0)
{
    for (int i = 0; i < count; ++i)
    {
        const float t = (static_cast<float> (i) + between (r, 0.2f, 0.8f)) / static_cast<float> (count);
        const P from = a0 + (a1 - a0) * t, to = b0 + (b1 - b0) * t;
        stroke (out, from, from + (to - from) * between (r, 0.55f, 1.0f), width * between (r, 0.7f, 1.2f), bow);
    }
}

/** The skull: white bone, black shadow with torn edges, dots between the two. */
void skull (Graver& g, const Instrument& inst, const Shape& shape)
{
    const auto ink = InstrumentPicture::ink, night = InstrumentPicture::night;
    const Depth depth ({ { inst.body }, inst.holes });
    const auto lump = [] (float x, float y, float wide, float high) { return std::exp (-juce::square (x / wide) - juce::square (y / high)); };
    const auto height = [&] (P p)
    {
        const float y = std::abs (p.y), brow = 850.0f + 0.62f * (y - 40.0f);
        return dome (depth.at (p), 46, 30)
             + 40.0f * std::sqrt (juce::jmax (0.0f, 1.0f - juce::square ((p.x - 890.0f) / 150.0f) - juce::square (p.y / 200.0f)))
             + 12.0f * std::exp (-juce::square ((p.x - brow) / 13.0f)) * smoothstep (2, 16, y) * smoothstep (124, 90, y)
             + 18.0f * lump (p.x - 752.0f, y - 124.0f, 34, 22) - 26.0f * lump (p.x - 696.0f, y - 92.0f, 24, 22)
             - 18.0f * lump (p.x - 840.0f, y - 130.0f, 20, 20);
    };
    inked (g, shape, depth, height);

    // The mouth, with teeth that are in the shadow of the lip on one side.
    g.fill (pathOf (inst.mouth), night);
    juce::Path teeth, plate;
    for (const auto& t : inst.teeth) teeth.addPath (pathOf (t));
    g.fill (teeth, ink);

    // The pen: gums, the brow, the cheek, and the shadows' torn edges.
    auto solid = shape;
    solid.holes.push_back (inst.mouth);
    g.only (filled (solid));
    juce::Random r (5);
    juce::Path pen;
    for (const float side : { -1.0f, 1.0f })
    {
        const auto at = [side] (float x, float y) { return P (x, y * side); };
        for (int i = 0; i < 6; ++i) // over the teeth
        {
            const float y = side * (6.0f + 11.0f * static_cast<float> (i));
            stroke (pen, { 640.0f - 0.0021f * y * y, y }, { 656.0f - 0.004f * y * y + between (r, -2, 5), y * 1.03f }, 2.6f);
        }
        stroke (pen, at (812, -4), at (884, -104), 9.0f, -0.05f);                              // the brow
        stroke (pen, at (826, -10), at (846, -28), 4.0f, 0.12f);                               // and its frown
        stroke (pen, at (836, -5), at (862, -17), 3.2f, 0.12f);
        stroke (pen, at (846, -122), at (874, -140), 5.0f, 0.1f);                              // temple
        strokesBetween (pen, r, at (858, -112), at (886, -118), at (880, -138), at (910, -132), 5, 2.2f);
        strokesBetween (pen, r, at (648, -112), at (690, -94), at (652, -88), at (690, -70), 7, 2.6f, 0.05f); // hollow cheek
        strokesBetween (pen, r, at (728, -148), at (742, -146), at (748, -116), at (764, -118), 4, 2.6f, -0.06f); // cheekbone
        strokesBetween (pen, r, at (550, -82), at (586, -98), at (566, -70), at (596, -84), 5, 2.2f);           // jaw
    }
    strokesBetween (pen, r, { 975, 96 }, { 988, 20 }, { 926, 74 }, { 934, 16 }, 13, 3.0f, -0.04f);              // crown, from below
    strokesBetween (pen, r, { 906, 150 }, { 962, 112 }, { 884, 104 }, { 920, 84 }, 11, 3.0f, 0.04f);
    g.fill (pen, night);

    juce::Path cracks;
    for (const auto& [from, angle, pieces, wide] : { std::tuple { P (984, -58), 4.75f, 13, 5.5f }, { P (934, -62), 5.5f, 6, 3.4f }, { P (946, -58), 3.9f, 6, 3.4f }, { P (722, 150), 0.35f, 5, 4.0f } })
    {
        Line l { from };
        std::vector<float> widths { wide };
        for (int i = 1; i <= pieces; ++i)
        {
            l.push_back (l.back() + P().getPointOnCircumference (between (r, 6, 12), angle + (i % 2 != 0 ? 0.55f : -0.55f) + bell (r, 0, 0.25f)));
            widths.push_back (wide * (1.0f - static_cast<float> (i) / static_cast<float> (pieces)) + 0.3f);
        }
        Graver::swell (cracks, l, widths);
    }
    g.fill (cracks, night);
    g.only();

    // The eyes wait in the dark.
    for (const auto& e : inst.eyes) g.line (pathOf (e), 1.6f, juce::Colour (0xff6f8fae));
}

/** White strings want black under them, from the end of the board to the bridge. */
void underStrings (Graver& g, const Instrument& inst)
{
    const float e = inst.boardEnd() - 8.0f, b = inst.scale;
    juce::Path plate;
    plate.addRectangle (juce::Rectangle<float>::leftTopRightBottom (e, -inst.half (e) - 1, inst.teeth.empty() ? b : 580.0f, inst.half (e) + 1));
    plate.addRectangle (juce::Rectangle<float>::leftTopRightBottom (inst.teeth.empty() ? e + 8 : 635.0f, -inst.half (b) - 7, b + 36, inst.half (b) + 9));
    g.fill (plate, InstrumentPicture::night);
}

/** Lines side by side that swell in the shade: the grain of wood, or the seams of planks. */
void grain (Graver& g, const std::vector<Line>& lines, const Depth& depth, float inset, float width, const Shade& tone)
{
    juce::Path out;
    Graver::hatch (out, lines, depth, inset, width, tone, { 1.0f, 0, 1.0f });
    g.fill (out, InstrumentPicture::night);
}

/** A crack that runs in from an edge, or a scar. */
void crack (juce::Path& out, juce::Random& r, P from, float angle, int pieces, float width, float step = 9.0f)
{
    Line l { from };
    std::vector<float> widths { width };
    for (int i = 1; i <= pieces; ++i)
    {
        l.push_back (l.back() + P (std::cos (angle + bell (r, 0, 0.25f)), std::sin (angle + bell (r, 0, 0.25f))) * between (r, 0.7f * step, 1.3f * step));
        widths.push_back (width * (1.0f - static_cast<float> (i) / static_cast<float> (pieces)) + 0.3f);
    }
    Graver::swell (out, l, widths);
}

/** Raw wood, hewn with an axe: pale, with the grain in black strokes that rise in one flame. */
void timber (Graver& g, const Shape& shape, bool body)
{
    const Depth depth (shape);
    const Noise slow (21), knots (34);
    const auto round = [&] (P p) { return dome (depth.at (p), 22, 17) + 5.0f * slow (p, 150, 90, 2); };
    const auto light = inked (g, shape, depth, round);
    const float gap = body ? 10.5f : 6.5f;
    std::vector<Line> lines;
    for (float y = depth.area.getY() - 60; y < depth.area.getBottom() + 60; y += gap)
    {
        Line l;
        for (float x = depth.area.getX() - 2; x < depth.area.getRight() + 2; x += 3.0f)
        {
            float to = y + 46.0f * slow ({ x, y }, 380, 200, 2);
            if (body) // where the saw met the heart of the tree
                to -= 34.0f * std::exp (-juce::square ((x - 770.0f) / 92.0f)) * std::exp (-juce::square ((y - 60.0f) / 95.0f));
            l.push_back ({ x, to });
        }
        lines.push_back (std::move (l));
    }
    g.only (filled (shape));
    grain (g, lines, depth, body ? 7.0f : 3.0f, gap, [&] (P p) { return 0.05f + 0.52f * smoothstep (-0.02f, 0.62f, knots (p, 110, 17, 1) + 0.3f * smoothstep (0.8f, 0.2f, light.at (p))); });
    if (body)
    {
        juce::Random r (4);
        juce::Path cracks;
        for (const auto& [y, n, w] : { std::tuple { -146.0f, 6, 6.0f }, { -96.0f, 4, 4.0f }, { 132.0f, 10, 7.0f }, { 88.0f, 6, 5.0f } }) crack (cracks, r, { 892, y }, pi, n, w);
        for (int i = 0; i < 5; ++i) crack (cracks, r, { 640.0f + 16.0f * static_cast<float> (i), -190.0f }, 1.9f, 3 + i % 3, 5.0f); // the axe
        g.fill (cracks, InstrumentPicture::night);
    }
    g.only();
}

/** Snow: white and round, with a cold shade of dots, sparks of ice, and grains blown off its edge. */
void snow (Graver& g, const Shape& shape, bool body)
{
    const Depth depth (shape);
    inked (g, shape, depth, [&] (P p) { return dome (depth.at (p), body ? 70.0f : 34.0f, body ? 50.0f : 22.0f); }, 0.0f);
    juce::Path sparks, drifts, blown;
    const auto spark = [&] (P p, float size)
    {
        juce::Path one;
        one.startNewSubPath (p + P (0, -size));
        for (const auto& [mid, to] : { std::pair { P (0.12f, -0.12f), P (0.8f, 0) }, { P (0.12f, 0.12f), P (0, 1) }, { P (-0.12f, 0.12f), P (-0.8f, 0) }, { P (-0.12f, -0.12f), P (0, -1) } }) one.quadraticTo (p + mid * size, p + to * size);
        one.closeSubPath();
        sparks.addPath (one);
    };
    if (body)
    {
        for (const auto& [x, y, size] : { std::tuple { 828.0f, -86.0f, 26.0f }, { 862.0f, -52.0f, 11.0f }, { 622.0f, -112.0f, 15.0f }, { 520.0f, 104.0f, 10.0f }, { 768.0f, -128.0f, 9.0f } }) spark ({ x, y }, size);
        for (const auto& [x, y, w] : { std::tuple { 700.0f, -112.0f, 70.0f }, { 790.0f, -30.0f, 60.0f }, { 804.0f, -12.0f, 34.0f }, { 640.0f, 112.0f, 62.0f }, { 664.0f, 124.0f, 30.0f } }) stroke (drifts, { x, y }, { x + w, y - 0.12f * w }, 3.4f, -0.12f);
    }
    else spark ({ -166, -20 }, 10);
    g.only (filled (shape));
    g.fill (drifts, InstrumentPicture::night);
    g.fill (sparks, InstrumentPicture::night);
    g.only();
    juce::Random r (3);
    for (const auto& [a, b] : Shape { shape.solids, {} }.edges())
        for (int i = 0; i < static_cast<int> (a.getDistanceFrom (b) * 0.16f + r.nextFloat()); ++i)
        {
            const float s = between (r, 0.8f, 2.4f), away = 9.0f + seldomLong (r, 5.0f);
            const P at = (a + (b - a) * r.nextFloat()).getPointOnCircumference (away, between (r, 0, 2.0f * pi));
            if (depth.at (at) < 0) blown.addEllipse (juce::Rectangle<float> (2 * s, 2 * s).withCentre (at));
        }
    g.grains (blown);
}

/** The same outline, smaller by this much all round. */
Outline inside (const Outline& o, float by)
{
    Outline out;
    const auto shape = pathOf (o);
    for (std::size_t i = 0; i < o.size(); ++i)
    {
        const P along = o[(i + 1) % o.size()] - o[(i + o.size() - 1) % o.size()];
        const float length = juce::jmax (0.001f, along.getDistanceFromOrigin());
        const P aside (-along.y / length, along.x / length);
        const P a = o[i] + aside * by;
        out.push_back (shape.contains (o[i] + aside * juce::jmin (by, 0.5f)) ? a : o[i] - aside * by);
    }
    return out;
}

/** Black lacquer, as deep as the night: a white edge, a line within it, and the light of a lamp that runs over it. On the
    wings of the body, feathers. */
void lacquer (Graver& g, const Outline& o, bool body)
{
    const auto ink = InstrumentPicture::ink;
    g.fill (pathOf (o), InstrumentPicture::night);
    g.outline (pathOf (o), body ? 3.2f : 2.4f);
    juce::Random r (9);
    juce::Path shine;
    if (body)
    {
        struct Wing { P root, tip; float side; int rows, many; float long_; };
        for (const auto& w : { Wing { { 600, -92 }, { 850, -204 }, 1.0f, 3, 13, 1.0f }, Wing { { 594, 90 }, { 820, 182 }, -1.0f, 3, 12, 0.9f },
                               Wing { { 540, -122 }, { 400, -139 }, -1.0f, 2, 8, 0.6f }, Wing { { 536, 112 }, { 438, 115 }, 1.0f, 2, 6, 0.5f } })
            for (int row = 0; row < w.rows; ++row) // from the edge of the wing inwards, longer towards its root
                for (int i = 0; i < w.many - row; ++i)
                {
                    const float t = (static_cast<float> (i) + 0.5f * static_cast<float> (row % 2)) / static_cast<float> (w.many), left = 1.0f - t;
                    const P at = w.root + (w.tip - w.root) * t, way = (w.tip - w.root) / w.root.getDistanceFrom (w.tip), aside (-way.y * w.side, way.x * w.side);
                    const float length = w.long_ * (24.0f + 30.0f * left + between (r, -3, 3)), in = 8.0f + w.long_ * 27.0f * static_cast<float> (row) * (0.35f + 0.65f * left);
                    stroke (shine, at + aside * in + way * (0.9f * length), at + aside * (in + 0.55f * length), (7.6f - 1.8f * static_cast<float> (row)) * (0.4f + 0.6f * left), -0.2f * w.side);
                }
        strokesBetween (shine, r, { 742, -34 }, { 742, 36 }, { 812, -2 }, { 812, 8 }, 7, 3.0f); // the tail
    }
    else strokesBetween (shine, r, { -196, -66 }, { -170, -30 }, { -130, -44 }, { -120, -22 }, 6, 2.6f);
    g.only (pathOf (inside (o, body ? 6.5f : 4.5f)));
    g.fill (shine, ink);
    g.only();
    g.line (pathOf (inside (o, body ? 8.0f : 5.5f)), 0.9f, ink);
}

/** Dark wood in planks, as a boat is built. The seams follow each plank to the stern. */
void hull (Graver& g, const Shape& shape)
{
    const Depth depth (shape);
    const auto half = [] (float x) { return 134.0f * std::sqrt (juce::jlimit (0.0004f, 1.0f, 1.0f - std::pow (juce::jlimit (0.0f, 1.0f, (x - 660.0f) / 272.0f), 2.3f))) + 4.0f; };
    const Noise wear (11);
    inked (g, shape, depth, [&] (P p) { return dome (depth.at (p), 30, 24); });
    const auto bent = [&] (float v) { Line l; for (float x = 380; x < 931; x += 3.0f) l.push_back ({ x, 3.0f + v * half (x) }); return l; };
    std::vector<Line> seams, fine;
    for (int i = 0; i < 8; ++i) seams.push_back (bent (-1.0f + static_cast<float> (i) * 2.0f / 7.0f));
    for (int i = 0; i < 28; ++i) if (i % 4 != 0) fine.push_back (bent (-1.0f + static_cast<float> (i) * 2.0f / 28.0f));
    g.only (filled (shape));
    grain (g, seams, depth, 0.5f, 5.0f, [&] (P p) { return 0.8f + 0.5f * wear (p, 60, 40, 2); });
    grain (g, fine, depth, 4.0f, 5.0f, [&] (P p) { return 0.62f * smoothstep (0.1f, 0.8f, wear (p, 110, 10, 2)); });
    juce::Path nails;
    for (int i = 0; i < 7; ++i)
        for (const float x : { 612.0f, 760.0f, 850.0f })
            if (const P at { x, 3.0f + (-1.0f + (static_cast<float> (i) + 0.5f) * 2.0f / 7.0f) * half (x) }; depth.at (at) > 8) nails.addEllipse (juce::Rectangle<float> (5, 5).withCentre (at));
    g.fill (nails, InstrumentPicture::night);
    g.only();
}

/** Black steel: a white bevel, dots where the light falls, gleams across it, and scars. */
void steel (Graver& g, const Shape& shape, float bevel, const std::vector<std::pair<float, float>>& gleams, int scars, std::uint32_t seed, bool alone = true)
{
    const auto ink = InstrumentPicture::ink, night = InstrumentPicture::night;
    if (alone) cutOut (g, shape);
    else       g.outline (shape, 1.2f);
    const Depth depth (shape);
    const auto face = depth.above (bevel);
    if (! alone) g.fillAsIs (depth.above (2.0f), ink);
    g.fillAsIs (face, night);
    g.only (face);
    const auto a = depth.area;
    g.fill (screentone (a, 4.8f, [&] (P p) { return 0.62f * smoothstep (0.55f, 0.05f, (p.y - a.getY()) / a.getHeight() + 0.25f * (p.x - a.getX()) / a.getWidth()); }), ink);
    juce::Path shine, scratches;
    for (const auto& [x, w] : gleams) shine.addPath (pathOf ({ { x + 90, a.getY() - 5 }, { x + 90 + w, a.getY() - 5 }, { x + w - 90, a.getBottom() + 5 }, { x - 90, a.getBottom() + 5 } }));
    g.fill (shine, ink);
    juce::Random r (static_cast<int> (seed));
    for (int i = 0; i < scars; ++i)
    {
        const P from { between (r, a.getX(), a.getRight()), between (r, a.getY(), a.getBottom()) };
        const float angle = bell (r, 0.6f, 0.3f), length = between (r, 12, 44);
        stroke (scratches, from, from + P (std::cos (angle), std::sin (angle)) * length, 2.2f);
    }
    g.fill (scratches, ink);
    g.only();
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
        case InstrumentKind::SixString: // a feather, two at the octave
        {
            const float s = juce::jmin (w * 0.34f, 9.0f);
            const auto one = [&] (float y) { return Outline { { x - s, y + 3 }, { x - s * 0.2f, y - 3.5f }, { x + s, y - 4 }, { x + s * 0.3f, y + 2.5f } }; };
            return twice ? std::vector<Outline> { one (-9), one (9) } : std::vector<Outline> { one (0) };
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
    juce::Path wires, shine, marks;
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
        }
    g.fill (marks, InstrumentPicture::ink);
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
    const float r = inst.strings > 5 ? 4.0f : 6.3f;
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
        case InstrumentKind::Rhythm:     steel (g, head, 6.5f, { { -118, 9 }, { -98, 3 }, { -40, 5 } }, 0, 1); skull (g, inst, { { inst.body }, inst.holes }); break;
        case InstrumentKind::Heavy:      timber (g, head, false); timber (g, body, true); break;
        case InstrumentKind::Clean:      snow (g, head, false); snow (g, body, true); break;
        case InstrumentKind::Industrial:
            steel (g, head, 6.0f, { { -118, 8 }, { -100, 3 } }, 5, 24);
            steel (g, body, 8.0f, { { 600, 16 }, { 632, 5 }, { 850, 10 } }, 26, 70);
            circuit (g, inst);
            for (const auto& p : { P (612, -128), P (846, -146), P (578, 152), P (846, 150), P (450, 92), P (556, 128), P (874, -40), P (874, 80), P (668, 130) }) bolt (g, p, 4.2f, p.x);
            break;
        case InstrumentKind::SixString:  lacquer (g, inst.head, false); lacquer (g, inst.body, true); break;
        case InstrumentKind::FingerBass: timber (g, head, false); hull (g, body); break;
        case InstrumentKind::DriveBass:
            steel (g, head, 6.0f, { { -150, 9 }, { -130, 3 }, { -70, 5 } }, 0, 1);
            steel (g, body, 8.0f, { { 560, 14 }, { 588, 4 } }, 0, 1);
            inked (g, { { inst.plate }, {} }, Depth ({ { inst.plate }, {} }), [&, plate = Depth ({ { inst.plate }, {} })] (P p) { return juce::jmin (6.0f, plate.at (p)) * 0.9f; });
            for (const auto& p : { P (784, -118), P (866, -78), P (866, 82), P (802, 118), P (752, 118), P (738, -40) }) bolt (g, p, 5.0f, p.x);
            break;
    }
    underStrings (g, inst);
    neck (g, inst);
    for (const auto& u : inst.pickups) pickup (g, inst, u);
    bridge (g, inst);
    for (const auto& d : inst.dials) dial (g, d);
    posts (g, inst);
}

void InstrumentPicture::draw (juce::Graphics& g) const
{
    for (std::size_t i = 0; i < marks_.size();)
    {
        const auto within = marks_[i].within;
        const juce::Graphics::ScopedSaveState state (g);
        if (within != nullptr) g.reduceClipRegion (*within);
        for (; i < marks_.size() && marks_[i].within == within; ++i)
        {
            const auto& m = marks_[i];
            g.setColour (m.colour);
            if (m.width > 0) g.strokePath (m.path, juce::PathStrokeType (m.width));
            else             g.fillPath (m.path);
        }
    }
}

juce::Rectangle<float> InstrumentPicture::bounds() const
{
    juce::Rectangle<float> all;
    for (const auto& m : marks_)
        if (m.within == nullptr) all = all.isEmpty() ? m.path.getBounds() : all.getUnion (m.path.getBounds());
    return all.expanded (2.0f);
}

} // namespace ui
