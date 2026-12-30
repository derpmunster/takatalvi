#include "Test.h"
#include <PluginProcessor.h>
#include <RiffFiles.h>
#include <Window.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <tkt/RiffMidi.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

// The Riffs and the Mix view without a screen: hands and keys as JUCE would send them, and what comes out of it.

using juce::KeyPress;
using juce::Point;

namespace {

constexpr bool isInstrument = tkt::Engine::Mode::TKT_ENGINE_MODE == tkt::Engine::Mode::Instrument;
const std::string kind = isInstrument ? "instrument" : "effect";
const KeyPress left { KeyPress::leftKey }, right { KeyPress::rightKey }, up { KeyPress::upKey }, down { KeyPress::downKey }, enter { KeyPress::returnKey }, escape { KeyPress::escapeKey };

/** Into the folder named by TKT_UI_PICTURES, for a person to look at. */
void picture (juce::Component& c, const std::string& name, float scale = 2)
{
    const auto folder = juce::SystemStats::getEnvironmentVariable ("TKT_UI_PICTURES", {});
    if (folder.isEmpty()) return;
    const auto image = c.createComponentSnapshot (c.getLocalBounds(), false, scale, juce::SoftwareImageType());
    const auto file = juce::File (folder).getChildFile (name + ".png");
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat().writeImageToStream (image, out);
}

juce::MouseEvent mouse (juce::Component& c, Point<int> at, Point<int> from, juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier, int clicks = 1)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), mods, juce::MouseInputSource::defaultPressure, 0, 0, 0, 0, &c, &c, now, from.toFloat(), now, clicks, at != from };
}
void click (juce::Component& c, Point<int> at)
{
    CHECK (c.getLocalBounds().contains (at));
    c.mouseDown (mouse (c, at, at));
    c.mouseUp (mouse (c, at, at));
}

/** Sizes a window may have: the first one, the smallest, a wide one, a tall one and the largest. */
const std::vector<std::tuple<int, int, std::string>> kSizes { { ui::Window::width, ui::Window::height, "" }, { 900, 560, "-small" }, { 1900, 760, "-wide" }, { 900, 1300, "-tall" }, { 2950, 1850, "-large" } };

/** A processor with its window, and the time that goes by for both. */
struct Room
{
    explicit Room (ui::Window::View v = ui::Window::View::Mix) : window (p, p.boards(), p.parts())
    {
        window.setSize (ui::Window::width, ui::Window::height);
        window.setVisible (true);
        window.show (v);
        prepare();
    }
    void prepare() { p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256); }

    float run (int blocks, std::initializer_list<juce::MidiMessage> messages = {})
    {
        float loudest = 0;
        for (const auto& m : messages) midi.addEvent (m, 0);
        for (int i = 0; i < blocks; ++i)
        {
            audio.clear();
            p.processBlock (audio, midi);
            midi.clear();
            loudest = juce::jmax (loudest, audio.getMagnitude (0, 256));
        }
        return loudest;
    }
    /** Until it is true, or for two seconds at most. JUCE's own clock may lie behind while no messages are read. */
    bool wait (const std::function<bool()>& until)
    {
        for (int i = 0; i < 100 && ! until(); ++i)
        {
            juce::Thread::sleep (20);
            juce::Timer::callPendingTimersSynchronously();
            messages();
        }
        return until();
    }
    /** What changed is told to whoever listens. */
    void messages()
    {
        for (juce::ChangeBroadcaster* b : std::initializer_list<juce::ChangeBroadcaster*> { &p.riffs(), &p.ownCabinet(), &p.controllers() }) b->dispatchPendingMessages();
    }
    juce::RangedAudioParameter& parameter (juce::StringRef id) { return *ui::findParameter (p, id); }
    float value (juce::StringRef id) { return parameter (id).convertFrom0to1 (parameter (id).getValue()); }
    void set (juce::StringRef id, float v) { parameter (id).setValueNotifyingHost (parameter (id).convertTo0to1 (v)); }

    /** Two notes with a bass under them, or a tone for the effect, from the very beginning. */
    std::vector<float> sound()
    {
        prepare();
        std::vector<float> all;
        for (int i = 0; i < 60; ++i)
        {
            audio.clear();
            midi.clear();
            for (int c = 0; ! isInstrument && c < 2; ++c)
                for (int k = 0; k < 256; ++k) audio.setSample (c, k, 0.1f * std::sin (0.02f * static_cast<float> (i * 256 + k)));
            if (i % 30 == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 25 + i / 10, 0.8f), 0);
            if (i % 30 == 20) midi.addEvent (juce::MidiMessage::noteOff (1, 25 + i / 30 * 3), 0);
            p.processBlock (audio, midi);
            all.insert (all.end(), audio.getReadPointer (0), audio.getReadPointer (0) + 256);
        }
        midi.clear();
        return all;
    }

    const juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor p;
    ui::Window window;
    juce::AudioBuffer<float> audio { 2, 256 };
    juce::MidiBuffer midi;
};

/** A file in a folder of its own, which is gone at the end. */
struct Scratch
{
    Scratch() { folder.createDirectory(); }
    ~Scratch() { folder.deleteRecursively(); }
    juce::File file (const juce::String& name) const { return folder.getChildFile (name); }
    juce::File wav (const juce::String& name, float level = 0.5f) const
    {
        juce::AudioBuffer<float> knock (1, 2400);
        for (int i = 0; i < 2400; ++i) knock.setSample (0, i, level * std::exp (static_cast<float> (-i) / 200.0f) * std::cos (static_cast<float> (i) * 0.15f));
        std::unique_ptr<juce::OutputStream> out (std::make_unique<juce::FileOutputStream> (file (name)));
        const auto writer = juce::WavAudioFormat().createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (1).withBitsPerSample (24));
        writer->writeFromAudioSampleBuffer (knock, 0, 2400);
        return file (name);
    }
    const juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("tkt-view-tests", {});
};

struct MenuLine { juce::String text; bool enabled, ticked; std::function<void()> action; };
std::vector<MenuLine> linesOf (const juce::PopupMenu& menu)
{
    std::vector<MenuLine> lines;
    for (juce::PopupMenu::MenuItemIterator i (menu); i.next();)
        if (const auto& item = i.getItem(); ! item.isSeparator) lines.push_back ({ item.text, item.isEnabled, item.isTicked, item.action });
    return lines;
}
std::string wordsOf (const std::vector<MenuLine>& lines)
{
    std::string s;
    for (const auto& l : lines) s += (s.empty() ? "" : " | ") + l.text.toStdString();
    return s;
}
void choose (const std::vector<MenuLine>& lines, const juce::String& text)
{
    const auto line = std::find_if (lines.begin(), lines.end(), [&] (const auto& l) { return l.text == text; });
    CHECK (line != lines.end() && line->enabled && line->action != nullptr);
    if (line != lines.end() && line->action != nullptr) line->action();
}
template <typename Control> std::vector<MenuLine> menuOf (Control& c, const juce::HostProvidedContextMenu* host = nullptr) { return linesOf (ui::parameterMenu (c, c.parameter(), [&c] { c.reset(); }, host)); }

/** What overlaps, sticks out, or has less room than its words. */
int faultsOf (ui::MixView& mix)
{
    int faults = 0;
    for (int i = 0; i < mix.numGroups(); ++i)
    {
        const auto area = mix.groupBounds (i);
        faults += ! mix.getLocalBounds().contains (area) || area.getWidth() < 60;
        for (int k = 0; k < i; ++k) faults += area.intersects (mix.groupBounds (k));
    }
    for (auto* c : mix.getChildren())
    {
        const auto b = c->getBounds();
        int in = 0;
        for (int i = 0; i < mix.numGroups(); ++i) in += mix.groupBounds (i).withTrimmedTop (30).reduced (4).contains (b);
        faults += in != 1 || b.getWidth() < 24 || b.getHeight() < 24;
        for (auto* other : mix.getChildren()) faults += c != other && b.intersects (other->getBounds());
        if (auto* k = dynamic_cast<ui::Knob*> (c)) faults += k->getWidth() < k->idealWidth() || k->getHeight() < 60;
        if (auto* choice = dynamic_cast<ui::Choice*> (c)) faults += choice->place (choice->names().size() - 1).getRight() > choice->getWidth();
        for (auto* button : c->getChildren())
            if (auto* t = dynamic_cast<ui::TextButton*> (button)) faults += t->getWidth() < t->idealWidth() || ! c->getLocalBounds().contains (t->getBounds());
    }
    return faults;
}

} // namespace

//============================================================================== the Mix view
TEST ("views", "the Mix view has every choice and knob that is on no pedal, in the order of the signal")
{
    Room r;
    auto& mix = r.window.mix();
    std::string groups;
    for (int i = 0; i < mix.numGroups(); ++i) groups += (i ? ", " : "") + mix.groupName (i).toStdString();
    CHECK (groups == (isInstrument ? "Playing, Strings, Machine, Gate, Amp, Cabinet, Guitars, Bass, Master, Controllers" : "Input, Gate, Amp, Cabinet"));
    int choices = 0, knobs = 0;
    for (auto* each : r.p.getParameters())
    {
        const auto* p = dynamic_cast<juce::RangedAudioParameter*> (each);
        if (p == nullptr || p->paramID.startsWith ("ped_") || p->paramID == "output_gain") continue; // that one is in the bar
        const auto* knob = mix.knob (p->paramID);
        const auto* choice = mix.choice (p->paramID);
        CHECK ((knob != nullptr) != (choice != nullptr));
        if (choice != nullptr)
        {
            ++choices;
            CHECK (choice->names() == p->getAllValueStrings() && choice->names().size() >= 2 && choice->names().size() <= 4);
        }
        knobs += knob != nullptr;
        const auto& title = knob != nullptr ? knob->getTitle() : choice != nullptr ? choice->getTitle() : juce::String();
        CHECK (title.endsWithIgnoreCase (p->getName (64)) || p->getName (64).startsWithIgnoreCase (title)); // "Bass low part", "Amp Drive"
    }
    std::cout << "    " << choices << " choices and " << knobs << " knobs\n";
    CHECK (choices == (isInstrument ? 9 : 2));
    if (isInstrument)
        for (const auto* id : { "guitar_pickup", "guitar_takes", "strum_mode", "amp_model", "cab_model", "bass_hand", "bass_amp", "bass_lock", "machine_octave" }) CHECK (mix.choice (id) != nullptr);

    for (const auto& [w, h, name] : kSizes)
    {
        r.window.setSize (w, h);
        CHECK (faultsOf (mix) == 0);
        picture (r.window, kind + "-mix" + name, h > 1000 ? 1.0f : 2.0f);
    }
    // Tab goes from group to group as the eye does.
    int before = 0;
    for (auto* c : mix.getChildren()) { CHECK (c->getExplicitFocusOrder() > before); before = c->getExplicitFocusOrder(); }
}

TEST ("views", "a choice: a click, the keys, reset, and what a screen reader hears")
{
    Room r;
    auto& cab = *r.window.mix().choice ("cab_model");
    struct Told final : juce::AudioProcessorListener
    {
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override { ++moves; }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
        void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override { ++begun; }
        void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override { ++ended; }
        int moves = 0, begun = 0, ended = 0;
    } host;
    r.p.addListener (&host);
    CHECK (cab.chosen() == 0);
    for (int i = cab.names().size() - 1; i >= 0; --i)
    {
        click (cab, cab.place (i).getCentre());
        CHECK (cab.chosen() == i && juce::exactlyEqual (r.value ("cab_model"), static_cast<float> (i)));
    }
    CHECK (host.moves == 4 && host.begun == host.ended && host.begun >= 4); // each is one step of undo in the host
    CHECK (cab.keyPressed (right) && cab.chosen() == 1 && cab.keyPressed (up) && cab.chosen() == 2 && cab.keyPressed (left) && cab.chosen() == 1);
    CHECK (cab.keyPressed (KeyPress (KeyPress::endKey)) && cab.chosen() == 3 && cab.keyPressed (right) && cab.chosen() == 3); // it ends there
    CHECK (cab.keyPressed (KeyPress (KeyPress::homeKey)) && cab.chosen() == 0 && cab.keyPressed (down) && cab.chosen() == 0 && ! cab.keyPressed (enter));
    r.set ("cab_model", 2);                       // from the host
    CHECK (cab.chosen() == 2);
    cab.mouseDown (mouse (cab, { cab.getWidth() - 1, 3 }, { cab.getWidth() - 1, 3 }));
    CHECK (cab.chosen() == cab.names().size() - 1);
    cab.reset();
    CHECK (cab.chosen() == 0);
    r.p.removeListener (&host);

    const auto handler = cab.createAccessibilityHandler();
    auto* value = handler->getValueInterface();
    CHECK (value != nullptr && value->getCurrentValueAsString() == "Closed four" && cab.getTitle() == "Cabinet");
    value->setValueAsString ("Open two");
    CHECK (cab.chosen() == 1);
    value->setValue (0);
    CHECK (cab.chosen() == 0 && value->getRange().getMaximumValue() > 2.5);
}

TEST ("views", "a control is dim if it changes nothing now, and only then")
{
    Room r;
    Scratch files;
    auto& mix = r.window.mix();
    int checked = 0, dim = 0;
    const auto check = [&] (const char* when, std::initializer_list<const char*> ids)
    {
        for (const auto* id : ids)
        {
            if (ui::findParameter (r.p, id) == nullptr) continue;
            auto& p = r.parameter (id);
            const float was = p.getValue();
            const auto* knob = mix.knob (id);
            const bool isDim = knob != nullptr ? knob->isDim() : mix.choice (id)->isDim();
            p.setValueNotifyingHost (0);
            const auto one = r.sound();
            p.setValueNotifyingHost (1);
            const auto other = r.sound();
            p.setValueNotifyingHost (was);
            if ((one == other) != isDim) std::cout << "    " << when << ", " << id << (isDim ? " is dim but does something\n" : " does nothing but is not dim\n");
            CHECK ((one == other) == isDim);
            ++checked;
            dim += isDim;
        }
    };
    if (isInstrument) r.set ("bass_lock", 1);
    check ("at first", { "cab_position", "cab_distance", "machine_sine", "machine_saw", "machine_noise", "machine_decay", "machine_tone", "machine_octave", "machine_level" });
    for (float model = 0; model < 4; ++model)
    {
        r.set ("amp_model", model);
        check ("another amp", { "amp_drive", "amp_tight", "amp_low", "amp_mid", "amp_high", "amp_level" });
    }
    if (isInstrument)
    {
        for (float model = 0; model < 2; ++model)
        {
            r.set ("bass_amp", model);
            check ("another bass amp", { "bass_drive", "bass_low", "bass_high", "bass_tone" });
        }
        r.set ("machine_level", 0.6f);
        check ("with the machine", { "machine_sine", "machine_saw", "machine_noise", "machine_decay", "machine_tone", "machine_octave" });
        picture (r.window, "instrument-mix-machine");
        r.set ("machine_level", 0);
    }
    r.set ("cab_model", 3);
    check ("the own cabinet, but there is none", { "cab_position", "cab_distance" });
    CHECK (mix.cabinetText().contains ("closed four"));
    CHECK (mix.loadCabinet (files.wav ("Knock.wav")));
    r.messages();
    check ("the own cabinet", { "cab_position", "cab_distance" });
    r.set ("cab_model", 1);
    check ("loaded, but another is chosen", { "cab_position", "cab_distance" });
    std::cout << "    " << checked << " looked at, " << dim << " of them dim\n";
    CHECK (dim == (isInstrument ? 8 : 2));
}

TEST ("views", "the user's own cabinet: dropped or loaded it is chosen, named and can go, and one line says what is wrong")
{
    Room r;
    Scratch files;
    auto& mix = r.window.mix();
    CHECK (mix.cabinetText() == "Drop a WAV file here to use your own.");
    const auto good = files.wav ("My cabinet.wav").getFullPathName(), silent = files.wav ("Silence.wav", 0).getFullPathName();
    files.file ("Letter.wav").replaceWithText ("dear all");
    CHECK (mix.isInterestedInFileDrag ({ good }) && ! mix.isInterestedInFileDrag ({}));
    mix.fileDragEnter ({ good }, 10, 10);
    picture (r.window, kind + "-mix-drop");
    mix.filesDropped ({ files.file ("Notes.txt").getFullPathName(), good }, 10, 10);
    r.messages();
    CHECK (r.p.ownCabinet().exists() && mix.choice ("cab_model")->chosen() == tkt::kOwnCabinet && mix.cabinetText() == "My cabinet");
    picture (r.window, kind + "-mix-own");
    mix.choice ("cab_model")->set (0);
    CHECK (mix.cabinetText() == "My cabinet is loaded but not chosen.");

    // What is wrong with a file, in one line, and the old one stays.
    for (const auto& bad : { silent, files.file ("Letter.wav").getFullPathName(), files.file ("Nothing.wav").getFullPathName() })
    {
        CHECK (! mix.loadCabinet (juce::File (bad)));
        r.messages();
        std::cout << "    " << mix.cabinetText() << "\n";
        CHECK (mix.cabinetText().endsWithChar ('.') && ! mix.cabinetText().containsChar ('\n') && mix.cabinetText().length() < 70);
        CHECK (r.p.ownCabinet().exists() && r.p.ownCabinet().name() == "My cabinet" && mix.choice ("cab_model")->chosen() == 0);
    }
    picture (r.window, kind + "-mix-wrong");
    CHECK (mix.loadCabinet (juce::File (good)) && mix.cabinetText() == "My cabinet");
    mix.removeCabinet();
    r.messages();
    CHECK (! r.p.ownCabinet().exists() && mix.choice ("cab_model")->chosen() == 0 && mix.cabinetText() == "Drop a WAV file here to use your own.");
}

//============================================================================== controllers
TEST ("views", "every control can learn a controller, shows that it waits, and forgets it again")
{
    Room r;
    auto& ties = r.p.controllers();
    auto& drive = *r.window.mix().knob ("amp_drive");
    auto& model = *r.window.mix().choice ("amp_model");
    if (! isInstrument) // it gets no MIDI
    {
        CHECK (wordsOf (menuOf (drive)) == "Drive | Reset to 6.0");
        CHECK (r.window.mix().controllersText().isEmpty() && ui::learningControl (drive) == nullptr);
        return;
    }
    const auto cc = [] (int number, int v) { return juce::MidiMessage::controllerEvent (1, number, v); };
    r.run (1, { cc (21, 3), cc (22, 3) });
    std::cout << "    " << wordsOf (menuOf (drive)) << "\n    " << wordsOf (menuOf (model)) << "\n";
    CHECK (menuOf (drive).size() == 3 && menuOf (drive)[2].text == "Learn controller" && menuOf (model)[1].text == "Reset to Industrial");

    choose (menuOf (drive), "Learn controller");
    CHECK (ties.learning() == "amp_drive" && ui::learningControl (r.window) == &drive && drive.getNumChildComponents() == 1);
    r.messages();
    picture (r.window, "instrument-mix-waiting");
    CHECK (r.window.mix().controllersText().startsWith ("Drive waits: "));
    CHECK (wordsOf (menuOf (drive)).find ("Stop waiting") != std::string::npos);

    // Another one takes over, and Escape stops it.
    choose (menuOf (model), "Learn controller");
    CHECK (ties.learning() == "amp_model" && ui::learningControl (drive) == &model && drive.getNumChildComponents() == 0);
    CHECK (! model.getChildComponent (0)->keyPressed (enter) && model.getChildComponent (0)->keyPressed (escape));
    CHECK (ties.learning().isEmpty() && ui::learningControl (drive) == nullptr && model.getNumChildComponents() == 0 && ties.ties().empty());

    // A controller moves: it is tied, and the mark is gone.
    choose (menuOf (drive), "Learn controller");
    r.run (1, { cc (21, 90) });
    CHECK (r.wait ([&] { return ties.learning().isEmpty(); }) && ui::learningControl (drive) == nullptr && drive.getNumChildComponents() == 0);
    CHECK (ties.ties() == std::vector { tkt::tieFor (21, "amp_drive") });
    const auto lines = menuOf (drive);
    std::cout << "    " << wordsOf (lines) << "\n    " << r.window.mix().controllersText() << "\n";
    CHECK (lines.size() == 5 && lines[2].text == "CC 21" && ! lines[2].enabled && lines[2].ticked && lines[4].text == "Forget controller");
    r.run (1, { cc (21, 127) });
    r.wait ([&] { return drive.getValue() > 0.999; });
    CHECK (drive.getValue() > 0.999 && r.window.mix().controllersText().startsWith ("CC 21"));
    ties.tie ({ 21, "guitar_level", -24, 0 });
    CHECK (menuOf (*r.window.mix().knob ("guitar_level"))[2].text == "CC 21, -24.0 dB to 0.0 dB");
    choose (menuOf (drive), "Forget controller");
    CHECK (ties.ties().size() == 1 && menuOf (drive).size() == 3);

    // The controls of a pedal, and the level in the bar.
    tkt::BoardOrder order;
    order.pedals[0] = { tkt::PedalType::Pakkanen, 1 };
    order.count = order.beforeAmp = 1;
    r.p.boards().setOrder (tkt::BoardKind::Guitar, order);
    r.p.boards().dispatchPendingMessages();
    r.window.show (ui::Window::View::Pedals);
    for (int i = 0; i < 200; ++i) r.window.pedals().advance (1.0 / 60.0);
    auto& tile = *r.window.pedals().tileOf ({ tkt::PedalType::Pakkanen, 1 });
    auto& knob = *tile.knobs()[1];
    choose (menuOf (knob), "Learn controller");
    CHECK (ui::learningControl (r.window) == &knob && ties.learning() == knob.parameter().paramID);
    picture (r.window, "instrument-pedals-waiting");
    auto& mode = r.parameter ("ped_pakkanen_1_mode");
    CHECK (wordsOf (linesOf (ui::parameterMenu (*tile.modeSwitch(), mode, [] {}))).find ("Learn controller") != std::string::npos);
    CHECK (wordsOf (linesOf (ui::parameterMenu (*tile.lamp(), r.parameter ("ped_pakkanen_1_on"), [] {}))).find ("Learn controller") != std::string::npos);

    // The pedal is taken away while its knob waits: nothing waits any more.
    r.p.boards().setOrder (tkt::BoardKind::Guitar, {});
    r.p.boards().dispatchPendingMessages();
    for (int i = 0; i < 200; ++i) r.window.pedals().advance (1.0 / 60.0);
    CHECK (r.window.pedals().tileOf ({ tkt::PedalType::Pakkanen, 1 }) == nullptr && ties.learning().isEmpty() && ui::learningControl (r.window) == nullptr);

    // The host's own menu, with ours below.
    struct Host final : juce::HostProvidedContextMenu
    {
        juce::PopupMenu getEquivalentPopupMenu() const override { juce::PopupMenu m; m.addItem ("Edit events", [] {}); return m; }
        void showNativeMenu (Point<int>) const override {}
    } host;
    CHECK (wordsOf (menuOf (drive, &host)) == "Edit events | Learn controller");
}

TEST ("views", "a window that closes while a control waits, and menus that outlive it")
{
    if (! isInstrument) return;
    const juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor p;
    std::vector<MenuLine> lines;
    {
        ui::Window window (p, p.boards(), p.parts());
        auto& drive = *window.mix().knob ("amp_drive");
        lines = menuOf (drive);
        choose (lines, "Learn controller");
        CHECK (p.controllers().learning() == "amp_drive");
    }
    CHECK (p.controllers().learning().isEmpty());
    choose (lines, "Learn controller"); // of a control that is gone
    CHECK (p.controllers().learning().isEmpty());
}

TEST ("views", "what the controllers move is saved as a text file and read again, and one line says what is wrong")
{
    Room r;
    Scratch files;
    auto& mix = r.window.mix();
    const auto file = files.file ("My knobs.txt");
    if (! isInstrument) { CHECK (! mix.saveControllers (file) && ! mix.loadControllers (file)); return; }
    auto& ties = r.p.controllers();
    CHECK (mix.controllersText() == "Right-click any control and choose Learn controller.");
    for (int i = 0; i < 12; ++i) ties.tie (tkt::tieFor (20 + i, std::string (tkt::paramTable()[static_cast<std::size_t> (i + 1)].id)));
    r.messages();
    std::cout << "    " << mix.controllersText() << "\n";
    CHECK (mix.controllersText().endsWith (" more"));
    picture (r.window, "instrument-mix-many");
    const auto all = ties.ties();
    CHECK (mix.saveControllers (file) && file.loadFileAsString().contains ("name: My knobs"));
    ties.setText ("cc 1: amp_drive");
    CHECK (mix.loadControllers (file) && ties.ties() == all);
    file.replaceWithText ("format: 1\ncc 21: amp_drive\ncc 300: amp_low\ncc 5: nothing");
    CHECK (! mix.loadControllers (file) && ties.ties() == all);
    r.messages();
    std::cout << "    " << mix.controllersText() << "\n";
    CHECK (mix.controllersText().startsWith ("Line 3") && mix.controllersText().endsWith ("(and 1 more)") && ! mix.controllersText().containsChar ('\n'));
    picture (r.window, "instrument-mix-wrong-text");
    CHECK (! mix.loadControllers (files.file ("nothing.txt")) && mix.controllersText().isNotEmpty());
    CHECK (! mix.saveControllers (files.folder) && mix.controllersText().isNotEmpty());
}
