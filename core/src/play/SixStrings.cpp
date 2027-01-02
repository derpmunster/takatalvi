#include <tkt/SixStrings.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <vector>

namespace tkt {

namespace {

constexpr double kTiny = 1e-9;

/** Where the strings of the nine-string go: the string on the six, and how many octaves up. */
struct Way
{
    struct To { int string = 0, octave = 0; };
    std::array<To, kMaxStrings> to {};
};

/** The low strings can only go up an octave. The middle ones have both ways. The high ones stay at their pitch, or go an
    octave down where the neck ends. */
std::vector<Way> allWays()
{
    std::vector<Way> ways;
    for (int middle = 0; middle <= 3; ++middle) // so many of the three go up
        for (const int high : { 0, -1 })
        {
            Way w;
            for (int s = 0; s < kMaxStrings; ++s)
                w.to[static_cast<std::size_t> (s)] = s < 3 + middle ? Way::To { s, 1 } : Way::To { s - 3, s < 6 ? 0 : high };
            ways.push_back (w);
        }
    return ways;
}

/** Notes that the hand holds or slurs together, one after the other in the riff's order. */
struct Group { std::size_t from = 0, to = 0; };

bool slurred (const RiffEvent& e) noexcept { return e.art == Articulation::HammerOn || e.art == Articulation::PullOff || e.art == Articulation::Slide; }

std::vector<Group> groupsOf (const std::vector<RiffEvent>& events)
{
    std::vector<Group> groups;
    double end = -1;
    for (std::size_t i = 0; i < events.size(); ++i)
    {
        const auto& e = events[i];
        if (i == 0 || (e.start >= end - kTiny && ! slurred (e))) groups.push_back ({ i, i });
        groups.back().to = i + 1;
        end = std::max (end, e.start + e.length);
    }
    return groups;
}

class Fitter
{
public:
    Fitter (const Riff& r, const Tuning& six) : riff_ (r), six_ (six), ways_ (allWays()), groups_ (groupsOf (r.events)) {}

    /** The cheapest way for every group, from the first to the last. */
    std::vector<std::size_t> choose() const
    {
        const std::size_t many = ways_.size();
        std::vector<std::vector<std::size_t>> before (groups_.size(), std::vector<std::size_t> (many, 0));
        std::vector<double> cost (many, 0);
        for (std::size_t g = 0; g < groups_.size(); ++g)
        {
            std::vector<double> next (many, std::numeric_limits<double>::max());
            for (std::size_t w = 0; w < many; ++w)
            {
                const double own = within (groups_[g], ways_[w]);
                for (std::size_t last = 0; last < (g == 0 ? 1 : many); ++last)
                {
                    const double all = own + (g == 0 ? 0 : cost[last] + between (groups_[g - 1], ways_[last], groups_[g], ways_[w]));
                    if (all < next[w] - kTiny) { next[w] = all; before[g][w] = last; }
                }
            }
            cost = next;
        }
        std::vector<std::size_t> chosen (groups_.size(), 0);
        auto w = static_cast<std::size_t> (std::min_element (cost.begin(), cost.end()) - cost.begin());
        for (std::size_t g = groups_.size(); g-- > 0;)
        {
            chosen[g] = w;
            w = before[g][w];
        }
        return chosen;
    }

    std::vector<RiffEvent> played (const std::vector<std::size_t>& chosen) const
    {
        std::vector<RiffEvent> out;
        for (std::size_t g = 0; g < groups_.size(); ++g)
        {
            const auto first = out.size();
            for (std::size_t i = groups_[g].from; i < groups_[g].to; ++i)
            {
                auto e = riff_.events[i];
                const auto to = ways_[chosen[g]].to[static_cast<std::size_t> (e.string)];
                e.fret = fretOf (e, to);
                while (e.fret < 0) e.fret += 12;
                while (e.fret > kMaxFret) e.fret -= 12;
                e.string = to.string;
                const auto taken = std::find_if (out.begin() + static_cast<std::ptrdiff_t> (first), out.end(), [&] (const RiffEvent& o) { return o.string == e.string && o.start + o.length > e.start + kTiny; });
                if (taken == out.end()) out.push_back (e);
                else if (taken->start < e.start - kTiny) // the new stroke takes the string over
                {
                    taken->length = e.start - taken->start;
                    out.push_back (e);
                }
            }
            reach (out, first);
        }
        return out;
    }

private:
    int fretOf (const RiffEvent& e, Way::To to) const noexcept
    {
        return e.fret + riff_.tuning.midi[static_cast<std::size_t> (e.string)] + 12 * to.octave - six_.midi[static_cast<std::size_t> (to.string)];
    }

    double within (Group g, const Way& w) const
    {
        double cost = 0;
        for (std::size_t i = g.from; i < g.to; ++i)
        {
            const auto& e = riff_.events[i];
            const auto to = w.to[static_cast<std::size_t> (e.string)];
            const int fret = fretOf (e, to);
            if (fret < 0 || fret > kMaxFret) cost += 200;
            cost += 0.3 * std::abs (to.octave); // its own pitch, if all else is alike
            for (std::size_t j = i + 1; j < g.to; ++j)
            {
                const auto& o = riff_.events[j];
                if (o.string == e.string || o.start >= e.start + e.length - kTiny || e.start >= o.start + o.length - kTiny) continue;
                const auto other = w.to[static_cast<std::size_t> (o.string)];
                if (other.string == to.string) cost += 100;
                else if ((other.string > to.string) != (o.string > e.string)) cost += 4; // the bass of a chord stays its bass
                else if (const int f = fretOf (o, other); f > 0 && fret > 0 && std::abs (f - fret) > kMaxStretch && std::abs (o.fret - e.fret) <= kMaxStretch) cost += 15;
            }
        }
        return cost;
    }

    /** A line that leaps an octave where it took a step. */
    double between (Group a, const Way& wa, Group b, const Way& wb) const
    {
        const auto& last = riff_.events[a.to - 1];
        const auto& next = riff_.events[b.from];
        const int from = wa.to[static_cast<std::size_t> (last.string)].octave, to = wb.to[static_cast<std::size_t> (next.string)].octave;
        const double rest = next.start - last.start - last.length;
        return std::abs (from - to) * (rest > 0.9 ? 2.0 : 6.0);
    }

    /** An open string that is fretted now may be out of the hand's reach. Then it goes to the octave that the hand can hold. */
    void reach (std::vector<RiffEvent>& out, std::size_t first) const
    {
        for (std::size_t i = first; i < out.size(); ++i)
        {
            auto& e = out[i];
            if (e.fret == 0) continue;
            int low = kMaxFret + 1, high = 0;
            for (std::size_t j = first; j < out.size(); ++j)
                if (const auto& o = out[j]; j != i && o.fret > 0 && o.string != e.string && o.start < e.start + e.length - kTiny && e.start < o.start + o.length - kTiny)
                {
                    low = std::min (low, o.fret);
                    high = std::max (high, o.fret);
                }
            const auto held = [&] (int fret) { return fret >= 0 && fret <= kMaxFret && (fret == 0 || (high - fret <= kMaxStretch && fret - low <= kMaxStretch)); };
            if (high == 0 || high - low > kMaxStretch || held (e.fret)) continue;
            for (const int other : { e.fret + 12, e.fret - 12 })
                if (held (other)) { e.fret = other; break; }
        }
    }

    const Riff& riff_;
    const Tuning& six_;
    std::vector<Way> ways_;
    std::vector<Group> groups_;
};

} // namespace

Riff onSixStrings (const Riff& riff)
{
    const auto six = Tuning::guitarSix();
    if (riff.tuning.strings <= six.strings || riff.events.empty()) return riff;
    Riff out = riff;
    const Fitter fitter (riff, six);
    out.events = fitter.played (fitter.choose());
    out.tuning = six;
    out.root = riff.root;
    return out;
}

} // namespace tkt
