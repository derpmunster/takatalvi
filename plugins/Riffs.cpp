#include "Riffs.h"
#include <BassLineData.h>
#include <RiffData.h>
#include <algorithm>
#include <utility>

/** A file that was compiled in, by its name. The tests see to it that all of them can be read. */
template <typename Get>
static std::optional<tkt::Riff> readFile (Get&& get, const char* resource)
{
    int size = 0;
    const char* data = get (resource, size);
    if (data == nullptr)
        return {};
    std::vector<tkt::TextError> errors;
    auto riff = tkt::parseRiff ({ data, static_cast<std::size_t> (size) }, errors);
    jassert (riff.has_value());
    return riff;
}

const std::vector<Riffs::Entry>& Riffs::all()
{
    static const auto riffs = []
    {
        std::vector<Entry> list;
        for (int i = 0; i < RiffData::namedResourceListSize; ++i)
        {
            const juce::String file (RiffData::getNamedResourceOriginalFilename (RiffData::namedResourceList[i]));
            auto guitar = readFile (RiffData::getNamedResource, RiffData::namedResourceList[i]);
            if (! guitar)
                continue;
            Entry e { file.upToLastOccurrenceOf (".", false, false), std::move (*guitar), {} };
            for (int b = 0; b < BassLineData::namedResourceListSize; ++b)
                if (file == BassLineData::getNamedResourceOriginalFilename (BassLineData::namedResourceList[b]))
                    e.bass = readFile (BassLineData::getNamedResource, BassLineData::namedResourceList[b]);
            list.push_back (std::move (e));
        }
        std::sort (list.begin(), list.end(), [] (const Entry& a, const Entry& b) { return a.id < b.id; });
        return list;
    }();
    return riffs;
}

void Riffs::choose (int index)
{
    if (! available_ || index >= static_cast<int> (all().size()))
        return;
    index = juce::jmax (-1, index);
    if (index == chosen_)
        return;
    play (index);
    sendChangeMessage();
    tellHost (processor_);
}

void Riffs::play (int index)
{
    const auto* e = index >= 0 ? &all()[static_cast<std::size_t> (index)] : nullptr;
    engine_.change ([&] (tkt::Engine& engine)
    {
        chosen_ = index;
        engine.setRiff (e != nullptr ? &e->guitar : nullptr, e != nullptr && e->bass ? &*e->bass : nullptr);
    });
}

void Riffs::hold (bool down)
{
    if (! available_)
        return;
    wanted_ = down;
    tellHands();
}

void Riffs::tellHands()
{
    if (wanted_ != told_ && hands_.holdRiff (wanted_)) told_ = wanted_;
    if (wanted_ == told_) stopTimer();
    else if (! isTimerRunning()) startTimer (30);
}

void Riffs::save (juce::ValueTree& state) const
{
    const int index = chosen_;
    if (index >= 0) state.setProperty ("riff", all()[static_cast<std::size_t> (index)].id, nullptr);
    else            state.removeProperty ("riff", nullptr);
}

void Riffs::load (const juce::ValueTree& state)
{
    if (! available_)
        return;
    const auto id = state.getProperty ("riff").toString();
    int index = -1;
    for (std::size_t i = 0; i < all().size(); ++i)
        if (all()[i].id == id) index = static_cast<int> (i);
    if (index == chosen_)
        return;
    play (index);
    sendChangeMessage();
}
