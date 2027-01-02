#include "Riffs.h"
#include <BassData.h>
#include <ChordsData.h>
#include <LicksData.h>
#include <PatternsData.h>
#include <RiffsData.h>
#include <SolosData.h>
#include <tkt/SixStrings.h>
#include <algorithm>
#include <map>
#include <optional>
#include <utility>

/** The riffs that were compiled in from one folder, by their file's name. The tests see to it that all of them can be read. */
template <typename Get, typename NameOf>
static std::map<juce::String, tkt::Riff> readFolder (int count, const char* const* resources, Get&& get, NameOf&& nameOf)
{
    std::map<juce::String, tkt::Riff> files;
    for (int i = 0; i < count; ++i)
    {
        int size = 0;
        const char* data = get (resources[i], size);
        std::vector<tkt::TextError> errors;
        auto riff = data != nullptr ? tkt::parseRiff ({ data, static_cast<std::size_t> (size) }, errors) : std::nullopt;
        jassert (riff.has_value());
        if (riff) files.emplace (juce::String (nameOf (resources[i])).upToLastOccurrenceOf (".", false, false), std::move (*riff));
    }
    return files;
}

const std::vector<Riffs::Entry>& Riffs::all()
{
    static const auto riffs = []
    {
        #define TKT_FOLDER(data) readFolder (data::namedResourceListSize, data::namedResourceList, data::getNamedResource, data::getNamedResourceOriginalFilename)
        const auto whole = TKT_FOLDER (RiffsData), bass = TKT_FOLDER (BassData), patterns = TKT_FOLDER (PatternsData), chords = TKT_FOLDER (ChordsData), licks = TKT_FOLDER (LicksData), solos = TKT_FOLDER (SolosData);
        #undef TKT_FOLDER

        std::vector<Entry> list;
        const auto add = [&] (const juce::String& folder, const char* kind, const std::map<juce::String, tkt::Riff>& files, auto&& bassOf)
        {
            for (const auto& [name, riff] : files)
                if (riff.type != "bass") // that is a part of another entry
                    list.push_back ({ folder + name, name.endsWith ("-back") ? "chords" : kind, riff, bassOf (name) });
        };
        const auto in = [] (const std::map<juce::String, tkt::Riff>& files, const juce::String& name) { const auto f = files.find (name); return f != files.end() ? std::optional (f->second) : std::nullopt; };
        add ({}, "", whole, [&] (const juce::String& n) { return in (bass, n); });
        add ("patterns/", "pattern", patterns, [&] (const juce::String& n) { return in (patterns, n.upToFirstOccurrenceOf ("-back", false, false) + "-bass"); });
        add ("chords/", "chords", chords, [&] (const juce::String& n) { return in (chords, n.upToFirstOccurrenceOf ("-", false, false) + "-bass"); });
        add ("licks/", "lick", licks, [] (const juce::String&) { return std::optional<tkt::Riff>(); });
        add ("solos/", "solo", solos, [&] (const juce::String& n) { const auto own = in (chords, n + "-bass"); return own ? own : in (bass, n); });
        return list;
    }();
    return riffs;
}

const tkt::Riff& Riffs::guitar (int i) const
{
    const auto at = static_cast<std::size_t> (i);
    if (six_ == nullptr)
        for (auto* p : processor_.getParameters())
            if (auto* own = dynamic_cast<juce::RangedAudioParameter*> (p); own != nullptr && own->paramID == "guitar_model") six_ = own;
    if (six_ == nullptr || juce::roundToInt (six_->convertFrom0to1 (six_->getValue())) != 1)
        return all()[at].guitar;
    static std::map<std::size_t, tkt::Riff> arranged; // each at the first look. Window thread only
    auto found = arranged.find (at);
    if (found == arranged.end()) found = arranged.emplace (at, tkt::onSixStrings (all()[at].guitar)).first;
    return found->second;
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
