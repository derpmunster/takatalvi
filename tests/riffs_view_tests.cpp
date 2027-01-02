#include "Test.h"
#include <PluginProcessor.h>
#include <RiffFiles.h>
#include <Window.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <tkt/Hand.h>
#include <tkt/RiffMidi.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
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
        for (juce::ChangeBroadcaster* b : std::initializer_list<juce::ChangeBroadcaster*> { &p.riffs(), &p.ownCabinet(), &p.controllers(), &p.presets() }) b->dispatchPendingMessages();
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
    const juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tkt-view-tests-" + juce::Uuid().toString());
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
    CHECK (groups == (isInstrument ? "Playing, Strings, Machine, Gate, Amp, Cabinet, Guitars, Bass, Master, Controllers" : "Macros, Input, Gate, Amp, Cabinet"));
    int choices = 0, knobs = 0;
    for (auto* each : r.p.getParameters())
    {
        const auto* p = dynamic_cast<juce::RangedAudioParameter*> (each);
        if (p == nullptr || p->paramID.startsWith ("ped_") || p->paramID == "output_gain") continue; // that one is in the bar
        const auto* knob = mix.knob (p->paramID);
        const auto* choice = mix.choice (p->paramID);
        if (p->paramID.startsWith ("macro_")) // the instrument has them on the Play view, and the preset names them
        {
            CHECK ((knob != nullptr) != isInstrument && choice == nullptr);
            continue;
        }
        CHECK ((knob != nullptr) != (choice != nullptr));
        if (choice != nullptr)
        {
            ++choices;
            auto offered = p->getAllValueStrings(); // without the spare places
            offered.removeRange (tkt::findParam (p->paramID.toStdString())->steps, offered.size());
            CHECK (choice->names() == offered && choice->names().size() >= 2 && choice->names().size() <= tkt::kMaxChoices);
        }
        knobs += knob != nullptr;
        const auto& title = knob != nullptr ? knob->getTitle() : choice != nullptr ? choice->getTitle() : juce::String();
        CHECK (title.endsWithIgnoreCase (p->getName (64)) || p->getName (64).startsWithIgnoreCase (title)); // "Bass low part", "Amp Drive"
    }
    std::cout << "    " << choices << " choices and " << knobs << " knobs\n";
    CHECK (choices == (isInstrument ? 12 : 2));
    if (isInstrument)
        for (const auto* id : { "keys_play", "guitar_pickup", "guitar_takes", "guitar_kill", "guitar_model", "strum_mode", "amp_model", "cab_model", "bass_hand", "bass_amp", "bass_lock", "machine_octave" }) CHECK (mix.choice (id) != nullptr);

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
    CHECK (host.moves == 6 && host.begun == host.ended && host.begun >= 6); // each is one step of undo in the host
    CHECK (cab.keyPressed (right) && cab.chosen() == 1 && cab.keyPressed (up) && cab.chosen() == 2 && cab.keyPressed (left) && cab.chosen() == 1);
    CHECK (cab.keyPressed (KeyPress (KeyPress::endKey)) && cab.chosen() == tkt::kOwnCabinet && cab.keyPressed (right) && cab.chosen() == tkt::kOwnCabinet); // it ends there
    CHECK (cab.keyPressed (KeyPress (KeyPress::homeKey)) && cab.chosen() == 0 && cab.keyPressed (down) && cab.chosen() == 0 && ! cab.keyPressed (enter));
    r.set ("cab_model", 2);                       // from the host
    CHECK (cab.chosen() == 2);
    cab.mouseDown (mouse (cab, { cab.getWidth() - 1, 3 }, { cab.getWidth() - 1, 3 }));
    CHECK (cab.chosen() == cab.names().size() - 1);
    r.set ("cab_model", 12); // a spare place, which only a host can choose: what is heard is lit
    CHECK (cab.chosen() == 0 && r.p.presets().now().values[static_cast<std::size_t> (tkt::ParamId::CabModel)] == 0.0f);
    CHECK (cab.keyPressed (right) && juce::exactlyEqual (r.value ("cab_model"), 1.0f));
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
    r.set ("cab_model", static_cast<float> (tkt::kOwnCabinet));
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

    // Nothing waits where nobody sees it.
    for (const bool closes : { false, true })
    {
        choose (menuOf (drive), "Learn controller");
        CHECK (ui::learningControl (r.window) == &drive);
        if (closes) r.window.setVisible (false); else r.window.show (ui::Window::View::Pedals);
        CHECK (ties.learning().isEmpty() && ui::learningControl (r.window) == nullptr && drive.getNumChildComponents() == 0);
        r.window.setVisible (true);
        r.window.show (ui::Window::View::Mix);
    }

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

//============================================================================== the Riffs view
namespace {

tkt::Riff riffFrom (const std::string& events, const std::string& name = "Test", const std::string& head = "meter: 4/4\nbars: 4", const std::string& type = "riff", int bpm = 120)
{
    std::vector<tkt::TextError> errors;
    auto r = tkt::parseRiff ("format: 1\nname: " + name + "\ntype: " + type + "\nbpm: " + std::to_string (bpm) + "\ntuning: standard\nroot: C#1\n" + head + "\n\n" + events, errors);
    for (const auto& e : errors) std::cout << tkt::describe (e, name) << "\n";
    return r.value();
}

/** One of everything that a riff can say. */
tkt::Riff everything()
{
    return riffFrom ("1.1.0 9 0 d 0 1 0.7\n1.2.0 9 3 d 0 0.5 0.5 slide\n1.2.480 9 5 d 0 0.5 0.5 hammer\n1.3.0 9 3 d 0 0.5 0.5 pull\n1.3.480 9 0 d 0 0.5 0.8 dead\n1.4.0 5 12 d 0 1 0.5 harmonic\n"
                     "2.1.0 4 7 d 0 1 0.6 pinch\n2.2.0 3 9 d 0 1 0.6 bend=200\n2.3.0 3 9 u 0 1 0.6 bend=50\n2.4.0 3 9 d 0 1 0.6 bend=-150\n"
                     "3.1.0 9 1 d 0 3 0.7 vibrato\n3.1.0 8 3 d 0 3 0.7 vibrato\n3.1.0 7 3 d 0 3 0.7 vibrato\n3.4.0 9 12 d 0 0.25 0.5\n3.4.240 9 10 u 0.2 0.25 0.5\n3.4.480 9 12 d 0.6 0.25 0.5\n3.4.720 9 10 u 1 0.25 0.5\n"
                     "4.1.0 9 7 d 0 1 0.6\n4.2.0 9 4 d 0 1 0.6 slide\n4.3.0 9 0 d 0 2 0.9 scrape",
                     "Everything");
}

/** So many riffs of every kind, without a plugin behind them. */
struct Shelf final : ui::RiffModel
{
    explicit Shelf (int riffs = 60)
    {
        for (int i = 0; i < riffs; ++i)
        {
            const bool slow = i % 3 == 0, eighths = i % 4 == 0;
            guitars.push_back (riffFrom ("1.1.0 9 0 d 1 1 0.5\n1.3.0 9 5 d 0 1 0.7", (slow ? "Slow " : "Fast ") + std::to_string (i + 1), eighths ? "meter: 7/8\nbars: 2" : "meter: 4/4\nbars: 1", i % 10 == 9 ? "solo" : "riff", 90 + i));
            if (i % 2 == 0) basses.push_back (riffFrom ("1.1.0 5 0 d 0 1 0.5", "Low " + std::to_string (i + 1), "meter: 4/4\nbars: 1", "bass"));
            else            basses.push_back (std::nullopt);
        }
    }
    int count() const override { return static_cast<int> (guitars.size()); }
    const tkt::Riff& guitar (int i) const override { return guitars[static_cast<std::size_t> (i)]; }
    const tkt::Riff* bass (int i) const override { const auto& b = basses[static_cast<std::size_t> (i)]; return b ? &*b : nullptr; }
    int chosen() const override { return place; }
    void choose (int i) override { if (i != place) { place = i; ++choices; sendSynchronousChangeMessage(); } }
    void hold (bool down) override { held = down; ++holds; if (! down) at = -1; }
    double position() const override { return at; }
    bool hasPianoRoll() const override { return roll; }
    void toPianoRoll (const tkt::Riff& r) override { sent.push_back (&r); if (onSent) onSent(); }

    std::vector<const tkt::Riff*> sent;
    std::function<void()> onSent;
    bool roll = false;
    std::vector<tkt::Riff> guitars;
    std::vector<std::optional<tkt::Riff>> basses;
    int place = -1, choices = 0, holds = 0;
    bool held = false;
    double at = -1;
};

int overlapsOf (const std::vector<juce::Rectangle<float>>& areas)
{
    int n = 0;
    for (std::size_t i = 0; i < areas.size(); ++i)
        for (std::size_t k = 0; k < i; ++k) n += areas[i].intersects (areas[k]);
    return n;
}

} // namespace

TEST ("views", "sixty riffs are found by a word, a tempo or a metre, and chosen by hand and by key")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    ui::LookAndFeel look;
    Shelf shelf;
    ui::RiffsView view (shelf);
    view.setLookAndFeel (&look);
    view.setVisible (true);
    CHECK (view.shown().size() == 60 && view.list().getSelectedRow() == -1 && ! view.playButton().isEnabled() && ! view.saveButton().isEnabled() && view.staff().riff() == nullptr);
    CHECK (view.list().getAccessibilityHandler() == nullptr || view.list().getTitle() == "Riffs");
    picture (view, "riffs-sixty");

    const auto find = [&] (const char* words) { view.search().setText (words); view.search().onTextChange(); return view.shown().size(); };
    CHECK (find ("slow") == 20 && find ("SLOW 7/8") == 5 && find ("bass") == 30 && find ("solo") == 6 && find ("149") == 1 && find ("  ") == 60);
    CHECK (find ("149 fast") == 1 && find ("slow 149") == 0 && find ("fast") == 40);
    for (const int i : view.shown()) CHECK (juce::String (shelf.guitar (i).name).startsWith ("Fast"));
    CHECK (find ("no such thing") == 0 && view.searchKey (down) && shelf.place == -1);
    picture (view, "riffs-found-none");

    // Type, go down, walk through what was found, play.
    CHECK (find ("solo") == 6 && view.searchKey (down) && shelf.place == 9 && view.list().getSelectedRow() == 0);
    CHECK (view.list().keyPressed (down) && shelf.place == 19 && view.list().keyPressed (KeyPress (KeyPress::endKey)) && shelf.place == 59 && view.list().keyPressed (up) && shelf.place == 49);
    CHECK (view.list().keyPressed (enter) && shelf.held && view.isPlaying() && view.list().keyPressed (enter) && ! shelf.held);
    CHECK (view.staff().riff() == &shelf.guitar (49) && ! view.bassButton().isEnabled());
    picture (view, "riffs-found");

    // The one that is chosen stays chosen when the search changes, also while it is not in sight.
    CHECK (view.searchKey (escape) && view.search().isEmpty() && ! view.searchKey (escape) && view.shown().size() == 60 && shelf.place == 49 && view.list().getSelectedRow() == 49);
    CHECK (find ("slow") == 20 && shelf.place == 49 && view.list().getSelectedRow() == -1 && view.staff().riff() == &shelf.guitar (49));
    find ("");
    const int before = shelf.choices;
    shelf.choose (4); // a project was opened
    CHECK (shelf.choices == before + 1 && view.list().getSelectedRow() == 4 && view.staff().riff() == &shelf.guitar (4) && view.bassButton().isEnabled());

    // The bass line, for as long as there is one.
    view.bassButton().onClick();
    CHECK (view.staff().riff() == shelf.bass (4) && view.bassButton().getToggleState() && ! view.guitarButton().getToggleState());
    shelf.choose (5);
    CHECK (view.staff().riff() == &shelf.guitar (5) && view.guitarButton().getToggleState());
    shelf.choose (6);
    CHECK (view.staff().riff() == shelf.bass (6));
    view.guitarButton().onClick();
    CHECK (view.staff().riff() == &shelf.guitar (6));
    view.setLookAndFeel (nullptr);
}

TEST ("views", "a riff as tab: every note on its string and in its bar, and nothing on top of anything else")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    std::vector<tkt::Riff> riffs { everything(), riffFrom ("1.1.0 9 0 d 0 32 0.9", "Long", "meter: 4/4\nbars: 8"), riffFrom ("1.1.0 9 24 d 0 0.125 0.9\n1.1.120 9 23 d 0 0.125 0.9\n1.1.240 8 22 u 0 0.125 0.9 pinch\n1.1.360 7 22 u 0 0.125 0.9 pinch\n1.4.840 9 22 u 0 0.125 0.9", "Fast", "meter: 4/4\nbars: 3"),
                                   riffFrom ("1.1.0 9 0 d 0 0.25 0.5\n1.1.240 9 2 d 0 0.25 0.5\n2.4.0 9 0 d 0 3 0.9\n4.4.0 8 0 d 0 5 0.9\n6.4.0 9 2 d 0 3 0.9", "Tied", "meter: 4/4\nbars: 8") };
    for (const auto& e : Riffs::all()) { riffs.push_back (e.guitar); if (e.bass) riffs.push_back (*e.bass); }
    ui::TabStaff staff;
    int lines = 0, carried = 0;
    for (const auto& r : riffs)
        for (const auto& [w, h] : { std::pair { 840, 540 }, { 780, 400 }, { 1500, 900 }, { 840, 2000 } })
        {
            staff.show (&r);
            staff.fit (w, h);
            lines += staff.numSystems();
            const auto& notes = staff.notes();
            CHECK (notes.size() == r.events.size() && staff.getWidth() == w && staff.numSystems() == (r.bars + staff.barsPerSystem() - 1) / staff.barsPerSystem());
            CHECK (staff.lineY (0, 0) - staff.lineY (0, r.tuning.strings - 1) >= 11.0f * static_cast<float> (r.tuning.strings - 1) - 0.1f); // the lowest string at the bottom
            std::vector<juce::Rectangle<float>> numbers, words;
            int wrong = 0;
            for (std::size_t i = 0; i < notes.size(); ++i)
            {
                const auto& n = notes[i];
                const auto& e = r.events[i];
                const int bar = static_cast<int> (e.start / r.beatsPerBar + 1e-9);
                wrong += n.system != bar / staff.barsPerSystem() || std::abs (n.number.getCentreY() - staff.lineY (n.system, e.string)) > 0.01f || ! staff.getLocalBounds().toFloat().contains (n.number);
                wrong += n.end > static_cast<float> (w) || ! staff.systemAt (e.start).toFloat().contains (n.number);
                wrong += e.art != tkt::Articulation::Dead && e.art != tkt::Articulation::Scrape && ! n.text.containsWholeWord (juce::String (e.fret));
                if (i > 0 && e.start > r.events[i - 1].start && n.system == notes[i - 1].system) wrong += n.number.getCentreX() < notes[i - 1].number.getCentreX() + 16;
                // A note over the end of a line goes on in the next one.
                const double over = e.start + e.length - (n.system + 1) * staff.barsPerSystem() * r.beatsPerBar;
                const bool taken = std::any_of (r.events.begin() + static_cast<std::ptrdiff_t> (i) + 1, r.events.end(), [&] (const auto& o) { return o.string == e.string && o.start < e.start + e.length - 1e-9; });
                if (std::abs (over) > 0.4) wrong += n.carried.isEmpty() != (over < 0 || n.system + 1 == staff.numSystems() || taken);
                carried += ! n.carried.isEmpty();
                numbers.push_back (n.number.reduced (0.5f, n.number.getHeight() * 0.12f)); // digits have nothing hanging down
            }
            std::size_t moments = 0;
            for (std::size_t i = 0; i < r.events.size(); ++i) moments += i == 0 || r.events[i].start > r.events[i - 1].start;
            CHECK (staff.signs().size() == moments);
            for (const auto& s : staff.signs())
                if (s.word.isNotEmpty()) { words.push_back (s.wordArea); wrong += s.wordArea.getRight() > static_cast<float> (w); }
            const bool clear = wrong == 0 && overlapsOf (numbers) == 0 && overlapsOf (words) == 0;
            if (! clear) std::cout << "    " << r.name << ", " << w << " x " << h << ": " << wrong << " wrong, on top of each other: " << overlapsOf (numbers) << " numbers, " << overlapsOf (words) << " words\n";
            CHECK (clear);
        }
    std::cout << "    " << riffs.size() << " riffs in four sizes, " << lines << " lines of bars, " << carried << " notes held over the end of one\n";
    CHECK (carried > 0);

    // Every sign of everything().
    const auto all = everything();
    staff.show (&all);
    staff.fit (840, 540);
    const auto& notes = staff.notes();
    const auto& signs = staff.signs();
    juce::StringArray texts, words;
    for (const auto& n : notes) texts.add (n.text);
    for (const auto& s : signs) if (s.word.isNotEmpty()) words.add (s.word);
    CHECK (texts.joinIntoString (" ") == "0 3 5 3 x <12> [7] 9 9 9 1 3 3 12 10 12 10 7 4 x");
    std::cout << "    " << texts.joinIntoString (" ") << " / " << words.joinIntoString (" ") << "\n";
    CHECK (words.joinIntoString (" ") == "H P Harm. P.H. Scrape");
    CHECK (notes[1].from == 0 && notes[2].from == 1 && notes[3].from == 2 && notes[4].from == -1 && notes[18].from == 17 && notes[0].slidAway && ! notes[1].slidAway);
    CHECK (! signs[1].stroke && ! signs[2].stroke && ! signs[3].stroke && signs[0].stroke && ! signs[0].up && signs[0].accent == 1 && signs[4].accent == 2 && signs[1].accent == 0);
    CHECK (signs[8].up && signs[10].stroke && ! signs[10].up);
    CHECK (ui::TabStaff::bendText (200) == "full" && ui::TabStaff::bendText (100) == ui::text ("½") && ui::TabStaff::bendText (-150) == "-" + ui::text ("¾") && ui::TabStaff::bendText (300) == "1" + ui::text ("½") && ui::TabStaff::bendText (400) == "2");
    for (int i = 1; i < 4; ++i) CHECK (notes[static_cast<std::size_t> (i - 1)].end <= notes[static_cast<std::size_t> (i)].number.getX());
}

TEST ("views", "where the kill switch is down the tab is dim, there and nowhere else, also over the end of a line")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    std::vector<tkt::TextError> errors;
    const auto read = [&] (const std::string& kills)
    {
        std::string notes; // enough of them that eight bars need more than one line
        for (int i = 0; i < 128; ++i) notes += std::to_string (i / 16 + 1) + "." + std::to_string (i / 4 % 4 + 1) + "." + std::to_string (i % 4 * 240) + " 9 0 d 1 0.25 0.5\n";
        return tkt::parseRiff ("format: 1\nname: T\ntype: riff\nbpm: 120\nmeter: 4/4\nbars: 8\ntuning: standard\nroot: C#1\n\n" + notes + kills, errors).value();
    };
    const auto plain = read (""), cut = read ("1.2.0 kill 0.5\n2.3.0 kill 8\n");
    ui::TabStaff a, b;
    a.show (&plain); b.show (&cut);
    a.fit (400, 300); b.fit (400, 300);
    CHECK (b.numSystems() > 2);
    const auto one = a.createComponentSnapshot (a.getLocalBounds(), false, 1.0f, juce::SoftwareImageType()), two = b.createComponentSnapshot (b.getLocalBounds(), false, 1.0f, juce::SoftwareImageType());
    picture (b, "tab-cut", 2);
    // Along the highest string of every line of bars, in steps of a quarter beat.
    int wrong = 0, dim = 0;
    const double perLine = b.barsPerSystem() * 4.0;
    for (double beat = 0.125; beat < 32; beat += 0.25)
    {
        const int line = static_cast<int> (beat / perLine);
        const auto at = b.xAt (beat);
        const int y = juce::roundToInt (b.lineY (line, 8));
        bool differs = false;
        for (int d = -2; d <= 2; ++d) differs = differs || one.getPixelAt (juce::roundToInt (at), y + d) != two.getPixelAt (juce::roundToInt (at), y + d);
        const bool down = (beat > 1 && beat < 1.5) || (beat > 6 && beat < 14);
        wrong += differs != down;
        dim += differs;
    }
    CHECK_NEAR ("wrong places", wrong, 0, 0);
    CHECK_NEAR ("dim places", dim, 34, 0);
}

TEST ("views", "a place moves along the tab, evenly, and the view follows it before it is needed")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Shelf shelf (2);
    std::string many;
    for (int bar = 1; bar <= 32; ++bar)
        for (int beat = 1; beat <= 4; ++beat)
            for (int tick = 0; tick < 960; tick += 240) many += std::to_string (bar) + "." + std::to_string (beat) + "." + std::to_string (tick) + " 9 " + std::to_string ((bar * 3 + beat) % 13) + (tick % 480 ? " u" : " d") + " 0.8 0.25 0.5\n";
    shelf.guitars.push_back (riffFrom (many, "Many bars", "meter: 4/4\nbars: 32"));
    shelf.basses.push_back (riffFrom ("1.1.0 5 0 d 0 4 0.5\n2.1.0 5 3 d 0 4 0.5", "Short bass", "meter: 4/4\nbars: 2", "bass"));
    ui::RiffsView view (shelf);
    view.setVisible (true);
    shelf.choose (2);
    auto& staff = view.staff();
    auto& sheet = view.sheet();
    CHECK (staff.getHeight() > 2 * sheet.getHeight() && staff.getWidth() <= sheet.getMaximumVisibleWidth()); // the scroll bar covers nothing
    std::cout << "    " << staff.numSystems() << " lines of " << staff.barsPerSystem() << " bars, " << staff.getHeight() << " pixels in a window of " << sheet.getHeight() << "\n";

    view.play (true);
    int unseen = 0, uneven = 0, frames = 0, jumps = 0, lastY = 0;
    double lastX = -1;
    for (shelf.at = 0; shelf.at < 127.9; shelf.at += 3.0 / 60, ++frames) // 180 beats a minute
    {
        view.advance (1.0 / 60);
        CHECK (juce::exactlyEqual (staff.place(), shelf.at));
        const auto bars = staff.systemAt (shelf.at);
        const auto seen = sheet.getViewArea();
        unseen += ! seen.contains (bars.withTrimmedBottom (6).withTrimmedTop (12)) && std::fmod (shelf.at, 4.0 * staff.barsPerSystem()) > 1.5; // half a second to get there
        const double x = static_cast<double> (staff.xAt (shelf.at));
        if (lastX >= 0 && x > lastX) uneven += std::abs (x - lastX - static_cast<double> (staff.xAt (1) - staff.xAt (0)) * 0.05) > 0.01;
        lastX = x;
        jumps += std::abs (sheet.getViewPositionY() - lastY) > 200;
        lastY = sheet.getViewPositionY();
        for (std::size_t i = 0; i < staff.notes().size(); i += 7) // the notes that are lit
            CHECK (staff.sounds (static_cast<int> (i)) == (shelf.at >= shelf.guitar (2).events[i].start && shelf.at < shelf.guitar (2).events[i].start + 0.25));
    }
    CHECK_NEAR ("frames in which the bars that play were not in sight", unseen, 0, 0);
    CHECK (uneven == 0 && frames > 2500 && jumps == 0 && sheet.getViewPositionY() > staff.getHeight() / 2);
    shelf.at = 0.5; // round again
    for (int i = 0; i < 60; ++i) view.advance (1.0 / 60);
    CHECK (sheet.getViewPositionY() == 0);

    // The bass line is shorter and goes round by itself.
    view.showBass (true);
    shelf.at = 13;
    view.advance (0.02);
    CHECK (juce::exactlyEqual (staff.place(), 5.0) && ! staff.sounds (0) && staff.sounds (1));
    view.play (false);
    view.advance (0.02);
    CHECK (staff.place() < 0 && ! staff.sounds (1));
}

TEST ("views", "the button holds the riff over every tab, and lets go when the window hides or goes, and when somebody stops the sound")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Shelf shelf;
    juce::Component outer, inner;
    outer.setVisible (true);
    outer.addAndMakeVisible (inner);
    {
        ui::RiffsView view (shelf);
        inner.addAndMakeVisible (view);
        view.play (true);
        CHECK (! view.isPlaying() && shelf.holds == 0); // nothing is chosen
        shelf.choose (3);
        view.playButton().onClick();
        CHECK (shelf.held && view.isPlaying() && view.playButton().getButtonText() == "Stop" && view.playButton().getToggleState());
        view.play (true);
        CHECK (shelf.holds == 1);
        view.playButton().onClick();
        CHECK (! shelf.held && view.playButton().getButtonText() == "Play");

        const auto stops = [&] (const char* what, const std::function<void()>& act, const std::function<void()>& back)
        {
            view.play (true);
            CHECK (shelf.held);
            act();
            if (shelf.held) std::cout << "    still held after: " << what << "\n";
            CHECK (! shelf.held && ! view.isPlaying());
            back();
        };
        int told = 0;
        view.onPlaying = [&] { ++told; };
        view.play (true);
        view.setVisible (false); // another tab
        view.advance (0.02);
        CHECK (shelf.held && view.isPlaying() && told == 1);
        view.setVisible (true);
        view.play (false);
        CHECK (told == 2);
        view.onPlaying = nullptr;
        stops ("the window hides", [&] { outer.setVisible (false); }, [&] { outer.setVisible (true); });
        stops ("something between them hides", [&] { inner.setVisible (false); }, [&] { inner.setVisible (true); });

        // All notes off, or a host that starts anew.
        view.play (true);
        shelf.at = 1;
        view.advance (0.02);
        shelf.at = -1;
        for (int i = 0; i < 5; ++i) view.advance (0.02);
        CHECK (view.isPlaying()); // it may only be on its way
        for (int i = 0; i < 20; ++i) view.advance (0.02);
        CHECK (! view.isPlaying() && ! shelf.held);

        // Nobody plays anything.
        view.play (true);
        for (int i = 0; i < 30; ++i) view.advance (0.05);
        CHECK (view.isPlaying());
        for (int i = 0; i < 20; ++i) view.advance (0.05);
        CHECK (! view.isPlaying() && ! shelf.held && view.message().isNotEmpty());

        // Another riff while it plays goes on, as the riff key does.
        view.play (true);
        shelf.choose (7);
        CHECK (shelf.held && view.isPlaying());
    }
    CHECK (! shelf.held);

    // And with the plugin behind it, as far as the sound.
    if (! isInstrument) return;
    Room r (ui::Window::View::Riffs);
    r.p.riffs().choose (1);
    auto& view = *r.window.riffs();
    const auto starts = [&] { view.play (true); const float loud = r.run (100); view.advance (0.02); CHECK (loud > 0.05f && r.p.riffs().position() >= 0); };
    const auto silent = [&] { r.run (300); const float left_ = r.run (20); CHECK (left_ < 1.0e-4f && r.p.riffs().position() < 0); };
    starts();

    // It goes on while the window shows something else, and a button in the bar stops it there.
    auto& stop = r.window.stopButton();
    CHECK (! stop.isVisible());
    double place = r.p.riffs().position();
    const auto goesOn = [&] { const bool loud = r.run (100) > 0.05f; const double now = r.p.riffs().position(); const bool on = now >= 0 && now != place; place = now; view.advance (0.02); return loud && on && view.isPlaying(); };
    for (const auto v : { ui::Window::View::Play, ui::Window::View::Pedals, ui::Window::View::Mix })
    {
        r.window.show (v);
        CHECK (goesOn() && stop.isVisible());
        CHECK (! r.window.presetBar()->getBounds().intersects (stop.getBounds()));
    }
    picture (r.window, "instrument-mix-while-a-riff-plays");
    r.window.showPresets (true);
    CHECK (goesOn() && stop.isVisible());
    for (const int preset : { 3, 7, 0 }) // a click there is heard at once, in the riff
    {
        r.p.presets().choose (preset);
        r.messages();
        CHECK (goesOn());
    }
    r.window.showPresets (false);
    r.window.show (ui::Window::View::Riffs);
    CHECK (goesOn() && ! stop.isVisible() && view.playButton().getToggleState());
    r.window.show (ui::Window::View::Pedals);
    stop.onClick();
    CHECK (! view.isPlaying() && ! stop.isVisible());
    silent();
    r.window.show (ui::Window::View::Riffs);
    starts();
    r.window.setVisible (false);
    silent();
    r.window.setVisible (true);
    starts();
    r.run (1, { juce::MidiMessage::allNotesOff (1) });
    for (int i = 0; i < 40; ++i) { r.run (2); view.advance (0.02); }
    CHECK (! view.isPlaying());
    silent();
    auto second = std::make_unique<ui::Window> (r.p, r.p.boards(), r.p.parts());
    second->setVisible (true);
    second->show (ui::Window::View::Riffs);
    second->riffs()->play (true);
    CHECK (r.run (100) > 0.05f);
    second = nullptr;
    silent();
}

TEST ("views", "one line says which keys play the riff, and they do")
{
    if (! isInstrument) return;
    Room r (ui::Window::View::Riffs);
    r.p.riffs().choose (0);
    for (const int key : { 0, 12, 23, 24 })
    {
        r.run (40, { juce::MidiMessage::noteOn (1, key, 1.0f) });
        CHECK ((r.p.riffs().position() >= 0) == (key < tkt::Engine::kRiffKeys) && tkt::Engine::kRiffKeys == 24 && tkt::Engine::kRiffHome == 12);
        r.run (4, { juce::MidiMessage::noteOff (1, key) });
        CHECK (r.p.riffs().position() < 0);
    }
}

TEST ("views", "a host with a piano roll gets the part that is shown, once for each click, and others have no button for it")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Shelf plain;
    ui::RiffsView without (plain);
    plain.choose (4);
    without.toPianoRoll();
    CHECK (! without.rollButton().isVisible() && without.rollButton().getParentComponent() == nullptr && plain.sent.empty());

    Shelf shelf;
    shelf.roll = true;
    auto view = std::make_unique<ui::RiffsView> (shelf);
    auto& button = view->rollButton();
    CHECK (button.isVisible() && ! button.isEnabled());
    shelf.choose (4);
    CHECK (button.isEnabled() && button.getWidth() >= button.idealWidth());
    button.onClick();
    button.onClick(); // a double click
    CHECK (shelf.sent.size() == 1 && shelf.sent[0] == &shelf.guitar (4) && view->message().contains ("bpm"));
    view->advance (0.6);
    view->advance (0.6);
    view->showBass (true);
    button.onClick();
    CHECK (shelf.sent.size() == 2 && shelf.sent[1] == shelf.bass (4) && view->message().contains ("bass"));
    std::cout << "    " << view->message() << "\n";
    std::vector<juce::Rectangle<float>> areas;
    for (auto* c : std::initializer_list<juce::Component*> { &view->playButton(), &view->guitarButton(), &view->bassButton(), &button, &view->handle(), &view->saveButton() }) areas.push_back (c->getBounds().toFloat());
    CHECK (overlapsOf (areas) == 0 && view->playButton().getX() > view->sheet().getX() + 300);
    ui::LookAndFeel look;
    view->setLookAndFeel (&look);
    picture (*view, "riffs-with-a-piano-roll");
    view->setLookAndFeel (nullptr);

    // The host may close the window while it takes the riff.
    view->advance (2);
    shelf.onSent = [&] { view = nullptr; };
    view->toPianoRoll();
    CHECK (view == nullptr && shelf.sent.size() == 3);
}

TEST ("views", "the riff goes out as a MIDI file: saved, dragged, and tidied away later")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Scratch files;
    Shelf shelf;
    ui::RiffsView view (shelf);
    std::vector<juce::File> dragged;
    view.dragOut = [&] (const juce::File& f) { dragged.push_back (f); return true; };
    const auto bytesOf = [] (const tkt::Riff& riff) { const auto b = tkt::writeMidiFile (tkt::riffToMidi (riff)); return juce::MemoryBlock (b.data(), b.size()); };
    const auto read = [] (const juce::File& f) { juce::MemoryBlock b; f.loadFileAsData (b); return b; };
    CHECK (! view.startDrag() && ! view.saveTo (files.file ("nothing.mid")) && dragged.empty());

    shelf.choose (4);
    CHECK (view.saveTo (files.file ("My riff.mid")) && read (files.file ("My riff.mid")) == bytesOf (shelf.guitar (4)) && view.message() == "My riff.mid is saved");
    for (int i = 0; i < 600; ++i) view.advance (0.01);
    CHECK (view.message().isEmpty());
    CHECK (! view.saveTo (files.folder) && view.message().isNotEmpty());

    // Somebody else's reader finds the same in it.
    juce::MidiFile midi;
    juce::FileInputStream in (files.file ("My riff.mid"));
    CHECK (midi.readFrom (in) && midi.getNumTracks() == 1 && midi.getTimeFormat() == tkt::kMidiTicks);
    juce::MidiMessageSequence tempo, metre;
    midi.findAllTempoEvents (tempo);
    midi.findAllTimeSigEvents (metre);
    int top = 0, bottom = 0, notes = 0;
    if (metre.getNumEvents() == 1) metre.getEventPointer (0)->message.getTimeSignatureInfo (top, bottom);
    CHECK (tempo.getNumEvents() == 1 && std::abs (60 / tempo.getEventPointer (0)->message.getTempoSecondsPerQuarterNote() - shelf.guitar (4).bpm) < 0.001 && top == 7 && bottom == 8);
    for (const auto* e : *midi.getTrack (0)) notes += e->message.isNoteOn() && e->message.getNoteNumber() < tkt::Hand::kFirstSwitch;
    CHECK (notes == static_cast<int> (shelf.guitar (4).events.size()));

    // One drag of the handle is one file, however far it goes. A click is none.
    auto& handle = view.handle();
    const Point<int> at (20, 10);
    handle.mouseDown (mouse (handle, at, at));
    handle.mouseUp (mouse (handle, at, at));
    CHECK (dragged.empty());
    handle.mouseDown (mouse (handle, at, at));
    for (int x = 2; x < 60; x += 4) handle.mouseDrag (mouse (handle, at.translated (x, 0), at));
    handle.mouseUp (mouse (handle, at.translated (60, 0), at));
    CHECK (dragged.size() == 1 && dragged[0].getFileName() == "Fast 5.mid" && read (dragged[0]) == bytesOf (shelf.guitar (4)));

    // The bass line is a file of its own.
    view.showBass (true);
    CHECK (view.startDrag() && dragged.size() == 2 && dragged[1] != dragged[0] && read (dragged[1]) == bytesOf (*shelf.bass (4)) && view.message().isNotEmpty());
    CHECK (ui::riffFiles::nameOf (riffFrom ("1.1.0 9 0 d 0 1 0.5", "a/b: c?")).containsAnyOf ("/:?") == false);

    // What is an hour old goes when the next one comes. What was dragged just now stays, because a host may still copy it.
    const auto old = ui::riffFiles::folder().getChildFile ("Old.mid");
    old.replaceWithText ("x");
    old.setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::minutes (61));
    CHECK (view.startDrag() && ! old.existsAsFile() && dragged[0].existsAsFile() && dragged[1].existsAsFile());
    for (const auto& f : dragged) f.deleteFile();
}

TEST ("views", "a riff that plays draws only what moves, and the same as if it drew everything")
{
    /** What a screen would draw again. */
    struct Dirt final : juce::CachedComponentImage
    {
        explicit Dirt (juce::RectangleList<int>& l, juce::Component& c) : list (l), view (c) {}
        void paint (juce::Graphics& g) override { view.paintEntireComponent (g, true); }
        bool invalidateAll() override { list = view.getLocalBounds(); return true; }
        bool invalidate (const juce::Rectangle<int>& r) override { list.add (r); return true; }
        void releaseResources() override {}
        juce::RectangleList<int>& list;
        juce::Component& view;
    };
    if (! isInstrument) return;
    Room r (ui::Window::View::Riffs);
    r.p.riffs().choose (1);
    auto& view = *r.window.riffs();
    // Slurs; bends and vibratos; a slide and dead notes: whatever lights up beside the number has to be drawn again too.
    const std::vector<std::string> names { "Halla", "Lohkare", "Nietos" };
    Shelf shelf (static_cast<int> (names.size()));
    for (int i = 0; i < r.p.riffs().count(); ++i)
        for (std::size_t n = 0; n < names.size(); ++n)
            if (const auto& riff = r.p.riffs().guitar (i); riff.name == names[n]) shelf.guitars[n] = riff;
    for (std::size_t n = 0; n < names.size(); ++n) CHECK (shelf.guitars[n].name == names[n]);
    juce::RectangleList<int> dirty;
    ui::RiffsView own (shelf); // moved by hand
    own.setLookAndFeel (&r.window.getLookAndFeel());
    own.setVisible (true);
    own.setBounds (view.getBounds());
    shelf.choose (0);
    own.play (true);
    own.setCachedComponentImage (new Dirt (dirty, own));
    for (int which = 0; which < shelf.count(); ++which)
    for (const float scale : { 1.0f, 2.0f })
    {
        shelf.choose (which);
        const auto blank = [&] { return juce::Image (juce::Image::ARGB, juce::roundToInt (scale * static_cast<float> (own.getWidth())), juce::roundToInt (scale * static_cast<float> (own.getHeight())), true, juce::SoftwareImageType()); };
        const auto draw = [&] (juce::Image& image, const juce::RectangleList<int>& where)
        {
            juce::Graphics g (image);
            juce::RectangleList<int> pixels; // as a window hands it on
            for (const auto& area : where) pixels.add (area * juce::roundToInt (scale));
            g.reduceClipRegion (pixels);
            g.addTransform (juce::AffineTransform::scale (scale));
            const auto start = juce::Time::getMillisecondCounterHiRes();
            own.paintEntireComponent (g, true);
            return juce::Time::getMillisecondCounterHiRes() - start;
        };
        auto shown = blank();
        double whole = 1e9;
        shelf.at = 0;
        own.advance (0.02);
        for (int i = 0; i < 8; ++i) whole = juce::jmin (whole, draw (shown, own.getLocalBounds()));
        dirty.clear();
        double sum = 0, most = 0;
        int frames = 0, different = 0;
        for (shelf.at = 0.03; shelf.at < 24; shelf.at += 0.03, ++frames) // 108 beats a minute, 60 pictures a second; one in 23 is compared
        {
            own.advance (1.0 / 60);
            const double cost = dirty.isEmpty() ? 0 : draw (shown, dirty);
            dirty.clear();
            sum += cost;
            most = juce::jmax (most, cost);
            if (frames % 23 != 0) continue;
            auto again = blank();
            draw (again, own.getLocalBounds());
            const juce::Image::BitmapData a (shown, juce::Image::BitmapData::readOnly), b (again, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < a.height; ++y)
                for (int x = 0; x < a.width * a.pixelStride; ++x) different = juce::jmax (different, std::abs (a.getLinePointer (y)[x] - b.getLinePointer (y)[x]));
        }
        std::cout << "    " << names[static_cast<std::size_t> (which)] << " at " << 100 * scale << " %: the whole view " << whole << " ms, a picture while it plays " << sum / frames << " ms, at the most " << most << " ms\n";
        CHECK_NEAR ("steps of 255 by which a pixel differs from a whole picture", different, 0, 4); // the edges of clipped shapes are rounded
        CHECK (sum / frames < 0.25 * whole);
    }
    own.play (false);
    shelf.at = -1;
    own.advance (0.02);
    dirty.clear();
    for (int i = 0; i < 100; ++i) own.advance (0.02);
    CHECK (dirty.isEmpty()); // nothing moves: nothing is drawn
    own.setLookAndFeel (nullptr);

    auto& mix = r.window.mix();
    r.window.show (ui::Window::View::Mix);
    juce::Image image (juce::Image::ARGB, mix.getWidth() * 2, mix.getHeight() * 2, true, juce::SoftwareImageType());
    double best = 1e9;
    for (int i = 0; i < 8; ++i)
    {
        juce::Graphics g (image);
        g.addTransform (juce::AffineTransform::scale (2));
        const auto start = juce::Time::getMillisecondCounterHiRes();
        mix.paintEntireComponent (g, true);
        best = juce::jmin (best, juce::Time::getMillisecondCounterHiRes() - start);
    }
    std::cout << "    the whole Mix view at 200 %: " << best << " ms\n";
}

TEST ("views", "the window's own letters have every sign of the tab, so that no other font stands in")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    for (const bool heavy : { false, true })
        for (const juce::juce_wchar c : juce::String::fromUTF8 ("0123456789<>[]#-/.,:\xc2\xb7\xc2\xbc\xc2\xbd\xc2\xbe\xe2\x80\xa6"))
            if (! ui::font (14, heavy).getTypefacePtr()->getNominalGlyphForCodepoint (c)) { std::cout << "    no " << juce::String::charToString (c) << "\n"; CHECK (false); }
}

TEST ("views", "the Riffs view at every size, for a person to look at")
{
    if (! isInstrument)
    {
        Room r;
        CHECK (r.window.riffs() == nullptr);
        return;
    }
    Room r (ui::Window::View::Riffs);
    auto& view = *r.window.riffs();
    picture (r.window, "riffs-none");
    for (int i = 0; i < 3; ++i)
    {
        r.p.riffs().choose (i);
        r.messages();
        view.showBass (i == 2);
        view.staff().setPlace (9.6);
        picture (r.window, "riffs-" + std::to_string (i));
    }
    view.showBass (false);
    for (const char* kind : { "pattern", "lick", "solo" })
    {
        view.search().setText (kind);
        view.search().onTextChange();
        CHECK (view.shown().size() >= 4);
        r.p.riffs().choose (view.shown()[view.shown().size() / 2]);
        r.messages();
        picture (r.window, std::string ("riffs-") + kind);
    }
    view.search().setText ("");
    view.search().onTextChange();
    r.p.riffs().choose (0);
    r.messages();
    for (const auto& [w, h, name] : kSizes)
    {
        r.window.setSize (w, h);
        std::vector<juce::Rectangle<float>> areas;
        for (auto* c : std::initializer_list<juce::Component*> { &view.search(), &view.list(), &view.playButton(), &view.guitarButton(), &view.bassButton(), &view.handle(), &view.saveButton(), &view.sheet() })
        {
            areas.push_back (c->getBounds().toFloat());
            CHECK (view.getLocalBounds().contains (c->getBounds()));
            if (auto* t = dynamic_cast<ui::TextButton*> (c)) CHECK (t->getWidth() >= t->idealWidth() - 2);
        }
        CHECK (overlapsOf (areas) == 0 && view.playButton().getX() > view.sheet().getX() + 300); // room for the name of the riff
        CHECK (view.staff().getWidth() <= view.sheet().getMaximumVisibleWidth());
        picture (r.window, "riffs" + name + (name.empty() ? "-first" : ""), h > 1000 ? 1.0f : 2.0f);
    }

    Shelf shelf (1);
    shelf.guitars[0] = everything();
    ui::RiffsView own (shelf);
    own.setLookAndFeel (&r.window.getLookAndFeel());
    own.setVisible (true);
    shelf.choose (0);
    own.staff().setPlace (1.2);
    picture (own, "riffs-everything");
    own.setLookAndFeel (nullptr);
}

//============================================================================== presets
namespace {
/** A list as long as it will be, and one of the user's own, in a folder that goes with it. */
struct Library
{
    explicit Library (PluginProcessor& p) : presets (p.presets())
    {
        dir.createDirectory();
        for (const auto* name : { "Harmaa kaiku", "Oma ahjo", "Routa ja rauta" })
            dir.getChildFile (juce::String (name) + ".preset").replaceWithText ("format: 1\nname: x\nuse: Something for the quiet part, with a long echo\namp_drive: 0.3\nmacro 1: Smoke 0.2 | amp_drive 0.6\nmacro 5: Echo 0 | ped_kaiku_1_blend 0.5\nboard: | kaiku.1\n");
        presets.setFolder (dir);
        presets.refresh();
    }
    ~Library() { dir.deleteRecursively(); }
    int place (const juce::String& name) const { for (int i = 0; i < presets.count(); ++i) if (presets.entry (i).name == name) return i; return -1; }
    Presets& presets;
    juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("takatalvi-library-" + juce::Uuid().toString());
};
juce::String nameOf (Room& r, int i) { return r.p.presets().entry (i).name; }
}

TEST ("views", "the bar names the preset, steps through all of them, and opens and closes the list")
{
    Room r;
    const Library library (r.p);
    auto& bar = *r.window.presetBar();
    const int n = r.p.presets().count();
    CHECK (n >= 4 && bar.nameButton().getButtonText() == nameOf (r, 0));
    for (int i = 1; i <= n; ++i)
    {
        bar.after().onClick();
        r.messages();
        CHECK (r.p.presets().chosen() == i % n && bar.nameButton().getButtonText() == nameOf (r, i % n) && bar.nameButton().getTitle().contains (nameOf (r, i % n)));
    }
    bar.before().onClick();
    CHECK (r.p.presets().chosen() == n - 1);

    CHECK (! r.window.showsPresets() && r.window.mix().isVisible() && ! r.window.presets()->isVisible());
    bar.nameButton().onClick();
    CHECK (r.window.showsPresets() && ! r.window.mix().isVisible() && r.window.presets()->isVisible() && bar.nameButton().getToggleState());
    CHECK (r.window.keyPressed (escape) && ! r.window.showsPresets() && r.window.mix().isVisible() && ! bar.nameButton().getToggleState());
    r.window.showPresets (true);
    r.window.show (ui::Window::View::Pedals); // a tab closes it too
    CHECK (! r.window.showsPresets() && r.window.pedals().isVisible());

    // It does not lie over anything, however long the name.
    for (const auto& [w, h, name] : kSizes)
    {
        r.window.setSize (w, h);
        for (auto* c : bar.getParentComponent()->getChildren())
            if (c != &bar) CHECK (! c->getBounds().intersects (bar.getBounds()));
        CHECK (bar.getWidth() >= 200 && bar.getParentComponent()->getLocalBounds().contains (bar.getBounds()));
    }
}

TEST ("views", "the list: groups, a click that is heard at once, the way back, and saving one's own")
{
    Room r;
    const Library library (r.p);
    r.window.showPresets (true);
    auto& view = *r.window.presets();
    auto& presets = r.p.presets();
    const int n = presets.count();
    CHECK (static_cast<int> (view.shown().size()) == n && view.groups().contains ("own") && view.groupButton ("own")->getButtonText() == "Your own  3" && view.groupButton ("")->getToggleState());
    CHECK (view.list().getSelectedRow() == 0 && ! view.backButton().isEnabled());

    view.groupButton ("own")->onClick();
    CHECK (view.shown().size() == 3 && view.list().getSelectedRow() == -1 && presets.chosen() == 0);
    r.set ("amp_high", 0.9f);
    view.list().selectRow (1);
    CHECK (nameOf (r, presets.chosen()) == "Oma ahjo" && r.value ("amp_drive") == 0.3f && r.value ("amp_high") == 0.5f && view.backButton().isEnabled() && r.window.showsPresets());
    CHECK (view.list().getAccessibilityHandler() == nullptr || view.list().getListBoxModel()->getNameForRow (1).contains ("Oma ahjo, Your own. Something"));
    view.backButton().onClick();
    CHECK (presets.chosen() == 0 && std::abs (r.value ("amp_high") - 0.9f) < 1e-6f && view.list().getSelectedRow() == -1);
    view.list().selectRow (0);
    view.list().getListBoxModel()->returnKeyPressed (0);
    CHECK (! r.window.showsPresets() && nameOf (r, presets.chosen()) == "Harmaa kaiku");

    // One's own. The same name twice is asked about, and another name is not.
    r.window.showPresets (true);
    r.set ("amp_drive", 0.77f);
    view.saveButton().onClick();
    CHECK (view.message() == "Give it a name." && presets.count() == n);
    view.nameField().setText ("Oma ahjo");
    view.saveButton().onClick();
    CHECK (view.message().contains ("already") && view.saveButton().getButtonText() == "Replace" && presets.count() == n);
    view.nameField().setText ("Oma toinen", true);
    if (view.nameField().onTextChange) view.nameField().onTextChange(); // the field tells it with a message
    CHECK (view.saveButton().getButtonText() == "Save" && view.message().isEmpty());
    view.saveButton().onClick();
    CHECK (view.message() == "Saved." && presets.count() == n + 1 && nameOf (r, presets.chosen()) == "Oma toinen" && view.nameField().isEmpty());
    CHECK (library.dir.getChildFile ("Oma toinen.preset").loadFileAsString().contains ("amp_drive: 0.77"));
    view.nameField().setText ("Oma toinen");
    view.saveButton().onClick();
    view.saveButton().onClick();
    CHECK (view.message() == "Saved." && presets.count() == n + 1);

    // A file that somebody takes away is gone when the list opens again.
    library.dir.getChildFile ("Oma toinen.preset").deleteFile();
    r.window.showPresets (false);
    r.window.showPresets (true);
    CHECK (presets.count() == n && view.list().getSelectedRow() == -1);
}

TEST ("views", "the macros carry the preset's names and rest where it says, on the Play view or on the effect's Mix")
{
    Room r (isInstrument ? ui::Window::View::Play : ui::Window::View::Mix);
    const Library library (r.p);
    const auto knob = [&] (int i) { const auto id = "macro_" + juce::String (i); return isInstrument ? r.window.play()->knob (id) : r.window.mix().knob (id); };
    if (isInstrument) r.window.play()->showMacros (true);
    CHECK (knob (1) != nullptr && knob (1)->shownName() == "Drive" && knob (1)->isVisible());
    CHECK (r.p.presets().choose (library.place ("Oma ahjo")));
    r.messages();
    CHECK (knob (1)->shownName() == "Smoke" && knob (1)->getTitle() == "Macro 1, Smoke" && ! knob (1)->isDim() && knob (5)->shownName() == "Echo" && knob (2)->isDim());
    r.set ("macro_1", 0.9f);
    knob (1)->reset();
    CHECK (r.value ("macro_1") == 0.2f && r.value ("amp_drive") == 0.3f);
    if (! isInstrument) return;

    // The hand's own knobs are one click away, and a new preset brings the macros back.
    auto& play = *r.window.play();
    play.handButton().onClick();
    CHECK (play.knob ("macro_1") == nullptr && play.knob ("amp_drive") != nullptr && play.handButton().getButtonText() == "Guitar");
    r.p.presets().choose (0);
    r.messages();
    CHECK (play.knob ("macro_1") != nullptr && play.knob ("macro_1")->shownName() == "Drive");
    play.instrumentButton (ui::InstrumentKind::DriveBass).onClick();
    CHECK (play.knob ("bass_drive") != nullptr && play.handButton().getButtonText() == "Bass" && play.handButton().getToggleState());
    play.showMacros (true);

    // What a macro adds to the palm counts for the mouse too.
    library.dir.getChildFile ("Palm.preset").replaceWithText ("format: 1\nname: x\npalm_depth: 0.5\nmacro 1: Palm 0.5 | palm_depth 0.8\nmacro_1: 1\n");
    r.p.presets().refresh();
    r.p.presets().choose (library.place ("Palm"));
    CHECK (std::abs (play.stage().palmDepth() - 0.9f) < 1e-6f);
}

TEST ("views", "presets and macros at every size, for a person to look at")
{
    Room r (isInstrument ? ui::Window::View::Play : ui::Window::View::Mix);
    const Library library (r.p);
    if (isInstrument) r.window.play()->showMacros (true);
    for (const auto& [w, h, name] : kSizes)
    {
        r.window.setSize (w, h);
        r.p.presets().choose (name.empty() ? 0 : library.place ("Routa ja rauta"));
        r.messages();
        r.window.showPresets (false);
        picture (r.window, kind + "-macros" + name, w > 2000 ? 1.0f : 2.0f);
        r.window.showPresets (true);
        picture (r.window, kind + "-presets" + name, w > 2000 ? 1.0f : 2.0f);
        auto& view = *r.window.presets();
        const auto all = view.getLocalBounds();
        for (auto* c : view.getChildren())
        {
            CHECK (all.contains (c->getBounds()));
            for (auto* other : view.getChildren()) if (other != c) CHECK (! c->getBounds().intersects (other->getBounds()));
        }
    }
}

TEST ("views", "every preset that comes along in the window, for a person to look at")
{
    Room r (isInstrument ? ui::Window::View::Play : ui::Window::View::Mix);
    if (isInstrument) r.window.play()->showMacros (true);
    for (int i = 0; i < r.p.presets().count(); ++i)
    {
        CHECK (r.p.presets().choose (i) && r.p.presets().chosen() == i);
        r.messages();
        picture (r.window, kind + "-preset-" + r.p.presets().chosenName().toLowerCase().toStdString());
    }
}
