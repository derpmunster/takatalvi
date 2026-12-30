#pragma once
#include "Sdk.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <optional>
#include <thread>

namespace tkt::fl {

/** The notes that FL Studio holds in this plugin, handed from its threads to ours without a lock.

    FL calls trigger, release and kill from its mixer or its window thread. The audio thread takes them
    all in at the start of a block, which is where FL puts a note's start.

    Lets go, starts and slides in that order, so that a note repeated without a gap finds its string free.
    A voice goes back to FL as soon as it is let go, because the string's end is the engine's business. */
class Voices
{
public:
    static constexpr int kSlots = 64;     // nine strings; the rest is room for notes that overlap or wait
    static constexpr int kFirstId = 1000; // above every MIDI key, see NoteTouch::id
    static constexpr float kC5 = 6000;    // FL counts the pitch that sounds from C5, which is note 60, in cents

    //== FL's threads
    /** `technique` is NoteTouch's. */
    TVoiceHandle trigger (PVoiceParams params, intptr_t tag, int technique = -1) noexcept
    {
        for (int i = 0; i < kSlots; ++i)
        {
            auto& s = slots_[i];
            int expected = Free;
            if (! s.state.compare_exchange_strong (expected, Filling, std::memory_order_acquire))
                continue;
            s.params.store (params);
            s.tag = tag;
            s.technique = technique;
            s.order = order_.fetch_add (1);
            s.released.store (false);
            s.state.store (Struck, std::memory_order_release);
            return i + 1;
        }
        return FVH_Null;
    }

    void release (TVoiceHandle handle) noexcept
    {
        if (auto* s = find (handle)) s->released.store (true);
    }

    /** After this FL may free the note, so it waits for the audio thread to finish copying five numbers. */
    void kill (TVoiceHandle handle) noexcept
    {
        auto* s = find (handle);
        if (s == nullptr || s->params.exchange (nullptr) == nullptr)
            return;
        while (s->reading.load())
            std::this_thread::yield();
        int expected = Struck;
        if (! s->state.compare_exchange_strong (expected, Free)) // never heard
        {
            expected = Held;
            s->state.compare_exchange_strong (expected, Ended);
        }
    }

    /** Whatever was struck before this is not to sound. */
    void flush() noexcept { flushedAt_.store (order_.load()); flushed_.store (true); }

    //== the audio thread
    /** How loud and where FL wants the channel, from the note struck last. */
    struct Level { float pan = 0.0f, volume = 1.0f; };

    /** Passes on what has happened since the last block. True if everything was flushed. */
    bool takeFlush() noexcept
    {
        if (! flushed_.exchange (false))
            return false;
        const auto at = flushedAt_.load();
        for (auto& s : slots_)
            if (s.state.load (std::memory_order_acquire) == Struck && static_cast<int> (s.order - at) < 0)
            {
                int expected = Struck;
                s.cents = 0;
                s.off = false;
                s.state.compare_exchange_strong (expected, Held);
            }
        return true;
    }

    void play (Engine& engine) noexcept
    {
        for (int i = 0; i < kSlots; ++i)
        {
            auto& s = slots_[i];
            const int state = s.state.load (std::memory_order_acquire);
            if (state == Ended)
            {
                if (! s.off) engine.noteOff (0, kFirstId + i);
                s.state.store (Free, std::memory_order_release);
            }
            else if (state == Held && ! s.off && s.released.load())
                letGo (engine, i);
        }

        int waiting[kSlots], count = 0;
        for (int i = 0; i < kSlots; ++i)
            if (slots_[i].state.load (std::memory_order_acquire) == Struck)
                waiting[count++] = i;
        std::sort (waiting, waiting + count, [this] (int a, int b) { return static_cast<int> (slots_[a].order - slots_[b].order) < 0; });
        for (int k = 0; k < count; ++k)
            strike (engine, waiting[k]);

        for (int i = 0; i < kSlots; ++i)
        {
            auto& s = slots_[i];
            if (s.off || s.state.load (std::memory_order_acquire) != Held)
                continue;
            const auto p = read (s);
            if (! p.has_value())
                continue;
            const float cents = kC5 + p->FinalLevels.Pitch - 100.0f * static_cast<float> (s.key);
            if (std::abs (cents - s.cents) > 0.01f)
            {
                s.cents = cents;
                engine.bend (0, kFirstId + i, cents);
            }
            if (i == last_)
                level_ = levelOf (*p);
        }
    }

    Level level() const noexcept { return level_; }

    /** Gives FL back the notes that have been let go. FL answers with kill(). */
    void giveBack (TFruityPlugHost& host) noexcept
    {
        for (auto& s : slots_)
            if (s.off && ! s.returned && s.state.load (std::memory_order_acquire) == Held)
            {
                s.returned = true;
                host.Voice_Kill (s.tag, 1);
            }
    }

    /** FL gives a note's level, (11^(velocity / 100) - 1) / 10, not its velocity, which goes to 128 and is
        usually 100. This turns it back into the whole number that a VST3 in FL gets over MIDI. */
    static int velocityOf (float level) noexcept
    {
        const double v = 100 * std::log1p (10 * static_cast<double> (std::max (level, 0.0f))) / std::log (11.0);
        return std::clamp (static_cast<int> (std::lround (v)), 0, 127);
    }

private:
    enum State { Free, Filling, Struck, Held, Ended };

    struct Slot
    {
        std::atomic<int> state { Free };
        std::atomic<PVoiceParams> params { nullptr }; // FL's own memory, valid until kill()
        std::atomic<bool> reading { false }, released { false };
        intptr_t tag = 0;
        int technique = -1;
        unsigned order = 0;
        // Only the audio thread uses these.
        int key = 0;
        float cents = 0;
        bool off = false, returned = false;
    };

    Slot* find (TVoiceHandle handle) noexcept { return handle >= 1 && handle <= kSlots ? &slots_[handle - 1] : nullptr; }

    /** A copy of FL's numbers, or nothing if FL has taken the note back. */
    static std::optional<TVoiceParams> read (Slot& s) noexcept
    {
        std::optional<TVoiceParams> copy;
        s.reading.store (true);
        if (const auto* p = s.params.load())
            copy = *p;
        s.reading.store (false);
        return copy;
    }

    static Level levelOf (const TVoiceParams& p) noexcept
    {
        // The final level is the note's own times the channel's volume knob. The note's own has already
        // decided how hard the string is struck, so only the knob is left.
        return { p.FinalLevels.Pan, p.InitLevels.Vol > 1.0e-4f ? std::max (0.0f, p.FinalLevels.Vol / p.InitLevels.Vol) : 1.0f };
    }

    void strike (Engine& engine, int i) noexcept
    {
        auto& s = slots_[i];
        const auto p = read (s);
        int expected = Struck;
        s.off = s.returned = false;
        s.cents = 0;
        if (! p.has_value() || ! s.state.compare_exchange_strong (expected, Held))
            return;

        const float pitch = kC5 + p->FinalLevels.Pitch;
        s.key = static_cast<int> (std::lround (pitch / 100));
        s.cents = pitch - 100.0f * static_cast<float> (s.key);
        if (std::abs (s.cents) <= 0.01f) s.cents = 0;

        NoteTouch touch;
        touch.id = kFirstId + i;
        touch.palm = p->FinalLevels.FCut;
        touch.position = p->FinalLevels.FRes;
        touch.cents = s.cents;
        touch.technique = s.technique;
        if (const int velocity = velocityOf (p->InitLevels.Vol); velocity > 0)
        {
            engine.noteOn (0, s.key, static_cast<float> (velocity) / 127.0f, touch);
            last_ = i;
            level_ = levelOf (*p);
        }
        if (s.released.load())
            letGo (engine, i);
    }

    void letGo (Engine& engine, int i) noexcept
    {
        slots_[i].off = true;
        engine.noteOff (0, kFirstId + i);
    }

    Slot slots_[kSlots];
    std::atomic<unsigned> order_ { 0 }, flushedAt_ { 0 };
    std::atomic<bool> flushed_ { false };
    Level level_;
    int last_ = -1;
};

} // namespace tkt::fl
