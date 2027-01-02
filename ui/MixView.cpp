#include "MixView.h"
#include "PresetBar.h"
#include <tkt/Params.h>
#include <algorithm>
#include <cmath>

namespace ui {

namespace {
constexpr int pad = 16, gap = 14, edge = 24, titleHeight = 36, choiceTop = 40, knobHeight = 78, cellWidth = 72, choiceGap = 14, widest = 1500;

/** "Bass drive" is "Drive" in the group "Bass". */
juce::String shortName (const juce::String& name, const juce::String& group)
{
    if (! name.startsWithIgnoreCase (group + " ")) return name;
    const auto rest = name.substring (group.length() + 1);
    return rest.substring (0, 1).toUpperCase() + rest.substring (1);
}
} // namespace

/** Some words and up to two buttons: what has to do with files. */
class MixView::FileBox final : public juce::Component
{
public:
    FileBox (const juce::String& first, const juce::String& second) : first_ (first, TextButton::Kind::Pill), second_ (second, TextButton::Kind::Pill)
    {
        for (auto* b : { &first_, &second_ }) addAndMakeVisible (*b);
        setInterceptsMouseClicks (false, true);
    }
    void say (const juce::String& words, bool loud)
    {
        if (words == words_ && loud == loud_) return;
        words_ = words;
        loud_ = loud;
        setDescription (words);
        if (loud) juce::AccessibilityHandler::postAnnouncement (words, juce::AccessibilityHandler::AnnouncementPriority::high);
        repaint();
    }
    const juce::String& words() const noexcept { return words_; }
    int buttonsWidth() const { return first_.idealWidth() + 8 + second_.idealWidth(); }

    void paint (juce::Graphics& g) override
    {
        g.setColour (loud_ ? colours::frost : colours::dim);
        g.setFont (font (13.0f, loud_));
        const auto area = getLocalBounds().withTrimmedBottom (buttonHeight + 8);
        g.drawFittedText (words_, area, juce::Justification::centredLeft, juce::jmax (1, area.getHeight() / 16), 0.85f);
    }
    void resized() override
    {
        auto row = getLocalBounds().removeFromBottom (buttonHeight);
        first_.setBounds (row.removeFromLeft (first_.idealWidth()));
        row.removeFromLeft (8);
        second_.setBounds (row.removeFromLeft (second_.idealWidth()));
    }

    TextButton& first() noexcept { return first_; }
    TextButton& second() noexcept { return second_; }

private:
    static constexpr int buttonHeight = 28;
    TextButton first_, second_;
    juce::String words_;
    bool loud_ = false;
};

//==============================================================================
MixView::MixView (juce::AudioProcessor& p, const Parts& parts)
    : processor_ (p), cabinet_ (parts.cabinet), controllers_ (parts.controllers != nullptr && parts.controllers->available() ? parts.controllers : nullptr)
{
    setOpaque (true);
    setTitle ("Mix");

    if (cabinet_ != nullptr)
    {
        cabinetBox_ = std::make_unique<FileBox> (text ("Load WAV…"), "Remove");
        cabinetBox_->setTitle ("Own cabinet");
        cabinetBox_->first().onClick = [this] { chooseFile (false, "A recording of a cabinet", "*.wav;*.WAV", [this] (const juce::File& f) { loadCabinet (f); }); };
        cabinetBox_->second().onClick = [this] { removeCabinet(); };
        cabinetBox_->second().setTitle ("Remove own cabinet");
        cabinet_->addChangeListener (this);
    }
    if (controllers_ != nullptr)
    {
        controllersBox_ = std::make_unique<FileBox> (text ("Load…"), text ("Save…"));
        controllersBox_->setTitle ("Controllers");
        controllersBox_->first().setTitle ("Load controllers");
        controllersBox_->first().onClick = [this] { chooseFile (false, "What a controller moves", "*.txt", [this] (const juce::File& f) { loadControllers (f); }); };
        controllersBox_->second().setTitle ("Save controllers");
        controllersBox_->second().onClick = [this] { chooseFile (true, "What the controllers move", "*.txt", [this] (const juce::File& f) { saveControllers (f); }); };
        controllers_->addChangeListener (this);
    }

    if (findParameter (p, "guitar_level") != nullptr) // the instrument
    {
        add (0, "Playing", { "keys_play", "strum_mode", "palm_depth", "pick_position", "guitar_touch" });
        add (0, "Strings", { "guitar_model", "guitar_pickup", "guitar_takes", "guitar_kill" });
        add (0, "Machine", { "machine_octave", "machine_level", "machine_sine", "machine_saw", "machine_noise", "machine_decay", "machine_tone" });
        add (1, "Gate", { "gate_threshold", "gate_release" });
        add (1, "Amp", { "amp_model", "amp_drive", "amp_tight", "amp_low", "amp_mid", "amp_high", "amp_level" });
        add (1, "Cabinet", { "cab_model", "cab_position", "cab_distance" }, cabinetBox_.get());
        add (2, "Guitars", { "guitar_level", "guitar_width" });
        add (2, "Bass", { "bass_lock", "bass_hand", "bass_amp", "bass_drive", "bass_low", "bass_high", "bass_tone", "bass_level" });
        add (2, "Master", { "master_amount" });
        add (2, "Controllers", {}, controllersBox_.get());
    }
    else
    {
        int row = 0;
        if (parts.presets != nullptr)
        {
            presets_ = parts.presets;
            presets_->addChangeListener (this);
            add (row++, "Macros", { "macro_1", "macro_2", "macro_3", "macro_4", "macro_5", "macro_6", "macro_7", "macro_8" });
            changeMacros();
        }
        add (row, "Input", { "input_gain" });
        add (row, "Gate", { "gate_threshold", "gate_release" });
        add (row, "Amp", { "amp_model", "amp_drive", "amp_tight", "amp_low", "amp_mid", "amp_high", "amp_level" });
        add (row + 1, "Cabinet", { "cab_model", "cab_position", "cab_distance" }, cabinetBox_.get());
    }

    for (const auto* id : { "cab_model", "machine_level" })
        if (auto* parameter = findParameter (p, id))
            watches_.push_back (std::make_unique<juce::ParameterAttachment> (*parameter, [this] (float) { refresh(); }));
    refresh();
}

MixView::~MixView()
{
    if (cabinet_ != nullptr) cabinet_->removeChangeListener (this);
    if (controllers_ != nullptr) controllers_->removeChangeListener (this);
    if (presets_ != nullptr) presets_->removeChangeListener (this);
}

/** The preset's own names. */
void MixView::changeMacros()
{
    nameMacros (*presets_, [this] (int i) { return knob ("macro_" + juce::String (i + 1)); });
    if (! getLocalBounds().isEmpty()) resized();
}

void MixView::add (int row, const juce::String& name, std::initializer_list<const char*> ids, FileBox* box)
{
    Group group;
    group.name = name;
    group.row = row;
    group.box = box;
    int order = 100 * static_cast<int> (groups_.size()) + 1; // Tab goes through one group after the other
    const auto show = [&] (juce::Component& c)
    {
        addAndMakeVisible (c);
        c.setExplicitFocusOrder (order++);
    };
    for (const auto* id : ids)
    {
        auto* parameter = findParameter (processor_, id);
        if (parameter == nullptr) continue;
        const auto full = parameter->getName (64), brief = shortName (full, name), spoken = brief == name ? name : name + " " + brief;
        if (dynamic_cast<juce::AudioParameterChoice*> (parameter) != nullptr)
        {
            const auto* info = tkt::findParam (id);
            group.choices.push_back (std::make_unique<Choice> (*parameter, brief == name ? juce::String() : brief, spoken, info != nullptr ? info->steps : parameter->getAllValueStrings().size()));
            show (*group.choices.back());
        }
        else
        {
            const auto unit = parameter->getLabel();
            group.knobs.push_back (std::make_unique<Knob> (*parameter, unit.isEmpty() ? brief : brief + ", " + unit, spoken, 13.0f));
            show (*group.knobs.back());
        }
    }
    if (box != nullptr) show (*box);
    if (! group.knobs.empty() || ! group.choices.empty() || box != nullptr)
        groups_.push_back (std::move (group));
}

//============================================================================== where things are
int MixView::Group::cell() const
{
    int w = cellWidth;
    for (const auto& k : knobs) w = juce::jmax (w, k->idealWidth());
    return w;
}

int MixView::Group::idealWidth() const
{
    int beside = 0, below = 0, caption = 0;
    for (const auto& c : choices) caption = juce::jmax (caption, c->captionWidth());
    for (const auto& c : choices)
    {
        beside += c->idealWidth (c->captionWidth()) + choiceGap;
        below = juce::jmax (below, c->idealWidth (caption));
    }
    int bottom = static_cast<int> (knobs.size()) * cell();
    if (box != nullptr) bottom += juce::jmax (knobs.empty() ? 190 : 0, box->buttonsWidth()) + (knobs.empty() ? 0 : 10);
    return 2 * pad + juce::jmax (bottom, knobs.empty() ? below : beside - choiceGap);
}

void MixView::layOut (Group& g, juce::Rectangle<int> area)
{
    g.area = area;
    auto inside = area.reduced (pad, 0).withTrimmedBottom (pad - 2);
    if (g.knobs.empty() && g.box != nullptr)
    {
        g.box->setBounds (inside.withTrimmedTop (titleHeight));
        return;
    }
    if (g.knobs.empty()) // choices below each other, their names in one column
    {
        int caption = 0;
        for (const auto& c : g.choices) caption = juce::jmax (caption, c->captionWidth());
        const int n = static_cast<int> (g.choices.size()), room = inside.withTrimmedTop (choiceTop).getHeight(), step = juce::jmin (52, room / n);
        for (int i = 0; i < n; ++i)
        {
            auto& c = *g.choices[static_cast<std::size_t> (i)];
            c.setCaptionWidth (caption);
            c.setBounds (inside.getX(), area.getY() + choiceTop + i * step, c.idealWidth (caption), Choice::height);
        }
        return;
    }
    int x = inside.getX();
    for (const auto& c : g.choices)
    {
        const int w = c->idealWidth (c->captionWidth());
        c->setBounds (x, area.getY() + choiceTop, w, Choice::height);
        x += w + choiceGap;
    }
    auto row = inside.withTrimmedTop (choiceTop + Choice::height);
    row = row.withSizeKeepingCentre (row.getWidth(), juce::jmin (knobHeight, row.getHeight()));
    if (g.box != nullptr)
        g.box->setBounds (row.removeFromRight (juce::jmax (g.box->buttonsWidth(), juce::jmin (300, row.getWidth() - static_cast<int> (g.knobs.size()) * (g.cell() + 6) - 10))));
    const int n = static_cast<int> (g.knobs.size()), cell = juce::jmin (112, (row.getWidth() - (g.box != nullptr ? 10 : 0)) / n);
    for (int i = 0; i < n; ++i)
        g.knobs[static_cast<std::size_t> (i)]->setBounds (row.getX() + i * cell, row.getY(), cell, row.getHeight());
}

void MixView::resized()
{
    if (groups_.empty()) return;
    const int rows = groups_.back().row + 1;
    auto space = getLocalBounds().reduced (edge, 20);
    space = space.withSizeKeepingCentre (juce::jmin (widest, space.getWidth()), space.getHeight());
    const int height = juce::jmin (210, (space.getHeight() - (rows - 1) * gap) / 3);
    for (int row = 0; row < rows; ++row)
    {
        std::vector<Group*> here;
        int wanted = 0;
        for (auto& g : groups_)
            if (g.row == row) { here.push_back (&g); wanted += g.idealWidth(); }
        const int n = static_cast<int> (here.size()), spare = space.getWidth() - (n - 1) * gap - wanted;
        const bool full = 2 * wanted > space.getWidth();
        int x = space.getX(), left = spare;
        for (int i = 0; i < n; ++i) // what is left over goes to all, the wide ones most, but a single one does not become huge
        {
            const int own = here[static_cast<std::size_t> (i)]->idealWidth();
            const int more = ! full ? juce::jmin (left, own / 2) : i == n - 1 ? left : spare * own / juce::jmax (1, wanted);
            layOut (*here[static_cast<std::size_t> (i)], { x, space.getY() + row * (height + gap), own + more, height });
            x += own + more + gap;
            left -= more;
        }
    }
}

//============================================================================== files
void MixView::chooseFile (bool save, const juce::String& title, const juce::String& pattern, std::function<void (const juce::File&)> then)
{
    using Flags = juce::FileBrowserComponent;
    chooser_ = std::make_unique<juce::FileChooser> (title, save ? juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Controllers.txt") : juce::File(), pattern);
    chooser_->launchAsync (save ? Flags::saveMode | Flags::canSelectFiles | Flags::warnAboutOverwriting : Flags::openMode | Flags::canSelectFiles,
                           [then = std::move (then)] (const juce::FileChooser& c) { if (const auto f = c.getResult(); f != juce::File()) then (f); });
}

void MixView::filesDropped (const juce::StringArray& files, int, int)
{
    setTarget (false);
    auto chosen = files[0];
    for (const auto& f : files) if (f.endsWithIgnoreCase (".wav")) { chosen = f; break; }
    loadCabinet (juce::File (chosen));
}

bool MixView::loadCabinet (const juce::File& file)
{
    if (cabinet_ == nullptr) return false;
    cabinetTrouble_ = cabinet_->load (file);
    if (cabinetTrouble_.isEmpty())
        if (auto* c = choice ("cab_model")) c->set (tkt::kOwnCabinet);
    refresh();
    return cabinetTrouble_.isEmpty();
}

void MixView::removeCabinet()
{
    if (cabinet_ == nullptr) return;
    cabinetTrouble_ = {};
    cabinet_->clear();
    if (auto* c = choice ("cab_model"); c != nullptr && c->chosen() == tkt::kOwnCabinet) c->reset(); // what is heard now
    refresh();
}

bool MixView::loadControllers (const juce::File& file)
{
    if (controllers_ == nullptr) return false;
    if (! file.existsAsFile() || file.getSize() > 1 << 20)
        controllersTrouble_ = "This file cannot be read.";
    else
    {
        const auto wrong = juce::StringArray::fromLines (controllers_->setText (file.loadFileAsString()).trim());
        controllersTrouble_ = wrong[0] + (wrong.size() > 1 ? " (and " + juce::String (wrong.size() - 1) + " more)" : juce::String());
    }
    refresh();
    return controllersTrouble_.isEmpty();
}

bool MixView::saveControllers (const juce::File& file)
{
    if (controllers_ == nullptr) return false;
    controllersTrouble_ = file.replaceWithText (controllers_->text (file.getFileNameWithoutExtension())) ? "" : "The file cannot be written there.";
    refresh();
    return controllersTrouble_.isEmpty();
}

//============================================================================== words
juce::String MixView::cabinetText() const { return cabinetBox_ != nullptr ? cabinetBox_->words() : juce::String(); }
juce::String MixView::controllersText() const { return controllersBox_ != nullptr ? controllersBox_->words() : juce::String(); }

juce::String MixView::waitingFor() const
{
    const auto id = controllers_->learning();
    const auto* p = id.isEmpty() ? nullptr : findParameter (processor_, id);
    return p != nullptr ? p->getName (64) + " waits: move a controller, or press Escape." : juce::String();
}

void MixView::refresh()
{
    // From the parameters, because their controls may hear of a change only after this.
    const auto now = [this] (juce::StringRef id) { const auto* p = findParameter (processor_, id); return p != nullptr ? p->convertFrom0to1 (p->getValue()) : 0.0f; };
    const bool chosen = juce::roundToInt (now ("cab_model")) == tkt::kOwnCabinet, own = cabinet_ != nullptr && cabinet_->exists();
    for (const auto* id : { "cab_position", "cab_distance" }) // a recording has its microphone in it
        if (auto* k = knob (id)) k->setDim (chosen && own);
    const bool still = now ("machine_level") <= 0;
    for (const auto* id : { "machine_sine", "machine_saw", "machine_noise", "machine_decay", "machine_tone" })
        if (auto* k = knob (id)) k->setDim (still);
    if (auto* c = choice ("machine_octave")) c->setDim (still);

    if (cabinetBox_ != nullptr)
    {
        cabinetBox_->second().setEnabled (own);
        const auto words = own ? (chosen ? cabinet_->name() : cabinet_->name() + " is loaded but not chosen.")
                               : juce::String (chosen ? "None is loaded yet, so the closed four plays." : "Drop a WAV file here to use your own.");
        cabinetBox_->say (cabinetTrouble_.isNotEmpty() ? cabinetTrouble_ : words, cabinetTrouble_.isNotEmpty() || (own && chosen));
    }
    if (controllersBox_ != nullptr)
    {
        const auto ties = controllers_->ties();
        juce::StringArray list;
        for (const auto& t : ties)
            if (const auto* p = findParameter (processor_, juce::String (t.parameter)))
                list.add ("CC " + juce::String (t.controller) + " " + p->getName (64));
        constexpr int most = 8;
        const int more = list.size() - most;
        if (more > 0) list.removeRange (most, more);
        auto words = waitingFor();
        if (words.isEmpty()) words = list.isEmpty() ? juce::String ("Right-click any control and choose Learn controller.") : list.joinIntoString (", ") + (more > 0 ? " and " + juce::String (more) + " more" : juce::String());
        if (controllers_->learning().isNotEmpty()) controllersTrouble_ = {};
        controllersBox_->second().setEnabled (! ties.empty());
        controllersBox_->say (controllersTrouble_.isNotEmpty() ? controllersTrouble_ : words, controllersTrouble_.isNotEmpty());
    }
}

Knob* MixView::knob (juce::StringRef id) const
{
    for (const auto& g : groups_)
        for (const auto& k : g.knobs) if (k->parameter().paramID == id) return k.get();
    return nullptr;
}

Choice* MixView::choice (juce::StringRef id) const
{
    for (const auto& g : groups_)
        for (const auto& c : g.choices) if (c->parameter().paramID == id) return c.get();
    return nullptr;
}

//============================================================================== the picture
void MixView::setTarget (bool on)
{
    if (std::exchange (target_, on) == on) return;
    for (const auto& g : groups_) if (g.box != nullptr && g.box == cabinetBox_.get()) repaint (g.area.expanded (2));
}

void MixView::paint (juce::Graphics& g)
{
    g.fillAll (colours::night);
    for (const auto& group : groups_)
    {
        const auto r = group.area.toFloat();
        const bool lit = target_ && group.box != nullptr && group.box == cabinetBox_.get();
        g.setColour (colours::dusk);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (lit ? colours::accent : colours::line);
        g.drawRoundedRectangle (r.reduced (lit ? 1.0f : 0.5f), 8.0f, lit ? 2.0f : 1.0f);
        write (g, lit ? "Let go to load it" : group.name, r.withHeight (static_cast<float> (titleHeight)).reduced (static_cast<float> (pad), 0.0f), font (14.0f, true), lit ? colours::frost : colours::soft);
    }
}

} // namespace ui
