#pragma once
#include <optional>
#include <tkt/Pedals.h>

/** Orders as the hand sees them: one row in which the amp has a place too. Place 0 is nearest the string,
    and with n pedals the row has n + 1 places. Nothing here knows of a window. */
namespace ui {

inline int placeOf (const tkt::BoardOrder& o, tkt::PedalId p) noexcept
{
    for (int i = 0; i < o.count; ++i)
        if (o.pedals[static_cast<std::size_t> (i)] == p)
            return i < o.beforeAmp ? i : i + 1;
    return -1;
}

/** Nothing for the amp's own place. */
inline std::optional<tkt::PedalId> pedalAt (const tkt::BoardOrder& o, int place) noexcept
{
    if (place < 0 || place > o.count || place == o.beforeAmp)
        return {};
    return o.pedals[static_cast<std::size_t> (place < o.beforeAmp ? place : place - 1)];
}

inline tkt::BoardOrder taken (const tkt::BoardOrder& o, tkt::PedalId p) noexcept
{
    tkt::BoardOrder left;
    for (int i = 0; i < o.count; ++i)
        if (const auto q = o.pedals[static_cast<std::size_t> (i)]; ! (q == p))
        {
            left.pedals[static_cast<std::size_t> (left.count++)] = q;
            left.beforeAmp += i < o.beforeAmp ? 1 : 0;
        }
    return left;
}

/** The order after `p` is put on `place`, wherever it was. The amp and the others make room. Nothing if the
    board is full. */
inline std::optional<tkt::BoardOrder> placed (const tkt::BoardOrder& o, tkt::PedalId p, int place) noexcept
{
    auto to = taken (o, p);
    if (to.count >= tkt::kMaxOnBoard)
        return {};
    place = place < 0 ? 0 : place > to.count + 1 ? to.count + 1 : place;
    const bool before = place <= to.beforeAmp;
    const int at = before ? place : place - 1;
    for (int i = to.count; i > at; --i)
        to.pedals[static_cast<std::size_t> (i)] = to.pedals[static_cast<std::size_t> (i - 1)];
    to.pedals[static_cast<std::size_t> (at)] = p;
    ++to.count;
    to.beforeAmp += before ? 1 : 0;
    return to;
}

} // namespace ui
