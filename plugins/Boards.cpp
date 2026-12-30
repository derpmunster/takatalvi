#include "Boards.h"
#include <tkt/BoardText.h>

using tkt::BoardKind;

static std::size_t at (BoardKind k) noexcept { return static_cast<std::size_t> (k); }

Boards::Boards (tkt::Engine& e, juce::AudioProcessor& p, juce::AudioProcessorValueTreeState& s, bool hasBass)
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
    {
        const std::scoped_lock l (lock_);
        auto next = orders_;
        next[at (kind)] = tkt::tidy (wanted);
        auto& other = next[at (kind == BoardKind::Guitar ? BoardKind::Bass : BoardKind::Guitar)];
        for (int i = 0; i < wanted.count; ++i)
            other = tkt::without (other, wanted.pedals[static_cast<std::size_t> (i)]);
        if (next == orders_)
            return true;

        if (undo_.size() == maxSteps) undo_.erase (undo_.begin());
        undo_.push_back (orders_);
        redo_.clear();
        play (next);
    }
    tellEveryone();
    return true;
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
            engine_.setBoard (kind, o); // does nothing if it is the same
            for (int i = 0; i < o.count; ++i)
            {
                const auto type = o.pedals[static_cast<std::size_t> (i)].type;
                rings = rings || type == tkt::PedalType::Kaiku || type == tkt::PedalType::Usva;
            }
        }
    rings_ = rings;
    visits_ = 0;
    startTimer (500);
}

/** The engine cannot free the old order itself. Soon after a change it is done with it; if nothing plays, the
    next change takes care of it. */
void Boards::timerCallback()
{
    const std::scoped_lock l (lock_);
    engine_.collect();
    if (++visits_ == 3) stopTimer();
}

void Boards::tellEveryone()
{
    sendChangeMessage();
    processor_.updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged (true));
}

void Boards::prepare (double sampleRate, int maxBlock)
{
    const std::scoped_lock l (lock_);
    engine_.prepare (sampleRate, maxBlock);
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
