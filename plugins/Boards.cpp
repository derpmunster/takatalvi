#include "Boards.h"
#include <tkt/BoardText.h>

using tkt::BoardKind;

static std::size_t at (BoardKind k) noexcept { return static_cast<std::size_t> (k); }

Boards::Boards (EngineKeeper& e, juce::AudioProcessor& p, juce::AudioProcessorValueTreeState& s, bool hasBass)
    : engine_ (e), processor_ (p), parameters_ (s), hasBass_ (hasBass)
{
}

tkt::BoardOrder Boards::order (BoardKind k) const
{
    const std::scoped_lock l (lock_);
    return orders_[at (k)];
}

bool Boards::canUndo() const { const std::scoped_lock l (lock_); return ! undo_.empty(); }
bool Boards::canRedo() const { const std::scoped_lock l (lock_); return ! redo_.empty(); }

bool Boards::setOrder (BoardKind kind, const tkt::BoardOrder& wanted)
{
    if (! hasBoard (kind) || ! tkt::isValid (wanted))
        return false;
    auto next = orders();
    next[at (kind)] = tkt::tidy (wanted);
    auto& other = next[at (kind == BoardKind::Guitar ? BoardKind::Bass : BoardKind::Guitar)];
    for (int i = 0; i < wanted.count; ++i)
        other = tkt::without (other, wanted.pedals[static_cast<std::size_t> (i)]);
    change (next);
    return true;
}

void Boards::setOrders (const tkt::BoardOrder& guitar, const tkt::BoardOrder& bass)
{
    if (! tkt::isValid (guitar) || ! tkt::isValid (bass))
        return;
    Orders next { tkt::tidy (guitar), hasBass_ ? tkt::tidy (bass) : tkt::BoardOrder {} };
    for (int i = 0; i < guitar.count; ++i)
        next[1] = tkt::without (next[1], guitar.pedals[static_cast<std::size_t> (i)]);
    change (next);
}

/** As one step of undo. */
void Boards::change (const Orders& next)
{
    {
        const std::scoped_lock l (lock_);
        if (next == orders_)
            return;
        if (undo_.size() == maxSteps) undo_.erase (undo_.begin());
        undo_.push_back (orders_);
        redo_.clear();
        play (next);
    }
    tellEveryone();
}

void Boards::step (std::vector<Orders>& from, std::vector<Orders>& to)
{
    {
        const std::scoped_lock l (lock_);
        if (from.empty())
            return;
        to.push_back (orders_);
        const auto next = from.back();
        from.pop_back();
        play (next);
    }
    tellEveryone();
}

/** With the lock held. */
void Boards::play (const Orders& next)
{
    orders_ = next;
    bool rings = false;
    for (const auto kind : { BoardKind::Guitar, BoardKind::Bass })
        if (hasBoard (kind))
        {
            const auto& o = orders_[at (kind)];
            engine_.change ([&] (tkt::Engine& e) { e.setBoard (kind, o); }); // does nothing if it is the same
            for (int i = 0; i < o.count; ++i)
            {
                const auto type = o.pedals[static_cast<std::size_t> (i)].type;
                rings = rings || type == tkt::PedalType::Kaiku || type == tkt::PedalType::Usva;
            }
        }
    rings_ = rings;
}

void Boards::tellEveryone()
{
    sendChangeMessage();
    tellHost (processor_);
}

void Boards::save (juce::ValueTree& state) const
{
    const std::scoped_lock l (lock_);
    for (const auto kind : { BoardKind::Guitar, BoardKind::Bass })
        if (hasBoard (kind))
            state.setProperty (names[at (kind)], juce::String (tkt::boardText (orders_[at (kind)])), nullptr);
}

void Boards::load (const juce::ValueTree& state)
{
    Orders next {};
    for (const auto kind : { BoardKind::Guitar, BoardKind::Bass })
        if (hasBoard (kind))
        {
            std::string why;
            next[at (kind)] = tkt::parseBoard (state.getProperty (names[at (kind)]).toString().toStdString(), why).value_or (tkt::BoardOrder {});
        }
    for (int i = 0; i < next[0].count; ++i)
        next[1] = tkt::without (next[1], next[0].pedals[static_cast<std::size_t> (i)]);
    {
        const std::scoped_lock l (lock_);
        undo_.clear();
        redo_.clear();
        play (next);
    }
    sendChangeMessage();
}
