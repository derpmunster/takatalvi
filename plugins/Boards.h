#pragma once
#include "EngineKeeper.h"
#include <BoardModel.h>
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

/** The orders of both boards: what the window shows, what the project keeps, what the engine plays, and the
    way back. Undo steps are not saved, and opening a project forgets them.

    Never for the audio thread. A host may open a project from any thread, so a lock keeps that apart from the
    window. */
class Boards final : public BoardModel
{
public:
    static constexpr std::size_t maxSteps = 100;

    Boards (EngineKeeper&, juce::AudioProcessor&, juce::AudioProcessorValueTreeState&, bool hasBass);

    bool hasBoard (tkt::BoardKind k) const override { return k == tkt::BoardKind::Guitar || hasBass_; }
    tkt::BoardOrder order (tkt::BoardKind) const override;
    bool setOrder (tkt::BoardKind, const tkt::BoardOrder&) override;
    /** Both at once, as one step of undo. What stands on both stays on the guitar's. */
    void setOrders (const tkt::BoardOrder& guitar, const tkt::BoardOrder& bass);
    bool canUndo() const override;
    bool canRedo() const override;
    void undo() override { step (undo_, redo_); }
    void redo() override { step (redo_, undo_); }
    juce::AudioProcessorValueTreeState& parameters() override { return parameters_; }

    void save (juce::ValueTree&) const;
    /** What is not there, or cannot be read, is an empty board. */
    void load (const juce::ValueTree&);
    /** How long echoes may go on after the last sound. Any thread. */
    double tailSeconds() const noexcept { return rings_ ? 10.0 : 0.0; }

private:
    using Orders = std::array<tkt::BoardOrder, 2>; // by BoardKind
    static constexpr const char* names[] { "board", "bass_board" };

    Orders orders() const { const std::scoped_lock l (lock_); return orders_; }
    void change (const Orders&);
    void play (const Orders&);
    void step (std::vector<Orders>& from, std::vector<Orders>& to);
    void tellEveryone();

    EngineKeeper& engine_;
    juce::AudioProcessor& processor_;
    juce::AudioProcessorValueTreeState& parameters_;
    const bool hasBass_;

    mutable std::mutex lock_;
    Orders orders_ {};
    std::vector<Orders> undo_, redo_; // the last step last
    std::atomic<bool> rings_ { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Boards)
};
