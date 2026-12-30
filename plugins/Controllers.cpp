#include "Controllers.h"
#include "EngineKeeper.h"
#include <algorithm>
#include <utility>

Controllers::Controllers (juce::AudioProcessor& p, juce::AudioProcessorValueTreeState& s, bool isAvailable)
    : processor_ (p), parameters_ (s), available_ (isAvailable), touched_ (static_cast<std::size_t> (p.getParameters().size()))
{
    last_.fill (-1);
}

//============================================================================== the window's side
std::vector<tkt::ControllerTie> Controllers::ties() const
{
    const std::scoped_lock l (lock_);
    return ties_;
}

juce::String Controllers::learning() const
{
    const std::scoped_lock l (lock_);
    return learning_;
}

/** With the lock held. */
void Controllers::use (std::vector<tkt::ControllerTie> next)
{
    std::stable_sort (next.begin(), next.end(), [] (const auto& a, const auto& b) { return a.controller < b.controller; });
    ties_ = std::move (next);

    Table table;
    std::size_t at = 0;
    for (int c = 0; c <= tkt::kLastController; ++c)
    {
        table.first[static_cast<std::size_t> (c)] = static_cast<std::uint16_t> (table.moves.size());
        for (; at < ties_.size() && ties_[at].controller == c; ++at)
            if (const auto* p = find (ties_[at].parameter))
                table.moves.push_back ({ static_cast<std::size_t> (p->getParameterIndex()), p->convertTo0to1 (ties_[at].from), p->convertTo0to1 (ties_[at].to) });
    }
    table.first.back() = static_cast<std::uint16_t> (table.moves.size());
    tables_.give (std::move (table));
    startTimerHz (30);
}

bool Controllers::tie (const tkt::ControllerTie& t)
{
    const auto range = tkt::parameterRange (t.parameter);
    if (! available_ || ! range || find (t.parameter) == nullptr || t.controller < 0 || t.controller > tkt::kLastController)
        return false;
    auto wanted = t;
    wanted.from = juce::jlimit (range->min, range->max, t.from);
    wanted.to = juce::jlimit (range->min, range->max, t.to);
    {
        const std::scoped_lock l (lock_);
        auto next = ties_;
        std::erase_if (next, [&] (const auto& other) { return other.parameter == t.parameter; });
        next.push_back (std::move (wanted));
        use (std::move (next));
    }
    sendChangeMessage();
    tellHost (processor_);
    return true;
}

void Controllers::untie (const juce::String& parameterID)
{
    {
        const std::scoped_lock l (lock_);
        auto next = ties_;
        if (std::erase_if (next, [&] (const auto& t) { return parameterID == juce::String (t.parameter); }) == 0)
            return;
        use (std::move (next));
    }
    sendChangeMessage();
    tellHost (processor_);
}

void Controllers::learn (const juce::String& parameterID)
{
    const auto wanted = available_ && parameters_.getParameter (parameterID) != nullptr ? parameterID : juce::String();
    {
        const std::scoped_lock l (lock_);
        if (wanted == learning_)
            return;
        learning_ = wanted;
        listening_ = false;
        caught_ = -1;
        listening_ = wanted.isNotEmpty();
        startTimerHz (30);
    }
    sendChangeMessage();
}

juce::String Controllers::text (const juce::String& name) const
{
    const std::scoped_lock l (lock_);
    return juce::String (tkt::writeControllers ({ name.toStdString(), ties_ }));
}

juce::String Controllers::setText (const juce::String& wanted)
{
    if (! available_)
        return "This plugin hears no controllers.";
    std::vector<tkt::TextError> errors;
    auto map = tkt::parseControllers (wanted.toStdString(), errors);
    if (map)
        for (const auto& t : map->ties)
            if (find (t.parameter) == nullptr)
                errors.push_back ({ 0, "this plugin has no '" + t.parameter + "'" });
    if (! map || ! errors.empty())
    {
        juce::StringArray lines;
        for (const auto& e : errors) lines.add ((e.line > 0 ? "Line " + juce::String (e.line) + ": " : juce::String()) + juce::String (e.message));
        return lines.joinIntoString ("\n");
    }
    {
        const std::scoped_lock l (lock_);
        use (std::move (map->ties));
    }
    sendChangeMessage();
    tellHost (processor_);
    return {};
}

//============================================================================== the audio thread
bool Controllers::moved (int controller, int value) noexcept
{
    if (controller < 0 || controller > tkt::kLastController)
        return false;
    if (auto* next = tables_.take())
        tkt::Handover<Table>::finish (std::exchange (table_, next));

    // A controller that says again where it stands has not moved. Some send all of theirs when the song starts.
    const bool still = std::exchange (last_[static_cast<std::size_t> (controller)], value) == value;
    if (! still && listening_.exchange (false))
    {
        caught_ = controller;
        return true;
    }
    if (! isTied (controller))
        return false;
    const auto& parameters = processor_.getParameters();
    const float place = static_cast<float> (value) / 127.0f;
    for (std::size_t i = table_->first[static_cast<std::size_t> (controller)]; i < table_->first[static_cast<std::size_t> (controller) + 1]; ++i)
    {
        const auto& m = table_->moves[i];
        parameters.getUnchecked (static_cast<int> (m.index))->setValue (m.from + place * (m.to - m.from));
        touched_[m.index].store (true, std::memory_order_release);
    }
    return true;
}

//============================================================================== the way back
void Controllers::publish()
{
    const auto& parameters = processor_.getParameters();
    const bool byHand = juce::MessageManager::existsAndIsCurrentThread(); // so that a host can record it as a movement
    for (std::size_t i = 0; i < touched_.size(); ++i)
        if (touched_[i].exchange (false, std::memory_order_acquire))
        {
            auto* p = parameters[static_cast<int> (i)];
            if (byHand) p->beginChangeGesture();
            p->sendValueChangedMessageToListeners (p->getValue());
            if (byHand) p->endChangeGesture();
        }
}

void Controllers::timerCallback()
{
    publish();
    if (const int controller = caught_.exchange (-1); controller >= 0)
        if (const auto id = learning(); id.isNotEmpty())
        {
            learn ({});
            tie (tkt::tieFor (controller, id.toStdString()));
        }
    const std::scoped_lock l (lock_);
    tables_.collect();
    if (ties_.empty() && learning_.isEmpty()) stopTimer();
}

//============================================================================== the project
void Controllers::save (juce::ValueTree& state) const
{
    const std::scoped_lock l (lock_);
    if (ties_.empty()) state.removeProperty ("controllers", nullptr);
    else               state.setProperty ("controllers", juce::String (tkt::writeControllers ({ {}, ties_ })), nullptr);
}

void Controllers::load (const juce::ValueTree& state)
{
    if (! available_)
        return;
    std::vector<tkt::TextError> errors;
    auto map = tkt::parseControllers (state.getProperty ("controllers").toString().toStdString(), errors).value_or (tkt::ControllerMap {});
    std::erase_if (map.ties, [this] (const auto& t) { return find (t.parameter) == nullptr; });
    {
        const std::scoped_lock l (lock_);
        for (auto& t : touched_) t = false; // the project's own values count
        if (map.ties == ties_)
            return;
        use (std::move (map.ties));
    }
    sendChangeMessage();
}
