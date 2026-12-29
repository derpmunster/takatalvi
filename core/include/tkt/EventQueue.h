#pragma once
#include "Performance.h"
#include <array>
#include <cstdint>

namespace tkt {

/** Strokes and releases waiting for their sample, in order of time and then of arrival.
    Fixed size, so the audio thread can use it. */
class EventQueue
{
public:
    struct Event
    {
        std::int64_t time = 0;
        bool isRelease = false, isBend = false;
        Stroke stroke;
        Release release;
        Bend bend;
    };

    static constexpr int kCapacity = 1024;
    /** Room only releases may use, so a flood of strokes cannot leave a note stuck. */
    static constexpr int kReserved = 256;

    void clear() noexcept { count_ = 0; }
    bool empty() const noexcept { return count_ == 0; }
    const Event& front() const noexcept { return events_[0]; }

    /** False if the queue is full and the event was dropped. */
    bool push (const Event& e) noexcept
    {
        if (count_ >= (e.isRelease ? kCapacity : kCapacity - kReserved))
            return false;

        int i = count_++;
        for (; i > 0 && at (i - 1).time > e.time; --i)
            at (i) = at (i - 1);
        at (i) = e;
        return true;
    }

    void popFront() noexcept { erase (0); }

    /** Forgets strokes on this string that lie after `time`: the hand has let go of it. */
    void cancelStrokesAfter (std::int64_t time, int string) noexcept
    {
        for (int i = count_ - 1; i >= 0 && at (i).time > time; --i)
            if (! at (i).isRelease && ! at (i).isBend && at (i).stroke.string == string)
                erase (i);
    }

    /** Forgets releases and bends on this string that lie after `time`: a new stroke has taken it over. */
    void cancelReleasesAfter (std::int64_t time, int string) noexcept
    {
        for (int i = count_ - 1; i >= 0 && at (i).time > time; --i)
            if ((at (i).isRelease && at (i).release.string == string) || (at (i).isBend && at (i).bend.string == string))
                erase (i);
    }

private:
    Event& at (int i) noexcept { return events_[static_cast<std::size_t> (i)]; }

    void erase (int index) noexcept
    {
        for (int i = index + 1; i < count_; ++i)
            at (i - 1) = at (i);
        --count_;
    }

    std::array<Event, kCapacity> events_ {};
    int count_ = 0;
};

} // namespace tkt
