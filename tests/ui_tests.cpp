#include "Test.h"
#include <PluginProcessor.h>
#include <Window.h>

// The window without a screen: hands and keys as JUCE would send them, and the orders that come out of it.

using juce::KeyPress;
using juce::Point;
using tkt::BoardKind;
using tkt::BoardOrder;
using tkt::PedalId;
using T = tkt::PedalType;

namespace {

constexpr bool isInstrument = tkt::Engine::Mode::TKT_ENGINE_MODE == tkt::Engine::Mode::Instrument;

/** "routa.1 pakkanen.1 | kaiku.1", the bar is the amp. */
std::string written (const BoardOrder& o)
{
    std::string s;
    for (int i = 0; i <= o.count; ++i)
    {
        if (i == o.beforeAmp) s += "| ";
        if (i < o.count) s += std::string (tkt::pedalInfo (o.pedals[static_cast<std::size_t> (i)].type).id) + "." + std::to_string (o.pedals[static_cast<std::size_t> (i)].copy) + " ";
    }
    if (! s.empty()) s.pop_back();
    return s;
}

BoardOrder board (std::initializer_list<PedalId> before, std::initializer_list<PedalId> after = {})
{
    BoardOrder o;
    for (const auto& p : before) o.pedals[static_cast<std::size_t> (o.count++)] = p;
    o.beforeAmp = o.count;
    for (const auto& p : after) o.pedals[static_cast<std::size_t> (o.count++)] = p;
    return o;
}

/** Types 0 to 11, the first eight before the amp. */
BoardOrder fullBoard()
{
    BoardOrder o;
    for (int i = 0; i < tkt::kMaxOnBoard; ++i) o.pedals[static_cast<std::size_t> (i)] = { static_cast<T> (i), 1 };
    o.count = tkt::kMaxOnBoard;
    o.beforeAmp = 8;
    return o;
}

const KeyPress left { KeyPress::leftKey }, right { KeyPress::rightKey }, up { KeyPress::upKey }, down { KeyPress::downKey }, enter { KeyPress::returnKey },
    escape { KeyPress::escapeKey }, remove_ { KeyPress::deleteKey };
KeyPress ctrl (int key) { return { key, juce::ModifierKeys::commandModifier, 0 }; }

struct Desk
{
    explicit Desk (bool bass = true) : model (bass), view (model) { view.setVisible (true); }

    bool set (const BoardOrder& o, BoardKind k = BoardKind::Guitar)
    {
        const bool ok = model.setOrder (k, o);
        model.dispatchPendingMessages();
        settle();
        model.commits = 0;
        return ok;
    }
    void settle() { for (int i = 0; i < 200; ++i) view.advance (1.0 / 60.0); }
    std::string order (BoardKind k = BoardKind::Guitar) const { return written (model.order (k)); }

    // One finger. Everything goes to the component on which it went down, as JUCE does it.
    juce::MouseEvent event (juce::Component& c, Point<int> at, juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier, int clicks = 1) const
    {
        const auto local = c.getLocalPoint (&view, at).toFloat(), start = c.getLocalPoint (&view, went).toFloat();
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), local, mods, juce::MouseInputSource::defaultPressure, 0, 0, 0, 0, &c, &c, now, start, now, clicks, at != went };
    }
    void press (Point<int> at)
    {
        went = at;
        held = view.getComponentAt (at);
        held->mouseDown (event (*held, at));
    }
    void drag (Point<int> to, int steps = 12)
    {
        const auto from = hand;
        for (int i = 1; i <= steps; ++i)
        {
            hand = from + (to.toFloat() - from) * (static_cast<float> (i) / static_cast<float> (steps));
            held->mouseDrag (event (*held, hand.roundToInt()));
            view.advance (1.0 / 60.0);
        }
    }
    void grab (Point<int> at) { hand = at.toFloat(); press (at); }
    void let() { held->mouseUp (event (*held, hand.roundToInt())); settle(); }
    /** By its name, which is not on a knob. */
    Point<int> nameOf (int place) const { return view.placeCentre (place) + Point<int> (-20, -70); }
    void carry (int from, int to) { grab (nameOf (from)); drag (nameOf (to)); let(); }
    Point<int> card (T t) const { return view.shelfCard (t).getBounds().getCentre(); }
    void doubleClick (juce::Component& c) { went = c.getBounds().getCentre(); c.mouseDoubleClick (event (c, went, juce::ModifierKeys::leftButtonModifier, 2)); settle(); }

    ui::MemoryBoards model;
    ui::PedalsView view;
    juce::Component* held = nullptr;
    Point<int> went;
    Point<float> hand;
};

/** Into the folder named by TKT_UI_PICTURES, for a person to look at. */
void picture (juce::Component& c, const std::string& name, float scale)
{
    const auto folder = juce::SystemStats::getEnvironmentVariable ("TKT_UI_PICTURES", {});
    if (folder.isEmpty()) return;
    const auto image = c.createComponentSnapshot (c.getLocalBounds(), false, scale, juce::SoftwareImageType());
    const auto file = juce::File (folder).getChildFile (name + ".png");
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat().writeImageToStream (image, out);
}

} // namespace

TEST ("ui", "places on a board: the amp has one too")
{
    const auto o = board ({ { T::Routa, 1 }, { T::Ahjo, 1 } }, { { T::Kaiku, 1 } });
    CHECK (ui::placeOf (o, { T::Ahjo, 1 }) == 1 && ui::placeOf (o, { T::Kaiku, 1 }) == 3 && ui::placeOf (o, { T::Kaiku, 2 }) == -1);
    CHECK (! ui::pedalAt (o, 2) && *ui::pedalAt (o, 3) == (PedalId { T::Kaiku, 1 }) && ! ui::pedalAt (o, 4) && ! ui::pedalAt (o, -1));
    CHECK (written (ui::taken (o, { T::Routa, 1 })) == "ahjo.1 | kaiku.1");
    CHECK (written (*ui::placed (o, { T::Usva, 1 }, 2)) == "routa.1 ahjo.1 usva.1 | kaiku.1");
    CHECK (written (*ui::placed (o, { T::Usva, 1 }, 3)) == "routa.1 ahjo.1 | usva.1 kaiku.1");
    CHECK (written (*ui::placed (o, { T::Usva, 1 }, 99)) == "routa.1 ahjo.1 | kaiku.1 usva.1");
    CHECK (written (*ui::placed ({}, { T::Usva, 1 }, 0)) == "usva.1 |" && written (*ui::placed ({}, { T::Usva, 1 }, 1)) == "| usva.1");
    CHECK (! ui::placed (fullBoard(), { T::Usva, 1 }, 0) && ui::placed (fullBoard(), { T::Routa, 1 }, 12));

    // Whatever comes: nothing is lost, nothing doubles, the rest keeps its order.
    juce::Random dice (7);
    BoardOrder now;
    int wrong = 0;
    for (int i = 0; i < 20000; ++i)
    {
        const PedalId p { static_cast<T> (dice.nextInt (tkt::kNumPedalTypes)), 1 + dice.nextInt (2) };
        const bool had = ui::placeOf (now, p) >= 0;
        const auto rest = ui::taken (now, p);
        if (dice.nextInt (4) == 0) { now = rest; continue; }
        const int to = dice.nextInt (15) - 1;
        const auto next = ui::placed (now, p, to);
        if (! next) { wrong += had || now.count < tkt::kMaxOnBoard; continue; }
        wrong += ui::taken (*next, p) != rest || next->count != rest.count + 1 || ui::placeOf (*next, p) != juce::jlimit (0, rest.count + 1, to);
        now = *next;
    }
    CHECK_NEAR ("wrong orders in 20000 moves", wrong, 0, 0);
}

TEST ("ui", "a pedal is dragged to another place, with one commit")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Desk d;
    CHECK (d.set (board ({ { T::Routa, 1 }, { T::Pakkanen, 1 }, { T::Ahjo, 1 } }, { { T::Kaiku, 1 } })));
    d.grab (d.nameOf (0));
    CHECK (! d.view.isDragging());
    d.drag (d.nameOf (2));
    CHECK (d.view.isDragging() && d.view.landing() == 2 && d.model.commits == 0);
    CHECK (d.view.tileOf ({ T::Pakkanen, 1 })->target() == d.view.placeCentre (0) - Point<int> (ui::Tile::width / 2, ui::Tile::height / 2)); // the others make room
    d.let();
    CHECK (d.order() == "pakkanen.1 ahjo.1 routa.1 | kaiku.1");
    CHECK (d.model.commits == 1 && ! d.view.isDragging() && d.view.chosenPlace() == 2);
    CHECK (d.view.tileAt (2) == d.view.tileOf ({ T::Routa, 1 }) && d.view.tileAt (2)->getBounds().getCentre() == d.view.placeCentre (2));

    d.model.commits = 0;
    d.grab (d.nameOf (1));
    d.drag (d.nameOf (4));
    d.drag (d.nameOf (1));
    d.let();
    CHECK_NEAR ("commits of a pedal that is put back where it was", d.model.commits, 0, 0);
    d.grab (d.nameOf (1));
    d.let();
    CHECK_NEAR ("commits of a click", d.model.commits, 0, 0);
}

TEST ("ui", "a pedal crosses the amp, both ways and right beside it")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Desk d;
    d.set (board ({ { T::Routa, 1 }, { T::Ahjo, 1 } }, { { T::Kaiku, 1 } }));
    d.carry (1, 2);
    CHECK (d.order() == "routa.1 | ahjo.1 kaiku.1");
    d.carry (2, 1);
    CHECK (d.order() == "routa.1 ahjo.1 | kaiku.1");
    d.carry (3, 0);
    CHECK (d.order() == "kaiku.1 routa.1 ahjo.1 |");
    d.carry (0, 3);
    CHECK (d.order() == "routa.1 ahjo.1 | kaiku.1");
    d.carry (2, 0); // the amp itself stays
    CHECK (d.order() == "routa.1 ahjo.1 | kaiku.1" && d.model.commits == 4);
}

TEST ("ui", "Escape puts everything back, also when the pedal came from the shelf")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Desk d;
    d.set (board ({ { T::Routa, 1 }, { T::Ahjo, 1 } }, { { T::Kaiku, 1 } }));
    d.grab (d.nameOf (0));
    d.drag (d.nameOf (3));
    CHECK (d.view.keyPressed (escape) && ! d.view.isDragging());
    d.drag (d.nameOf (2)); // the button is still down, and the hand never quite still
    CHECK (! d.view.isDragging());
    d.let();
    CHECK (d.order() == "routa.1 ahjo.1 | kaiku.1" && d.model.commits == 0);
    CHECK (d.view.tileAt (0)->getBounds().getCentre() == d.view.placeCentre (0));
    d.carry (0, 1);
    CHECK (d.order() == "ahjo.1 routa.1 | kaiku.1" && d.view.keyPressed (ctrl ('z'))); // the next press works again
    d.model.commits = 0;

    d.grab (d.card (T::Usva));
    d.drag (d.nameOf (1));
    CHECK (d.view.landing() == 1);
    CHECK (d.view.keyPressed (escape));
    d.drag (d.nameOf (2));
    d.let();
    CHECK (d.order() == "routa.1 ahjo.1 | kaiku.1" && d.model.commits == 0 && d.view.tileOf ({ T::Usva, 1 }) == nullptr);
}

TEST ("ui", "from the shelf and back, both copies, and no third")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Desk d;
    d.grab (d.card (T::Halla));
    d.drag (d.nameOf (0));
    d.let();
    CHECK (d.order() == "halla.1 |");
    d.grab (d.card (T::Halla));
    d.drag (d.nameOf (2));
    d.let();
    CHECK (d.order() == "halla.1 | halla.2");
    d.grab (d.card (T::Halla));
    d.drag (d.nameOf (1));
    CHECK (! d.view.isDragging());
    d.let();
    CHECK (d.order() == "halla.1 | halla.2" && d.model.commits == 2);
    d.grab (d.nameOf (0));
    d.drag (d.card (T::Napa)); // anywhere on the shelf will do
    CHECK (d.view.isDragging() && d.view.landing() == -1);
    d.let();
    CHECK (d.order() == "| halla.2" && d.model.commits == 3);
    d.doubleClick (d.view.shelfCard (T::Halla));
    CHECK (d.order() == "halla.1 | halla.2");
    d.doubleClick (d.view.shelfCard (T::Usva)); // a reverb goes to the end by itself, a gate to the start
    d.doubleClick (d.view.shelfCard (T::Routa));
    CHECK (d.order() == "routa.1 halla.1 | halla.2 usva.1");
    d.grab (d.card (T::Paine));
    d.drag (d.card (T::Paine) + Point<int> (40, -10));
    d.let();
    CHECK (d.order() == "routa.1 halla.1 | halla.2 usva.1"); // never left the shelf
}

TEST ("ui", "a thirteenth pedal is refused, and a full board can still be moved about")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Desk d;
    CHECK (d.set (fullBoard()));
    const auto before = d.order();
    d.grab (d.card (T::Usva));
    d.drag (d.nameOf (4));
    CHECK (d.view.isDragging() && d.view.landing() == -1 && d.view.message().contains ("full"));
    d.let();
    CHECK (d.order() == before && d.model.commits == 0 && d.view.tileOf ({ T::Usva, 1 }) == nullptr);
    d.doubleClick (d.view.shelfCard (T::Usva));
    CHECK (d.order() == before && d.model.commits == 0);
    d.carry (0, 12);
    CHECK (d.model.order (BoardKind::Guitar).count == 12 && d.order().ends_with ("napa.1 routa.1") && d.model.commits == 1);
}

TEST ("ui", "undo and redo, by key and by button")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Desk d;
    d.set (board ({ { T::Routa, 1 }, { T::Ahjo, 1 } }));
    d.carry (0, 1);
    d.carry (1, 2);
    CHECK (d.order() == "ahjo.1 | routa.1");
    CHECK (d.view.keyPressed (ctrl ('z')) && d.order() == "ahjo.1 routa.1 |");
    CHECK (d.view.keyPressed (ctrl ('z')) && d.order() == "routa.1 ahjo.1 |");
    CHECK (d.view.keyPressed (ctrl ('y')) && d.order() == "ahjo.1 routa.1 |");
    CHECK (d.view.keyPressed ({ 'z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0 }) && d.order() == "ahjo.1 | routa.1");
    d.settle();
    CHECK (d.view.tileAt (2) == d.view.tileOf ({ T::Routa, 1 }) && d.view.tileAt (2)->getBounds().getCentre() == d.view.placeCentre (2));
    d.grab (d.nameOf (0));
    d.drag (d.nameOf (2));
    CHECK (d.view.keyPressed (ctrl ('z')) && d.order() == "ahjo.1 | routa.1"); // not while a pedal is in the hand
    CHECK (d.view.keyPressed (escape));
    d.model.undo(); // somebody else, a preset for instance
    d.model.dispatchPendingMessages();
    d.settle();
    CHECK (d.view.tileAt (1) == d.view.tileOf ({ T::Routa, 1 }) && d.view.tileAt (1)->getBounds().getCentre() == d.view.placeCentre (1));
}

TEST ("ui", "everything by keyboard: choose, move, across the amp, away, back, on and off")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Desk d;
    d.set (board ({ { T::Routa, 1 }, { T::Pakkanen, 1 }, { T::Ahjo, 1 } }, { { T::Kaiku, 1 } }));
    auto& v = d.view;
    CHECK (v.keyPressed (right) && v.chosenPlace() == 0);
    CHECK (v.keyPressed (left) && v.chosenPlace() == 0);
    CHECK (v.keyPressed (right) && v.keyPressed (right) && v.chosenPlace() == 2);
    CHECK (v.keyPressed (ctrl (KeyPress::rightKey)) && d.order() == "routa.1 pakkanen.1 | ahjo.1 kaiku.1" && v.chosenPlace() == 3);
    CHECK (v.keyPressed (ctrl (KeyPress::rightKey)) && v.keyPressed (ctrl (KeyPress::rightKey)) && d.order() == "routa.1 pakkanen.1 | kaiku.1 ahjo.1" && v.chosenPlace() == 4);
    for (int i = 0; i < 4; ++i) v.keyPressed (ctrl (KeyPress::leftKey));
    CHECK (d.order() == "ahjo.1 routa.1 pakkanen.1 | kaiku.1" && v.chosenPlace() == 0);
    auto* on = d.model.parameters().getParameter ("ped_ahjo_1_on");
    CHECK (on->getValue() > 0.5f && v.keyPressed (enter) && on->getValue() < 0.5f && v.keyPressed (enter) && on->getValue() > 0.5f);
    CHECK (v.keyPressed (remove_) && d.order() == "routa.1 pakkanen.1 | kaiku.1" && v.chosenPlace() == 0); // the next one is chosen
    CHECK (v.keyPressed (down) && v.chosenPlace() == -1); // there is no second row, so this is the shelf
    const int commits = d.model.commits;
    CHECK (v.keyPressed (right) && v.keyPressed (enter));
    CHECK (d.model.commits == commits + 1 && d.model.order (BoardKind::Guitar).count == 4);
    CHECK (v.keyPressed (up) && v.chosenPlace() >= 0);
    CHECK (v.keyPressed (ctrl ('z')) && d.order() == "routa.1 pakkanen.1 | kaiku.1");

    d.set (fullBoard()); // two rows
    v.choose (1);
    CHECK (v.keyPressed (down) && v.chosenPlace() == 8);
    CHECK (v.keyPressed (up) && v.chosenPlace() == 1);
    CHECK (v.keyPressed (ctrl (KeyPress::downKey)) && v.chosenPlace() == 8);
    CHECK (! v.keyPressed (KeyPress (KeyPress::spaceKey))); // the host's
}

TEST ("ui", "two boards, and a pedal that changes sides")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Desk d;
    d.set (board ({ { T::Routa, 1 }, { T::Halla, 1 }, { T::Halla, 2 } }));
    d.view.showBoard (BoardKind::Bass);
    d.settle();
    CHECK (d.view.tileAt (0) != nullptr && ! d.view.tileAt (0)->pedal); // the rig alone
    d.grab (d.card (T::Paine));
    d.drag (d.nameOf (0));
    d.let();
    CHECK (d.order (BoardKind::Bass) == "paine.1 |" && d.order() == "routa.1 halla.1 halla.2 |");
    d.grab (d.card (T::Halla)); // both copies are on the guitar board, so one comes over
    d.drag (d.nameOf (2));
    d.let();
    CHECK (d.order (BoardKind::Bass) == "paine.1 | halla.1" && d.order() == "routa.1 halla.2 |");
    CHECK (d.view.keyPressed (ctrl ('z')) && d.order (BoardKind::Bass) == "paine.1 |" && d.order() == "routa.1 halla.1 halla.2 |");
    d.view.showBoard (BoardKind::Guitar);
    CHECK (d.view.tileOf ({ T::Halla, 1 }) != nullptr && d.view.tileOf ({ T::Paine, 1 }) == nullptr);

    Desk effect (false);
    effect.view.showBoard (BoardKind::Bass);
    CHECK (effect.view.board() == BoardKind::Guitar);
}

TEST ("ui", "a knob: drag, fine drag, wheel, keys and double click")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Desk d;
    d.set (board ({ { T::Pakkanen, 1 } }));
    auto& tile = *d.view.tileOf ({ T::Pakkanen, 1 });
    auto& knob = *tile.knobs()[0];
    auto& p = knob.parameter();
    const float def = p.getDefaultValue();
    CHECK (tile.knobs().size() == 4 && tile.modeSwitch() != nullptr && tile.lamp() != nullptr);
    const auto centre = d.view.getLocalPoint (&knob, knob.getLocalBounds().getCentre());
    d.grab (centre);
    CHECK (d.held == &knob);
    d.drag (centre.translated (0, -60));
    d.let();
    CHECK_NEAR ("60 pixels up", p.getValue() - def, 0.3, 0.001);
    CHECK (! d.view.isDragging() && d.order() == "pakkanen.1 |");

    d.grab (centre);
    const auto shift = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
    knob.mouseDrag (d.event (knob, centre.translated (0, 60), shift));
    d.let();
    CHECK_NEAR ("60 pixels down, held fine", p.getValue() - def, 0.27, 0.001);
    knob.mouseDoubleClick (d.event (knob, centre));
    CHECK_NEAR ("after a double click", p.getValue(), def, 1e-6);
    knob.mouseWheelMove (d.event (knob, centre, {}), { 0, 0.4f, false, false, false });
    CHECK_NEAR ("a notch of the wheel", p.getValue() - def, 0.02, 1e-4);
    knob.mouseWheelMove (d.event (knob, centre, juce::ModifierKeys::shiftModifier), { 0, -0.4f, false, false, false });
    CHECK_NEAR ("a fine notch back", p.getValue() - def, 0.018, 1e-4);
    knob.reset();
    CHECK (knob.keyPressed (up) && ! knob.keyPressed (enter));
    CHECK_NEAR ("an arrow key", p.getValue() - def, 0.05, 1e-4);
    knob.keyPressed (KeyPress (KeyPress::endKey));
    CHECK (ui::shownValue (p, 1.0) == "10" && ui::shownValue (p, 0.55) == "5.5" && ui::shownValue (p, 0.0) == "0.0" && knob.getTextFromValue (knob.getValue()) == "10");

    ui::LevelBar bar (p);
    d.view.addAndMakeVisible (bar);
    bar.setBounds (400, 200, 260, 28);
    p.setValueNotifyingHost (0.5f);
    const auto middle = bar.getPosition() + bar.track().getCentre().roundToInt();
    d.grab (middle);
    CHECK (d.held == &bar);
    d.drag (middle.translated (-36, 0));
    d.let();
    CHECK_NEAR ("the handle of a level bar stays under the finger", (0.5 - p.getValue()) * bar.track().getWidth(), 36.0, 0.6);

    auto* mode = d.model.parameters().getParameter ("ped_pakkanen_1_mode");
    tile.modeSwitch()->clicked();
    CHECK (mode->getValue() > 0.5f && tile.modeSwitch()->mode() == 1 && tile.modeSwitch()->getTitle() == "Pakkanen mode: Bite");
    tile.modeSwitch()->clicked();
    CHECK (mode->getValue() < 0.5f && tile.modeSwitch()->mode() == 0);
}

TEST ("ui", "every pedal has its knobs, its switch and a name for a screen reader")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Desk d;
    int outside = 0;
    for (int from = 0; from < tkt::kNumPedalTypes; from += 7)
    {
        BoardOrder o;
        for (int i = 0; i < 7; ++i) o.pedals[static_cast<std::size_t> (o.count++)] = { static_cast<T> (from + i), 2 };
        d.set (o);
        for (int i = 0; i < 7; ++i)
        {
            auto& tile = *d.view.tileOf (o.pedals[static_cast<std::size_t> (i)]);
            const auto& info = tkt::pedalInfo (tile.pedal->type);
            CHECK (static_cast<int> (tile.knobs().size()) == info.numKnobs && (tile.modeSwitch() != nullptr) == (info.numModes > 1));
            CHECK (tile.getTitle() == ui::text (info.name) + " 2" && tile.getDescription().contains (", after the amp"));
            for (auto* c : tile.getChildren())
            {
                outside += ! tile.getLocalBounds().contains (c->getBounds()) || c->getWidth() < 24 || c->getHeight() < 24;
                for (auto* other : tile.getChildren()) outside += c != other && c->getBounds().intersects (other->getBounds());
                CHECK (c->getTitle().startsWith (ui::text (info.name) + " 2 "));
            }
        }
    }
    CHECK_NEAR ("controls that overlap or stick out", outside, 0, 0);
}

TEST ("ui", "the window opens at every size, and tells what it costs to draw")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor processor;
    const std::unique_ptr<juce::AudioProcessorEditor> plain (processor.createEditorAndMakeActive());
    auto* own = dynamic_cast<ui::Window*> (plain.get());
    CHECK (own != nullptr);
    if (own == nullptr) return;
    CHECK (own->getWidth() >= 900 && own->getHeight() >= 560);

    ui::MemoryBoards model (isInstrument);
    {
        ui::Window window (processor, model);
        model.setOrder (BoardKind::Guitar, board ({ { T::Routa, 1 }, { T::Paine, 1 }, { T::Pakkanen, 1 }, { T::Ahjo, 1 } }, { { T::Revontuli, 1 }, { T::Kaiku, 1 }, { T::Usva, 1 } }));
        model.dispatchPendingMessages();
        const auto settle = [&] { for (int i = 0; i < 200; ++i) window.pedals().advance (1.0 / 60.0); };
        const std::string kind = isInstrument ? "instrument" : "effect";
        for (const auto& [w, h, name] : { std::tuple { ui::Window::width, ui::Window::height, "100" }, { 900, 565, "75" }, { ui::Window::width * 2, ui::Window::height * 2, "200" }, { 1900, 760, "wide" } })
        {
            window.setSize (w, h);
            settle();
            CHECK (std::abs (window.zoom() - juce::jmin (static_cast<float> (w) / ui::Window::width, static_cast<float> (h) / ui::Window::height)) < 1e-4f);
            for (int place = 0; place < 8; ++place)
                CHECK (window.getLocalBounds().contains (window.getLocalArea (window.pedals().tileAt (place), window.pedals().tileAt (place)->getLocalBounds()).reduced (1)));
            picture (window, kind + "-pedals-" + name, 1);
        }
        window.setSize (ui::Window::width, ui::Window::height);
        window.show (ui::Window::View::Mix);
        picture (window, kind + "-mix", 1);
        if (isInstrument)
        {
            window.show (ui::Window::View::Play);
            picture (window, kind + "-play", 1);
        }
        window.show (ui::Window::View::Pedals);
    }

    // A full board, drawn by the processor alone. A screen's own drawing is faster.
    Desk d;
    d.set (fullBoard());
    d.view.choose (5);
    d.view.keyPressed (enter); // off
    d.view.choose (3);
    picture (d.view, "full-board", 1);
    for (const float scale : { 1.0f, 2.0f })
    {
        juce::Image image (juce::Image::ARGB, juce::roundToInt (scale * static_cast<float> (d.view.getWidth())), juce::roundToInt (scale * static_cast<float> (d.view.getHeight())), true, juce::SoftwareImageType());
        const auto cost = [&] (juce::Rectangle<int> dirty)
        {
            juce::Graphics warm (image);
            double best = 1e9;
            for (int i = 0; i < 12; ++i)
            {
                juce::Graphics g (image);
                g.addTransform (juce::AffineTransform::scale (scale));
                g.reduceClipRegion (dirty);
                const auto start = juce::Time::getMillisecondCounterHiRes();
                d.view.paintEntireComponent (g, true);
                best = juce::jmin (best, juce::Time::getMillisecondCounterHiRes() - start);
            }
            return best;
        };
        auto& tile = *d.view.tileAt (3);
        auto& knob = *dynamic_cast<ui::PedalTile&> (tile).knobs()[0];
        std::cout << "    at " << 100 * scale << " %: the whole board " << cost (d.view.getLocalBounds()) << " ms, one pedal " << cost (tile.getBounds())
                  << " ms, one knob " << cost (d.view.getLocalArea (&knob, knob.getLocalBounds())) << " ms\n";
    }

    // While a pedal is dragged across it: only what moved is drawn again.
    d.grab (d.nameOf (0));
    d.drag (d.nameOf (3), 6);
    picture (d.view, "dragging", 1);
    d.drag (d.card (T::Paine), 6);
    picture (d.view, "to-the-shelf", 1);
    d.view.keyPressed (escape);
}
