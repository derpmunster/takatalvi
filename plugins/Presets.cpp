#include "Presets.h"
#include <EffectPresetData.h>
#include <InstrumentPresetData.h>
#include <tkt/BoardText.h>
#include <tkt/PedalParams.h>
#include <algorithm>
#include <utility>

using tkt::BoardKind;

static juce::String text (const std::string& s) { return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size())); }
static constexpr const char* ending = ".preset";

/** The player's own, whatever the sound. */
static bool staysAsItIs (tkt::ParamId p) noexcept { return p == tkt::ParamId::InputGain || p == tkt::ParamId::StrumMode || p == tkt::ParamId::GuitarKill; }

static int placeOfGroup (const juce::String& group)
{
    static const juce::StringArray order { "rhythm", "lead", "clean", "bass", "industrial", "wall", "effect", "own" };
    const int i = order.indexOf (group);
    return i < 0 ? order.size() : i;
}

//============================================================================== where they come from
const std::vector<Presets::Own>& Presets::factory (bool instrument)
{
    const auto read = [] (int count, const char* const* names, auto&& get, auto&& file)
    {
        std::vector<Own> list;
        for (int i = 0; i < count; ++i)
        {
            int size = 0;
            const char* data = get (names[i], size);
            std::vector<tkt::TextError> errors;
            auto p = tkt::parsePreset ({ data, static_cast<std::size_t> (size) }, errors);
            jassert (p.has_value()); // the tests see to it that all of them can be read
            if (p) list.push_back ({ { text (p->name), text (p->group), text (p->use), false }, juce::String (file (names[i])).upToLastOccurrenceOf (".", false, false), std::move (*p) });
        }
        std::stable_sort (list.begin(), list.end(), [] (const Own& a, const Own& b)
        {
            const auto key = [] (const Own& o) { return std::pair (placeOfGroup (o.shown.group), o.id != "ensilumi"); };
            return key (a) != key (b) ? key (a) < key (b) : a.shown.name.compareNatural (b.shown.name) < 0;
        });
        return list;
    };
    if (instrument)
    {
        static const auto all = read (InstrumentPresetData::namedResourceListSize, InstrumentPresetData::namedResourceList, InstrumentPresetData::getNamedResource, InstrumentPresetData::getNamedResourceOriginalFilename);
        return all;
    }
    static const auto all = read (EffectPresetData::namedResourceListSize, EffectPresetData::namedResourceList, EffectPresetData::getNamedResource, EffectPresetData::getNamedResourceOriginalFilename);
    return all;
}

Presets::Presets (juce::AudioProcessor& p, juce::AudioProcessorValueTreeState& s, Boards& b, bool isInstrument)
    : processor_ (p), parameters_ (s), boards_ (b), isInstrument_ (isInstrument),
      folder_ (juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (p.getName()).getChildFile ("Presets")),
      entries_ (factory (isInstrument)),
      params_ (static_cast<std::size_t> (tkt::kNumParams)), pedals_ (tkt::pedalParams().size())
{
    for (int i = 0; i < tkt::kNumMacros; ++i)
    {
        const auto id = tkt::paramInfo (tkt::macroParam (i)).id;
        places_[static_cast<std::size_t> (i)] = parameters_.getRawParameterValue (juce::String (id.data(), id.size()));
    }
    begin();
}

/** Reads the user's folder again. Not in the constructor, because hosts make plugins only to look at them. */
void Presets::refresh()
{
    auto list = factory (isInstrument_);
    auto files = folder_.findChildFiles (juce::File::findFiles, false, juce::String ("*") + ending);
    files.sort();
    for (const auto& f : files)
    {
        if (f.getSize() > 1 << 20) continue;
        std::vector<tkt::TextError> errors;
        if (auto p = tkt::parsePreset (f.loadFileAsString().toStdString(), errors))
            list.push_back ({ { f.getFileNameWithoutExtension(), "own", text (p->use), true }, "own:" + f.getFileNameWithoutExtension(), std::move (*p) });
    }
    const auto same = [] (const Own& a, const Own& b) { return a.id == b.id && a.shown.use == b.shown.use; };
    const bool isNew = ! std::equal (list.begin(), list.end(), entries_.begin(), entries_.end(), same);
    entries_ = std::move (list);
    if (isNew) sendChangeMessage();
}

bool Presets::exists (const juce::String& name) const
{
    return folder_.getChildFile (juce::File::createLegalFileName (name.trim()) + ending).existsAsFile();
}

juce::String Presets::save (const juce::String& name, const juce::String& use)
{
    const auto legal = juce::File::createLegalFileName (name.trim());
    if (legal.isEmpty() || legal.startsWithChar ('.'))
        return "Give it a name.";
    auto p = now();
    p.name = legal.toStdString();
    p.group = "own";
    p.use = use.trim().toStdString();
    if (! folder_.createDirectory() || ! folder_.getChildFile (legal + ending).replaceWithText (text (tkt::writePreset (p)), false, false, "\n"))
        return "It cannot be written to " + folder_.getFullPathName() + ".";
    this->use (p.macros, "own:" + legal, legal);
    refresh();
    changed();
    return {};
}

//============================================================================== choosing
int Presets::chosen() const
{
    const std::scoped_lock l (lock_);
    for (std::size_t i = 0; i < entries_.size(); ++i)
        if (entries_[i].id == id_) return static_cast<int> (i);
    return -1;
}
juce::String Presets::chosenName() const { const std::scoped_lock l (lock_); return name_; }
tkt::Macros Presets::macros() const { const std::scoped_lock l (lock_); return macros_; }

tkt::Preset Presets::now() const
{
    tkt::Preset p;
    for (const auto& info : tkt::paramTable())
        if (const auto* parameter = find (info.id)) p.values[static_cast<std::size_t> (info.param)] = tkt::settled (info, parameter->convertFrom0to1 (parameter->getValue())); // no spare place
    const auto& pedals = tkt::pedalParams();
    for (std::size_t i = 0; i < pedals.size(); ++i)
        if (const auto* parameter = find (pedals[i].id)) p.pedals[i] = parameter->convertFrom0to1 (parameter->getValue());
    p.board = boards_.order (BoardKind::Guitar);
    p.bassBoard = boards_.order (BoardKind::Bass);
    p.macros = macros();
    return p;
}

void Presets::apply (const tkt::Preset& p)
{
    const auto set = [this] (std::string_view id, float value)
    {
        auto* parameter = find (id);
        if (parameter == nullptr) return;
        const float to = parameter->convertTo0to1 (value);
        if (juce::exactlyEqual (parameter->getValue(), to)) return;
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (to);
        parameter->endChangeGesture();
    };
    for (const auto& info : tkt::paramTable())
        if (! staysAsItIs (info.param)) set (info.id, p.values[static_cast<std::size_t> (info.param)]);
    const auto& pedals = tkt::pedalParams();
    for (std::size_t i = 0; i < pedals.size(); ++i) set (pedals[i].id, p.pedals[i]);
    boards_.setOrders (p.board, p.bassBoard);
}

bool Presets::choose (int i)
{
    if (i < 0 || i >= count())
        return false;
    State old { now(), {}, {} };
    {
        const std::scoped_lock l (lock_);
        old.id = id_;
        old.name = name_;
    }
    before_ = std::move (old);
    const auto wanted = entries_[static_cast<std::size_t> (i)]; // a copy: whoever hears of the change may read the folder again
    use (wanted.preset.macros, wanted.id, wanted.shown.name);
    apply (wanted.preset);
    changed();
    return true;
}

void Presets::goBack()
{
    if (! before_)
        return;
    State old { now(), {}, {} };
    {
        const std::scoped_lock l (lock_);
        old.id = id_;
        old.name = name_;
    }
    const auto wanted = std::exchange (*before_, std::move (old)); // and once more is forward again
    use (wanted.preset.macros, wanted.id, wanted.name);
    apply (wanted.preset);
    changed();
}

void Presets::use (const tkt::Macros& m, const juce::String& id, const juce::String& name)
{
    const std::scoped_lock l (lock_);
    macros_ = m;
    id_ = id;
    name_ = name;
    tables_.give ({ tkt::MacroTable (m) });
}

void Presets::changed()
{
    sendChangeMessage();
    tellHost (processor_);
}

//============================================================================== the project
void Presets::begin()
{
    const auto& first = factory (isInstrument_).front();
    use (first.preset.macros, first.id, first.shown.name);
    for (int i = 0; i < tkt::kNumMacros; ++i)
        if (auto* p = find (tkt::paramInfo (tkt::macroParam (i)).id))
            p->setValueNotifyingHost (first.preset.macros[static_cast<std::size_t> (i)].rest);
}

void Presets::save (juce::ValueTree& state) const
{
    const std::scoped_lock l (lock_);
    juce::StringArray lines;
    for (std::size_t i = 0; i < macros_.size(); ++i)
        if (! macros_[i].name.empty()) lines.add ("macro " + juce::String (i + 1) + ": " + text (tkt::macroText (macros_[i])));
    state.setProperty ("macros", lines.joinIntoString ("\n"), nullptr);
    state.setProperty ("preset", id_, nullptr);
    state.setProperty ("preset_name", name_, nullptr);
}

void Presets::load (const juce::ValueTree& state)
{
    if (! state.hasProperty ("macros"))
    {
        begin();
        sendChangeMessage();
        return;
    }
    tkt::Macros m;
    for (const auto& line : juce::StringArray::fromLines (state.getProperty ("macros").toString()))
    {
        std::string why;
        if (const auto number = tkt::macroNumber (line.upToFirstOccurrenceOf (":", false, false).toStdString()))
            m[static_cast<std::size_t> (*number)] = tkt::parseMacro (line.fromFirstOccurrenceOf (":", false, false).toStdString(), why).value_or (tkt::Macro {});
    }
    use (m, state.getProperty ("preset").toString(), state.getProperty ("preset_name").toString());
    sendChangeMessage();
}

//============================================================================== the audio thread
void Presets::follow() noexcept
{
    tkt::MacroTable::Places now;
    for (std::size_t i = 0; i < now.size(); ++i) now[i] = places_[i]->load (std::memory_order_relaxed);
    auto* next = tables_.take();
    if (next == nullptr && now == last_)
        return;
    if (next != nullptr) tkt::Handover<Table>::finish (std::exchange (table_, next));
    last_ = now;
    if (table_ != nullptr) table_->adds.add (now, params_.data(), pedals_.data());
}
