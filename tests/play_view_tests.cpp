#include "Test.h"
#include <PluginProcessor.h>
#include <Window.h>
#include <algorithm>
#include <chrono>
#include <utility>

// The Play view without a screen: the whole instrument behind it, a hand on its strings, and what the strings got.

using juce::KeyPress;
using juce::Point;
using tkt::Part;
using ui::InstrumentKind;

namespace {

/** What the strings of the first guitar and of the bass got, on its way to the picture. */
struct Listener final : tkt::PerformanceObserver
{
    struct Got { Part part; std::int64_t time; tkt::Stroke stroke; };
    explicit Listener (Playing& p) : next (p) {}
    void played (Part p, std::int64_t t, const tkt::Stroke& s) noexcept override
    {
        next.played (p, t, s);
        rings (p, s.string) = true;
        if (p == Part::GuitarLeft || p == Part::Bass) strokes.push_back ({ p, t, s });
    }
    void released (Part p, std::int64_t t, const tkt::Release& r) noexcept override { next.released (p, t, r); rings (p, r.string) = false; }
    void bent (Part p, std::int64_t t, const tkt::Bend& b) noexcept override { next.bent (p, t, b); }
    void silenced() noexcept override { next.silenced(); ringing = {}; now = 0; }

    bool& rings (Part p, int s) noexcept { return ringing[static_cast<std::size_t> (p)][static_cast<std::size_t> (s)]; }
    int count() const
    {
        int n = 0;
        for (const auto& part : ringing) n += static_cast<int> (std::count (part.begin(), part.end(), true));
        return n;
    }

    Playing& next;
    std::int64_t now = 0; ///< in samples, as the times of the strokes
    std::vector<Got> strokes;
    std::array<std::array<bool, tkt::kMaxStrings>, tkt::kNumParts> ringing {};
};

struct Room
{
    static constexpr int block = 480; ///< 10 ms, as events are told in whole ones
    static constexpr double rate = 48000;

    explicit Room (int seed = 1) : listener (p.playing())
    {
        // The same takes in every run.
        juce::MemoryBlock state;
        p.getStateInformation (state);
        auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), static_cast<int> (state.getSize()));
        xml->setAttribute ("seed", seed);
        juce::AudioProcessor::copyXmlToBinary (*xml, state);
        p.setStateInformation (state.getData(), static_cast<int> (state.getSize()));

        p.engine().setObserver (&listener);
        listener.strokes.reserve (100000);
        p.setRateAndBufferSizeDetails (rate, block);
        p.prepareToPlay (rate, block);
        openWindow();
    }
    ~Room() { p.engine().setObserver (&p.playing()); }

    void openWindow()
    {
        view = std::make_unique<ui::PlayView> (p, *p.parts().play);
        view->setLookAndFeel (&look);
        view->buttonIsDown = [this] { return down; };
        view->setVisible (true);
        view->setBounds (0, 0, 1180, 692);
        run (0.01);
    }
    ui::InstrumentStage& stage() { return view->stage(); }

    /** One block, and nobody looks. */
    void play()
    {
        p.processBlock (audio, midi);
        midi.clear();
        listener.now += block;
        clock += block / rate;
        loudest = juce::jmax (loudest, audio.getMagnitude (0, block));
    }
    /** The host plays on and the window follows it. */
    void run (double seconds)
    {
        for (double t = 0; t < seconds; t += block / rate)
        {
            play();
            view->advance (block / rate);
        }
    }
    void send (const juce::MidiMessage& m) { midi.addEvent (m, 0); }

    // One finger on the glass, in the view's own units. Time goes on with the host's.
    juce::MouseEvent event (Point<float> at, juce::ModifierKeys mods) const
    {
        const auto time = juce::Time (1000000000000 + juce::roundToInt (clock * 1000.0));
        auto* c = &view->stage();
        return { juce::Desktop::getInstance().getMainMouseSource(), at, mods, juce::MouseInputSource::defaultPressure, 0, 0, 0, 0, c, c, time, went, time, 1, at != went };
    }
    juce::ModifierKeys mods() const { return { juce::ModifierKeys::leftButtonModifier | (shift ? juce::ModifierKeys::shiftModifier : 0) }; }
    void press (Point<float> at) { hand = went = at; down = true; stage().mouseDown (event (at, mods())); }
    void move (Point<float> to, double seconds)
    {
        const auto from = hand;
        const int steps = juce::jmax (1, juce::roundToInt (seconds * rate / block));
        for (int i = 1; i <= steps; ++i)
        {
            clock += seconds / steps - block / rate;
            hand = from + (to - from) * (static_cast<float> (i) / static_cast<float> (steps));
            run (0.5 * block / rate);
            stage().mouseDrag (event (hand, mods()));
        }
    }
    void release() { down = false; stage().mouseUp (event (hand, mods())); }
    void click (Point<float> at) { press (at); run (0.03); release(); }
    bool key (int code, bool shifted = false) { return stage().keyPressed (KeyPress (code, shifted ? juce::ModifierKeys::shiftModifier : 0, 0)); }

    /** Beside the strings on the side of the lowest one or the highest, at this place along them. */
    Point<float> beside (bool low, float mm) { return stage().toScreen ({ mm, (low ? 1.0f : -1.0f) * (stage().instrument().half (mm) + 4.0f) }); }
    float pick() { return stage().instrument().scale - 60.0f; }

    float valueOf (const char* id) const
    {
        for (auto* each : p.getParameters())
            if (auto* own = dynamic_cast<juce::RangedAudioParameter*> (each); own != nullptr && own->paramID == id) return own->convertFrom0to1 (own->getValue());
        return -1;
    }
    void set (const char* id, float v)
    {
        for (auto* each : p.getParameters())
            if (auto* own = dynamic_cast<juce::RangedAudioParameter*> (each); own != nullptr && own->paramID == id) own->setValueNotifyingHost (own->convertTo0to1 (v));
    }
    /** "0:3 1:5 2:5", string and fret in the order they were struck since the last time. The strings of one strum are
        told in its direction: a take is up to 12 ms late on each, and may change the order of a quick one. */
    std::string struck (Part part = Part::GuitarLeft)
    {
        std::vector<Listener::Got> got;
        for (const auto& g : std::exchange (listener.strokes, {}))
            if (g.part == part) got.push_back (g);
        for (std::size_t i = 0, j = 0; i < got.size(); i = j)
        {
            const bool up = got[i].stroke.up;
            for (j = i + 1; j < got.size() && got[j].stroke.up == up && got[j].time - got[j - 1].time < 48 * 40; ++j) {}
            std::sort (got.begin() + static_cast<std::ptrdiff_t> (i), got.begin() + static_cast<std::ptrdiff_t> (j),
                       [up] (const auto& a, const auto& b) { return up ? a.stroke.string > b.stroke.string : a.stroke.string < b.stroke.string; });
        }
        std::string s;
        for (const auto& g : got) s += (s.empty() ? "" : " ") + std::to_string (g.stroke.string) + ":" + std::to_string (g.stroke.fret);
        return s;
    }

    const juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor p;
    Listener listener;
    ui::LookAndFeel look;
    std::unique_ptr<ui::PlayView> view;
    juce::AudioBuffer<float> audio { 2, block };
    juce::MidiBuffer midi;
    double clock = 0;
    float loudest = 0;
    Point<float> hand, went;
    bool down = false, shift = false;
};

juce::File folder() { return juce::SystemStats::getEnvironmentVariable ("TKT_UI_PICTURES", {}); }

/** Into the folder named by TKT_UI_PICTURES, for a person to look at. */
void picture (juce::Component& c, const std::string& name, float scale)
{
    if (folder() == juce::File()) return;
    const auto image = c.createComponentSnapshot (c.getLocalBounds(), false, scale, juce::SoftwareImageType());
    const auto file = folder().getChildFile (name + ".png");
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat().writeImageToStream (image, out);
}

double milliseconds (const std::function<void()>& f)
{
    const auto from = std::chrono::steady_clock::now();
    f();
    return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - from).count();
}

} // namespace

//============================================================================== the hand
TEST ("playview", "a drag across the strings is a strum: the chord, in the direction of the hand and as fast as it")
{
    Room r;
    const auto across = [&] (bool fromLow, double seconds)
    {
        r.press (r.beside (fromLow, r.pick()));
        r.move (r.beside (! fromLow, r.pick()), seconds);
        r.release();
        r.run (0.1);
        const auto got = r.listener.strokes;
        const auto text = r.struck();
        CHECK (text == (fromLow ? "0:0 1:2 2:2" : "2:2 1:2 0:0")); // C#5
        CHECK (r.struck (Part::Bass).empty());
        for (const auto& g : got) CHECK (g.stroke.up == ! fromLow);
        for (std::size_t i = 1; i < got.size() && seconds > 1; ++i) CHECK (got[i].stroke.string < got[i - 1].stroke.string); // slow enough to hear the order
        return got.empty() ? std::pair { 0.0f, 0.0 } : std::pair { got.front().stroke.velocity, static_cast<double> (got.back().time - got.front().time) / 48.0 };
    };
    const auto fast = across (true, 0.05), slow = across (false, 1.5), middle = across (true, 0.3);
    std::cout << "    force and ms from the first string to the last: " << fast.first << ", " << fast.second << " in 50 ms; "
              << middle.first << ", " << middle.second << " in 300 ms; " << slow.first << ", " << slow.second << " in 1.5 s\n";
    CHECK (fast.first > middle.first && middle.first > slow.first && slow.first > 0.5f);
    CHECK (fast.second < middle.second && middle.second < slow.second);

    // There and back without letting go, and a rest on the way: one strum for each movement.
    r.press (r.beside (true, r.pick()));
    r.move (r.beside (false, r.pick()), 0.1);
    r.move (r.beside (true, r.pick()), 0.1);
    r.run (0.1);
    CHECK (r.struck() == "0:0 1:2 2:2 2:2 1:2 0:0");
    r.move (r.beside (false, r.pick()).withY (r.stage().placeOf (4, 0).y), 0.1);
    r.run (0.3);
    r.move (r.beside (false, r.pick()), 0.1);
    r.run (0.1);
    CHECK (r.struck() == "0:0 1:2 2:2 0:0 1:2 2:2");
    r.release();
}

TEST ("playview", "one rule: a click strikes one string, and from the next string on it is a strum")
{
    Room r;
    auto& stage = r.stage();
    const auto on = [&] (int string, float mm) { return stage.toScreen ({ mm, stage.instrument().stringY (string, mm) }); };

    r.click (on (4, r.pick()));
    CHECK (r.struck() == "4:0");

    // Along the string, and trembling on it, it stays that one stroke.
    r.press (on (4, r.pick()));
    r.move (on (4, 200), 0.2);
    for (int i = 0; i < 10; ++i) r.move (on (4, 200).translated (0, i % 2 == 0 ? 2.0f : -2.0f), 0.01);
    r.run (0.05);
    CHECK (r.struck() == "4:0");
    // Over the next one, also on the board, it becomes the chord.
    r.move (on (5, 200).translated (0, -2), 0.05);
    r.run (0.1);
    CHECK (r.struck() == "0:0 1:2 2:2");
    r.release();

    // Off the lowest string and away from the others there is nothing to strum.
    r.press (on (0, r.pick()));
    r.move (on (0, r.pick()).translated (0, 60), 0.1);
    r.release();
    r.run (0.1);
    CHECK (r.struck() == "0:0");
    // Neither behind the bridge nor on the head.
    for (const float mm : { stage.instrument().scale + 40.0f, -60.0f })
    {
        r.press (r.beside (true, mm));
        r.move (r.beside (false, mm), 0.1);
        r.release();
    }
    r.run (0.1);
    CHECK (r.struck().empty());

    // A click beside them lays the hand on what the window has struck.
    r.click (on (3, r.pick()));
    r.run (0.2);
    CHECK (r.listener.rings (Part::GuitarLeft, 3));
    r.click (r.beside (true, r.pick()).translated (0, 30));
    r.run (0.05);
    CHECK (! r.listener.rings (Part::GuitarLeft, 3));
}

TEST ("playview", "a click on a fret strikes that note, on every string and fret of both instruments")
{
    Room r;
    for (const auto kind : { InstrumentKind::Rhythm, InstrumentKind::FingerBass })
    {
        r.view->choice().choose (kind);
        r.run (0.02);
        const auto part = ui::isBass (kind) ? Part::Bass : Part::GuitarLeft;
        int wrong = 0;
        for (int s = 0; s < r.stage().instrument().strings; ++s)
            for (int fret = 1; fret <= 24; ++fret)
            {
                r.press (r.stage().placeOf (s, static_cast<float> (fret)));
                r.run (0.02);
                r.release();
                wrong += r.struck (part) != std::to_string (s) + ":" + std::to_string (fret);
                wrong += r.stage().strings().finger (s) < static_cast<float> (fret) - 0.01f || r.stage().strings().finger (s) > static_cast<float> (fret) + 0.01f || ! r.stage().strings().isLit (s);
            }
        CHECK_NEAR (std::string (r.stage().instrument().name) + ", notes that were not the one under the mouse", wrong, 0, 0);
    }
}

TEST ("playview", "the place of the hand is the place of the pick: near the bridge is brighter")
{
    Room r;
    const auto position = [&] (float mm)
    {
        r.click (r.stage().toScreen ({ mm, r.stage().instrument().stringY (4, mm) }));
        r.run (0.05);
        const float p = r.listener.strokes.empty() ? -1.0f : r.listener.strokes.back().stroke.position;
        r.struck();
        return p;
    };
    const auto& i = r.stage().instrument();
    const float bridge = position (i.scale - 8), middle = position ((i.scale + i.boardEnd()) * 0.5f), neck = position (i.boardEnd() + 5);
    std::cout << "    " << bridge << " at the bridge, " << middle << " in the middle, " << neck << " at the neck\n";
    CHECK (bridge < 0.15f && middle > 0.4f && middle < 0.6f && neck > 0.9f);
    // On the board the finger says nothing of it, and the knob holds.
    r.set ("pick_position", 0.7f);
    CHECK_NEAR ("on a fret, with the knob at 0.7", position (200), 0.7, 0.06);

    r.press (r.beside (true, i.scale - 8));
    r.move (r.beside (false, i.scale - 8), 0.1);
    r.release();
    r.run (0.1);
    CHECK (r.listener.strokes.size() == 3);
    for (const auto& g : r.listener.strokes) CHECK (g.stroke.position < 0.15f);
}

TEST ("playview", "the palm: a held Shift, or the switch, as tight as its knob says")
{
    Room r;
    const auto palm = [&] (bool strums)
    {
        if (strums)
        {
            r.press (r.beside (true, r.pick()));
            r.move (r.beside (false, r.pick()), 0.1);
            r.release();
        }
        else
            r.click (r.stage().placeOf (2, 5));
        r.run (0.1);
        float least = 2, most = -1;
        for (const auto& g : r.listener.strokes) { least = juce::jmin (least, g.stroke.palm); most = juce::jmax (most, g.stroke.palm); }
        CHECK (juce::approximatelyEqual (least, most));
        r.struck();
        return most;
    };
    for (const bool strums : { false, true })
    {
        CHECK_NEAR (strums ? "strum, open" : "click, open", palm (strums), 0, 1e-6);
        r.shift = true;
        CHECK_NEAR ("with Shift", palm (strums), 1, 1e-6);
        r.set ("palm_depth", 0.4f);
        CHECK_NEAR ("with the knob at 4", palm (strums), 0.4, 1e-5);
        r.shift = false;
        CHECK_NEAR ("without", palm (strums), 0, 1e-6);
        r.view->palmSwitch().setToggleState (true, juce::sendNotificationSync);
        CHECK (r.stage().isMuted());
        CHECK_NEAR ("with the switch", palm (strums), 0.4, 1e-5);
        r.view->palmSwitch().setToggleState (false, juce::sendNotificationSync);
        CHECK (! r.stage().isMuted());
        r.set ("palm_depth", 1);
    }
}

TEST ("playview", "the same strum strikes the same from the mouse, a controller and a riff")
{
    Room mouse, wheel, riff;
    juce::MemoryBlock state;
    mouse.p.getStateInformation (state); // the same seed: the same performance
    for (auto* r : { &wheel, &riff }) r->p.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    for (auto* r : { &mouse, &wheel, &riff })
    {
        r->p.reset();
        r->run (0.2);
    }
    const auto bare = [] (Room& r)
    {
        auto got = r.listener.strokes;
        r.struck();
        return got;
    };
    float mostForce = 0, mostTime = 0, leastForce = 1, riffForce = 0;
    int strums = 0;
    for (const double seconds : { 0.08, 0.2, 0.6, 1.6 })
        for (const bool down : { true, false })
        {
            // The mouse begins beside the strings, and the controller at its end: the same way in the same time.
            constexpr float beside = 0.08f, way = 1.0f + 2 * beside;
            const auto& i = mouse.stage().instrument();
            const float mm = i.scale - 0.2f * (i.scale - i.boardEnd()); // where the knob is
            const auto at = [&] (float place) { return mouse.stage().toScreen ({ mm, (0.5f - place) * 8.0f * i.spacing (mm) }); };
            const int steps = juce::roundToInt (seconds * 100);
            mouse.press (at (down ? -beside : 1 + beside));
            for (const float place : { down ? 0.001f : 0.999f, down ? 0.0f : 1.0f }) // so that it is known when it was there
                wheel.p.engine().strumWheel (0, place);
            for (auto* r : { &mouse, &wheel }) r->run (0.01);
            for (int n = 1; n <= steps; ++n)
            {
                const float gone = static_cast<float> (n) / static_cast<float> (steps);
                mouse.hand = at (down ? -beside + way * gone : 1 + beside - way * gone);
                mouse.stage().mouseDrag (mouse.event (mouse.hand, mouse.mods()));
                wheel.p.engine().strumWheel (0, juce::jlimit (0.0f, 1.0f, down ? way * gone : 1 - way * gone));
                for (auto* r : { &mouse, &wheel }) r->run (0.01);
            }
            mouse.release();
            for (auto* r : { &mouse, &wheel }) r->run (0.3);
            const auto a = bare (mouse), b = bare (wheel);
            CHECK (a.size() == 3 && b.size() == 3);
            if (a.size() != 3 || b.size() != 3) continue;
            ++strums;
            for (std::size_t n = 0; n < 3; ++n)
            {
                const auto &x = a[n].stroke, &y = b[n].stroke;
                CHECK (x.string == y.string && x.fret == y.fret && x.up == y.up && x.art == y.art && x.up == ! down);
                CHECK (std::abs (x.palm - y.palm) < 1e-5f && std::abs (x.position - y.position) < 2e-3f);
                mostForce = juce::jmax (mostForce, std::abs (x.velocity - y.velocity));
                leastForce = juce::jmin (leastForce, x.velocity);
                mostTime = juce::jmax (mostTime, static_cast<float> (std::abs ((a[n].time - a[0].time) - (b[n].time - b[0].time))) / 48.0f);
            }

            // Written down as a riff, with the force that came from the hand's speed. An accent goes from 0.5 to 1.
            const double perSecond = static_cast<double> (way) / seconds;
            const auto speed = static_cast<float> (juce::jlimit (0.0, 1.0, (std::log10 (perSecond) + 0.5) / 1.5));
            const double gap = 0.022 - 0.019 * speed;
            std::string rows;
            std::vector<tkt::TextError> errors;
            for (int n = 0; n < 3; ++n)
            {
                const int string = down ? n : 2 - n, tick = juce::roundToInt (static_cast<double> (n) * gap * 1920.0); // 960 to a quarter, 120 to the minute
                rows += "1.1." + std::to_string (tick) + " " + std::to_string (9 - string) + " " + (string == 0 ? "0" : "2") + (down ? " d" : " u") + " 0 1 " + juce::String (2 * ui::StrumTurn::force (speed) - 1, 3).toStdString() + "\n";
            }
            const auto written = tkt::parseRiff ("format: 1\nname: T\ntype: riff\nbpm: 120\nmeter: 4/4\nbars: 1\ntuning: standard\nroot: C#1\n\n" + rows, errors);
            CHECK (written.has_value());
            if (! written) continue;
            riff.p.engine().setRiff (&*written);
            riff.p.hands().holdRiff (true);
            riff.run (0.4);
            riff.p.hands().holdRiff (false);
            riff.run (0.3);
            const auto c = bare (riff);
            CHECK (c.size() == 3);
            for (std::size_t n = 0; n < c.size() && n < 3; ++n)
            {
                CHECK (c[n].stroke.string == a[n].stroke.string && c[n].stroke.fret == a[n].stroke.fret && c[n].stroke.up == a[n].stroke.up);
                riffForce = juce::jmax (riffForce, std::abs (c[n].stroke.velocity - a[n].stroke.velocity));
                CHECK (std::abs (static_cast<double> ((c[n].time - c[0].time) - (a[n].time - a[0].time))) / 48.0 < 13.0);
            }
        }
    CHECK (strums == 8);
    CHECK_NEAR ("mouse and controller, largest difference in force", mostForce, 0, 0.01);
    CHECK_NEAR ("largest difference in time from the first string, ms", mostTime, 0, 0.5);
    CHECK_NEAR ("mouse and riff, which is another take of it, in force", riffForce, 0, 0.06);
    std::cout << "    the softest stroke had " << leastForce << "\n";
}

//============================================================================== letting go
TEST ("playview", "what is let go rings on, nothing hangs, and nothing is cut off, however the mouse is lost")
{
    Room r;
    const auto strum = [&] (double held)
    {
        r.listener.strokes.clear();
        r.press (r.beside (true, r.pick()));
        r.move (r.beside (false, r.pick()), 0.08);
        r.run (held);
    };
    /** How long the chord rings after its stroke. */
    const auto rings = [&]
    {
        for (int i = 0; i < 1000 && r.listener.count() > 0; ++i) r.run (0.01);
        CHECK (r.listener.strokes.size() == 3);
        const auto now = static_cast<double> (r.listener.now) / Room::rate;
        for (int s = 0; s < 9; ++s) CHECK (! r.stage().strings().isLit (s));
        return now - static_cast<double> (r.listener.strokes.front().time) / 48000.0;
    };

    strum (0.05);
    r.release();
    CHECK_NEAR ("a quick strum rings, s", rings(), 2.0, 0.06);
    strum (3);
    CHECK (r.listener.count() == 3 * 2); // the two takes
    r.release();
    CHECK_NEAR ("one held for three seconds", rings(), 3.0, 0.15);

    strum (0.05);
    r.view.reset(); // the window closes under the hand
    r.play();
    CHECK (r.listener.count() == 6);
    for (int i = 0; i < 210; ++i) r.play();
    CHECK (r.listener.count() == 0);
    r.openWindow();

    strum (0.05);
    r.view->setVisible (false); // another tab
    CHECK (! r.stage().isHeld());
    r.view->setVisible (true);
    CHECK_NEAR ("the view goes away", rings(), 2.0, 0.06);

    strum (0.05);
    r.down = false; // the button came up where nobody saw it
    r.run (0.3);
    CHECK (! r.stage().isHeld());
    CHECK_NEAR ("the mouse is lost", rings(), 2.0, 0.06);
    r.stage().mouseUp (r.event (r.hand, r.mods())); // it comes after all
    r.run (0.1);
    CHECK (r.listener.count() == 0);

    // It was not lost but only slow: the drag goes on, and strikes nothing by itself.
    r.press (r.beside (true, r.pick()));
    r.down = false;
    r.run (0.4);
    r.down = true;
    r.listener.strokes.clear();
    r.move (r.beside (true, r.pick()).translated (3, 0), 0.02);
    CHECK (r.struck().empty() && r.stage().isHeld());
    r.move (r.beside (false, r.pick()), 0.1);
    r.release();
    r.run (0.1);
    CHECK (r.struck() == "0:0 1:2 2:2");
    r.run (2.5);

    // Far out of the window and back again.
    strum (0);
    r.move ({ 600, -900 }, 0.1);
    r.move ({ 600, 3000 }, 0.1);
    r.release();
    r.run (2.3);
    CHECK (r.listener.count() == 0);

    // One string, let go at once and held.
    for (const double held : { 0.02, 2.7 })
    {
        r.listener.strokes.clear();
        r.press (r.stage().placeOf (5, 7));
        r.run (held);
        CHECK (r.listener.count() == 2);
        r.release();
        double rang = held;
        while (rang < 9 && r.listener.count() > 0) { r.run (0.01); rang += 0.01; }
        CHECK_NEAR ("one string held for " + std::to_string (held) + " s rings, s", rang, juce::jmax (2.0, held), 0.08);
    }
    CHECK (r.loudest > 0.05f && r.loudest < 1.0f);
}

TEST ("playview", "keys and mouse: a strum plays the chord that is held, and it stays with the keys")
{
    Room r;
    r.set ("strum_mode", 1);
    r.run (0.02);
    CHECK (r.view->strumSwitch() != nullptr);
    for (const int note : { 25, 32, 37, 41 }) r.send (juce::MidiMessage::noteOn (1, note, 0.9f)); // C# major, low
    r.run (0.1);
    CHECK (r.struck().empty());
    r.press (r.beside (true, r.pick()));
    r.move (r.beside (false, r.pick()), 0.1);
    r.release();
    r.run (0.2);
    const auto chord = r.struck();
    CHECK (chord == "0:0 1:2 2:2 3:1");
    r.run (2.5);
    CHECK (r.listener.count() == 8); // two seconds end only what is the window's own

    // One string of it, as it is fingered. The key goes on holding it.
    const auto lowest = chord.substr (0, chord.find (' '));
    const int string = lowest[0] - '0';
    const float mm = r.pick();
    r.click (r.stage().toScreen ({ mm, r.stage().instrument().stringY (string, mm) }));
    r.run (0.1);
    CHECK (r.struck() == lowest);
    r.run (2.5);
    CHECK (r.listener.count() == 8);
    // Damping is for what the window struck.
    r.click (r.beside (true, r.pick()).translated (0, 30));
    r.run (0.1);
    CHECK (r.listener.count() == 8);
    for (const int note : { 25, 32, 37, 41 }) r.send (juce::MidiMessage::noteOff (1, note));
    r.run (0.2);
    CHECK (r.listener.count() == 0);

    // A key that comes down on a string that the window lets ring takes it, and holds it for as long as it is down.
    r.set ("strum_mode", 0);
    r.run (0.02);
    r.click (r.stage().placeOf (0, 3));
    r.run (0.1);
    r.send (juce::MidiMessage::noteOn (1, 26, 1.0f));
    r.run (3.0);
    CHECK (r.listener.count() == 2);
    r.send (juce::MidiMessage::noteOff (1, 26));
    r.run (0.2);
    CHECK (r.listener.count() == 0);
}

//============================================================================== the picture
TEST ("playview", "pictures of all six instruments, still and sounding")
{
    if (folder() == juce::File()) return;
    Room r;
    for (int i = 0; i < ui::kNumInstruments; ++i)
    {
        const auto kind = static_cast<InstrumentKind> (i);
        r.view->choice().choose (kind);
        r.run (0.05);
        const std::string name = "play-" + std::to_string (i + 1);
        std::cout << "    " << name << ": " << milliseconds ([&] { picture (*r.view, name + "-still", 2); }) << " ms with the file\n";
        r.view->rootButton (3).triggerClick();
        r.p.playing().setRoot (r.p.playing().tuning (ui::isBass (kind) ? Part::Bass : Part::GuitarLeft).midi[0] + 3);
        r.press (r.beside (true, r.pick()));
        r.move (r.beside (false, r.pick()), 0.06);
        r.run (0.03);
        picture (*r.view, name + "-sounding", 2);
        r.release();
        r.run (2.5);
    }
}
