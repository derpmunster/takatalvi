#include "Test.h"
#include <InstrumentPicture.h>
#include <PluginProcessor.h>
#include <Window.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <iterator>
#include <memory>
#include <set>
#include <string>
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
    void killed (std::int64_t t, bool down) noexcept override { next.killed (t, down); }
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

/** What a host's undo history sees. */
struct History final : juce::AudioProcessorListener
{
    explicit History (juce::AudioProcessor& from) : p (from) { p.addListener (this); }
    ~History() override { p.removeListener (this); }
    void audioProcessorParameterChanged (juce::AudioProcessor*, int i, float) override
    {
        outside += open == 0;
        if (std::find (moved.begin(), moved.end(), i) == moved.end()) moved.push_back (i);
    }
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override { if (open++ == 0) ++gestures; }
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override { --open; }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { dirty += d.nonParameterStateChanged; }
    juce::AudioProcessor& p;
    int open = 0, gestures = 0, outside = 0, dirty = 0;
    std::vector<int> moved;
};

/** Hears what a component asks to have drawn again, as the window would. */
struct Asked final : juce::CachedComponentImage
{
    explicit Asked (juce::RectangleList<int>& a) : area (a) {}
    void paint (juce::Graphics&) override {}
    bool invalidateAll() override { area.add (0, 0, 10000, 10000); return false; }
    bool invalidate (const juce::Rectangle<int>& r) override { area.add (r); return false; }
    void releaseResources() override {}
    juce::RectangleList<int>& area;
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

TEST ("playview", "a string struck twice at nearly the same time is still the window's own")
{
    Room r;
    for (const auto kind : { InstrumentKind::Rhythm, InstrumentKind::DriveBass })
    {
        r.view->choice().choose (kind);
        r.run (0.02);
        for (int strikes = 2; strikes < 5; ++strikes)
        {
            for (int i = 0; i < strikes; ++i)
            {
                r.press (r.stage().placeOf (3, 3));
                if (i % 2 != 0) r.play();
                r.release();
            }
            r.run (0.05);
            CHECK (r.listener.count() > 0);
            r.run (2.1);
            CHECK (r.listener.count() == 0);
        }
    }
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

TEST ("playview", "whoever strums over a string of the window's, it ends in its time, and what others take over stays with them")
{
    Room r;
    const auto pad = [&] (int value) { r.send (juce::MidiMessage::controllerEvent (1, 16, value)); };
    for (const int who : { 0, 1 }) // the strum key, a pad
    {
        r.click (r.stage().placeOf (0, 3));
        r.run (0.5);
        if (who == 0) r.send (juce::MidiMessage::noteOn (1, tkt::Hand::kStrumDown, 1.0f));
        else          pad (127);
        r.run (0.1);
        if (who == 0) r.send (juce::MidiMessage::noteOff (1, tkt::Hand::kStrumDown));
        else          pad (0);
        r.run (0.5);
        CHECK (r.struck() == (who == 0 ? "0:3 0:3" : "0:3 0:3 0:3"));
        CHECK (r.listener.count() == 2);

        // It is not taken for a string that a key holds: a strum of the window's plays its chord.
        r.press (r.beside (true, r.pick()));
        r.move (r.beside (false, r.pick()), 0.05);
        r.release();
        r.run (0.2);
        const auto chord = r.struck();
        CHECK (std::count (chord.begin(), chord.end(), ':') == 3);
        r.run (2.1);
        CHECK (r.listener.count() == 0);

        r.click (r.stage().placeOf (0, 3));
        r.run (1.0);
        if (who == 0) r.send (juce::MidiMessage::noteOn (1, tkt::Hand::kStrumDown, 1.0f));
        else          pad (127);
        r.run (1.2);
        CHECK (r.listener.count() == 0);
        if (who == 0) r.send (juce::MidiMessage::noteOff (1, tkt::Hand::kStrumDown));
        else          pad (0); // strikes the power chord, which is the controller's
        r.run (3.0);
        CHECK ((r.listener.count() > 0) == (who == 1));
        r.send (juce::MidiMessage::allNotesOff (1));
        r.run (0.2);
        r.struck();
    }

    // The very note that the window lets ring, from a key: struck again, or only fingered.
    for (const int mode : { 0, 1 })
    {
        r.set ("strum_mode", static_cast<float> (mode));
        r.run (0.02);
        r.click (r.stage().placeOf (0, 3));
        r.run (0.2);
        r.send (juce::MidiMessage::noteOn (1, 28, 1.0f));
        r.run (0.1);
        if (mode == 1)
        {
            r.struck();
            r.press (r.beside (true, r.pick()));
            r.move (r.beside (false, r.pick()), 0.05);
            r.release();
            r.run (0.2);
            CHECK (r.struck() == "0:3");
        }
        r.run (3.0);
        CHECK (r.listener.count() == 2);
        r.send (juce::MidiMessage::noteOff (1, 28));
        r.run (0.2);
        CHECK (r.listener.count() == 0);
    }
    r.set ("strum_mode", 0);

    // While a riff runs all waits for its turn, also a string and a strum that come at once.
    r.send (juce::MidiMessage::noteOn (1, 12, 1.0f));
    r.run (0.3);
    for (int string = 0; string < 9; ++string)
    {
        r.press (r.stage().placeOf (string, 7));
        r.stage().mouseDrag (r.event (r.hand = r.beside (string < 4, r.pick()), r.mods()));
        r.release();
        r.run (0.07);
    }
    r.send (juce::MidiMessage::noteOff (1, 12));
    r.run (4.5); // the riff goes on to the end of its bar
    CHECK (r.listener.count() == 0);
}

//============================================================================== without a mouse
TEST ("playview", "the kill switch on the body: held it cuts the guitar off, the host sees it move, and a bass has none")
{
    Room r;
    const auto button = [&] { return r.stage().toScreen (r.stage().instrument().kill.place); };
    const auto level = [&] (double seconds) { r.loudest = 0; r.run (seconds); return juce::Decibels::gainToDecibels (r.loudest); };
    for (int guitar = 0; guitar < 4; ++guitar)
    {
        r.set ("guitar_pickup", static_cast<float> (guitar));
        r.run (0.1);
        if (r.stage().instrument().kill.radius <= 0) { CHECK (false); continue; }
        r.click (r.beside (true, r.pick()));
        r.send (juce::MidiMessage::noteOn (1, 25, static_cast<juce::uint8> (110)));
        CHECK (level (0.3) > -30);
        (void) r.struck();
        History seen (r.p);
        r.press (button());
        CHECK (juce::exactlyEqual (r.valueOf ("guitar_kill"), 1.0f) && seen.gestures == 1 && seen.open == 1);
        level (0.1);
        CHECK (level (0.2) < -60 && r.p.playing().isKilled());
        r.move (button().translated (200, 60), 0.1); // a thumb that slips plays no string
        CHECK (juce::exactlyEqual (r.valueOf ("guitar_kill"), 1.0f) && r.struck().empty());
        r.release();
        CHECK (juce::exactlyEqual (r.valueOf ("guitar_kill"), 0.0f) && seen.gestures == 1 && seen.open == 0 && seen.outside == 0);
        level (0.1);
        CHECK (level (0.2) > -40 && ! r.p.playing().isKilled());
        r.send (juce::MidiMessage::noteOff (1, 25));
        r.run (0.2);
    }
    // A key moves the button in the picture, and no parameter.
    r.run (1.0);
    r.send (juce::MidiMessage::noteOn (1, tkt::Hand::kKill, static_cast<juce::uint8> (100)));
    r.run (0.05);
    CHECK (r.p.playing().isKilled() && juce::exactlyEqual (r.valueOf ("guitar_kill"), 0.0f));
    r.send (juce::MidiMessage::noteOff (1, tkt::Hand::kKill));
    r.run (0.05);
    CHECK (! r.p.playing().isKilled());
    // The window goes while the button is held: it comes up.
    r.press (button());
    r.view.reset();
    CHECK (juce::exactlyEqual (r.valueOf ("guitar_kill"), 0.0f));
    r.down = false;
    r.openWindow();
    r.set ("keys_play", 1);
    r.run (0.1);
    CHECK (r.stage().instrument().kill.radius <= 0);
}

TEST ("playview", "the keys strum, choose the chord and the instrument, mute and damp, and leave the rest to the host")
{
    Room r;
    CHECK (r.stage().getWantsKeyboardFocus() && ! r.stage().getMouseClickGrabsKeyboardFocus()); // a click leaves the typing keyboard to the host
    for (const auto& [key, wanted] : { std::pair { KeyPress::downKey, "0:0 1:2 2:2" }, { KeyPress::upKey, "2:2 1:2 0:0" } })
    {
        CHECK (r.key (key));
        r.run (0.1);
        CHECK (r.struck() == wanted);
    }
    CHECK (r.key (KeyPress::rightKey));
    r.run (0.02);
    CHECK (r.p.playing().root() == 26 && r.view->rootButton (1).getToggleState() && ! r.view->rootButton (0).getToggleState());
    CHECK (r.key (KeyPress::leftKey) && r.key (KeyPress::leftKey)); // round the corner, to the highest of the row
    r.run (0.02);
    CHECK (r.p.playing().root() == 36 && r.view->rootButton (11).getToggleState() && r.view->rootButton (11).getButtonText() == "C5");
    r.key (KeyPress::downKey);
    r.run (0.1);
    CHECK (r.struck() == "2:1 3:3 4:3"); // as low on the neck as it goes

    r.key (KeyPress::downKey, true);
    r.run (0.1);
    CHECK (! r.listener.strokes.empty() && r.listener.strokes.back().stroke.palm > 0.99f);
    r.struck();
    CHECK (r.listener.count() == 6);
    CHECK (r.key (KeyPress::escapeKey));
    r.run (0.1);
    CHECK (r.listener.count() == 0);

    for (int i = ui::kNumInstruments; --i >= 0;)
    {
        CHECK (r.key ('1' + i));
        CHECK (static_cast<int> (r.stage().shown()) == i);
        for (int k = 0; k < ui::kNumInstruments; ++k) CHECK (r.view->instrumentButton (static_cast<InstrumentKind> (k)).getToggleState() == (k == i));
    }
    r.struck();
    for (const int key : { KeyPress::spaceKey, static_cast<int> ('z'), static_cast<int> ('q'), static_cast<int> ('8'), static_cast<int> ('0'), KeyPress::tabKey, KeyPress::F1Key }) CHECK (! r.key (key));
    CHECK (! r.stage().keyPressed (KeyPress (KeyPress::downKey, juce::ModifierKeys::ctrlModifier, 0)));
    CHECK (! r.view->keyPressed (KeyPress (KeyPress::downKey))); // only what has the focus
    r.run (0.1);
    CHECK (r.struck().empty());
}

TEST ("playview", "the row of chords: twelve roots from the lowest string on, and what the keys leave behind is lit too")
{
    Room r;
    for (int i = 0; i < 12; ++i)
    {
        r.view->rootButton (i).onClick();
        r.run (0.02);
        r.key (KeyPress::downKey);
        r.run (0.1);
        const auto strokes = r.listener.strokes;
        r.struck();
        int low = 200;
        for (const auto& g : strokes) low = juce::jmin (low, r.p.playing().tuning (Part::GuitarLeft).midi[g.stroke.string] + g.stroke.fret);
        CHECK (low == 25 + i);
        CHECK (r.view->rootButton (i).getButtonText() == ui::noteName (25 + i, false) + "5");
    }
    r.send (juce::MidiMessage::noteOn (1, 40, 1.0f)); // E2
    r.run (0.05);
    r.send (juce::MidiMessage::noteOff (1, 40));
    r.run (0.05);
    CHECK (r.p.playing().root() == 40 && r.view->rootButton (3).getToggleState());

    // The chord stays with the project, and an old project has none.
    r.view->rootButton (5).onClick();
    juce::MemoryBlock state;
    r.p.getStateInformation (state);
    Room other;
    juce::MemoryBlock old;
    other.p.getStateInformation (old);
    CHECK (! juce::AudioProcessor::getXmlFromBinary (old.getData(), static_cast<int> (old.getSize()))->hasAttribute ("strum_root"));
    other.p.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    other.run (0.05);
    CHECK (other.p.playing().root() == 30 && other.view->rootButton (5).getToggleState());
    other.p.setStateInformation (old.getData(), static_cast<int> (old.getSize()));
    other.run (0.05);
    CHECK (other.p.playing().root() == 25 && other.view->rootButton (0).getToggleState());
}

//============================================================================== the instruments
TEST ("playview", "an instrument is its parameters, set as one step, followed when they move, and kept with the project")
{
    Room r;
    struct Sound { float pickup, hand, amp; };
    static constexpr std::array<Sound, ui::kNumInstruments> wanted { { { 0, 0, 1 }, { 1, 0, 1 }, { 2, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 1, 0 }, { 0, 0, 1 } } };
    CHECK (r.stage().shown() == InstrumentKind::Rhythm);
    for (const int i : { 3, 1, 4, 2, 0, 5, 6, 3, 4, 5, 0 })
    {
        const auto kind = static_cast<InstrumentKind> (i);
        const bool bass = ui::isBass (kind);
        const float pickup = r.valueOf ("guitar_pickup"), machine = r.valueOf ("machine_level"), hand = r.valueOf ("bass_hand"), amp = r.valueOf ("bass_amp");
        History h (r.p);
        r.view->instrumentButton (kind).onClick();
        r.run (0.02);
        const auto& w = wanted[static_cast<std::size_t> (i)];
        CHECK (r.stage().shown() == kind && r.stage().instrument().strings == (bass ? 5 : i == 4 ? 6 : 9));
        if (! bass) CHECK (juce::roundToInt (r.valueOf ("guitar_model")) == (i == 4 ? 1 : 0) && r.p.playing().tuning (Part::GuitarLeft).strings == (i == 4 ? 6 : 9));
        if (bass) CHECK (r.valueOf ("bass_hand") == w.hand && r.valueOf ("bass_amp") == w.amp && r.valueOf ("guitar_pickup") == pickup && r.valueOf ("machine_level") == machine);
        else      CHECK (r.valueOf ("guitar_pickup") == w.pickup && r.valueOf ("bass_hand") == hand && r.valueOf ("bass_amp") == amp && std::abs (r.valueOf ("machine_level") - (i == 3 ? 0.35f : 0.0f)) < 1e-4f);
        CHECK (h.open == 0 && h.outside == 0 && h.gestures <= 1 && h.gestures == (h.moved.empty() ? 0 : 1));
        const int side = h.dirty;
        r.view->instrumentButton (kind).onClick(); // it is there already
        CHECK (h.gestures <= 1 && h.dirty == side);
    }

    // Somebody else moves them: automation, undo, another view.
    r.set ("guitar_pickup", 1);
    r.run (0.02);
    CHECK (r.stage().shown() == InstrumentKind::Heavy);
    r.set ("guitar_pickup", 0);
    r.set ("machine_level", 0.8f);
    r.run (0.02);
    CHECK (r.stage().shown() == InstrumentKind::Industrial);
    r.view->instrumentButton (InstrumentKind::Industrial).onClick();
    CHECK (std::abs (r.valueOf ("machine_level") - 0.8f) < 1e-4f); // as somebody has set it
    r.set ("bass_hand", 1);
    r.run (0.02);
    CHECK (r.stage().shown() == InstrumentKind::Industrial); // the bass is not on screen
    r.view->instrumentButton (InstrumentKind::DriveBass).onClick();
    r.set ("bass_hand", 1);
    r.run (0.02);
    CHECK (r.stage().shown() == InstrumentKind::FingerBass);
    r.set ("bass_hand", 2);
    r.run (0.02);
    CHECK (r.stage().shown() == InstrumentKind::FingerBass);

    juce::MemoryBlock state;
    r.p.getStateInformation (state);
    Room other (2);
    juce::MemoryBlock before;
    other.p.getStateInformation (before);
    other.p.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    other.run (0.02);
    CHECK (other.stage().shown() == InstrumentKind::FingerBass);
    other.p.setStateInformation (before.getData(), static_cast<int> (before.getSize()));
    other.run (0.02);
    CHECK (other.stage().shown() == InstrumentKind::Rhythm);
}

TEST ("playview", "the six-string: strums, the chosen chord and the riffs follow the guitar, and nothing hangs at the change")
{
    Room r;
    const auto rings = [&] { int n = 0; for (int s = 0; s < 9; ++s) n += r.p.playing().sounding (Part::GuitarLeft, s).rings; return n; };
    r.p.playing().setRoot (30); // F#1
    r.run (0.05);
    r.key (KeyPress::downKey);
    r.run (0.05);
    CHECK (rings() == 3);
    r.view->instrumentButton (InstrumentKind::SixString).onClick();
    r.run (0.1);
    CHECK (rings() == 0);
    CHECK (r.p.playing().root() == 30 && r.view->rootButton (5).getToggleState()); // as it was chosen: the hand plays it an octave up
    r.key (KeyPress::downKey);
    r.run (0.05);
    CHECK (rings() == 3); // a power chord has three strings here too
    CHECK (r.p.playing().sounding (Part::GuitarLeft, 1).fret == 0 && r.p.playing().sounding (Part::GuitarLeft, 1).rings);

    auto& riffs = r.p.riffs();
    riffs.choose (0);
    CHECK (riffs.guitar (0).tuning.strings == 6 && riffs.guitar (0).events.size() == Riffs::all()[0].guitar.events.size());
    riffs.hold (true);
    r.run (1.0);
    CHECK (riffs.position() > 0 && rings() > 0);
    r.view->instrumentButton (InstrumentKind::Rhythm).onClick(); // while the riff runs
    r.run (1.0);
    CHECK (riffs.position() > 0 && riffs.guitar (0).tuning.strings == 9);
    riffs.hold (false);
    r.run (0.5);
    CHECK (rings() == 0 && r.p.playing().root() == 30);
}

TEST ("playview", "on a bass the mouse plays the bass and the guitar rests, and the other way round")
{
    Room r;
    for (const auto kind : { InstrumentKind::DriveBass, InstrumentKind::FingerBass, InstrumentKind::Clean })
    {
        r.view->instrumentButton (kind).onClick();
        r.run (0.02);
        const auto here = ui::isBass (kind) ? Part::Bass : Part::GuitarLeft, there = ui::isBass (kind) ? Part::GuitarLeft : Part::Bass;
        r.click (r.stage().placeOf (3, 4));
        r.press (r.beside (true, r.pick()));
        r.move (r.beside (false, r.pick()), 0.1);
        r.release();
        r.run (0.1);
        const auto strokes = r.listener.strokes;
        const auto got = r.struck (here);
        CHECK (got.substr (0, 4) == "3:4 " && std::count (got.begin(), got.end(), ':') == (ui::isBass (kind) ? 3 : 4)); // a power chord is two strings of a bass
        for (const auto& g : strokes) CHECK (g.part != there);
        for (int s = 0; s < 9; ++s) CHECK (! r.listener.rings (there, s));
        r.shift = true;
        r.press (r.beside (false, r.pick()));
        r.move (r.beside (true, r.pick()), 0.1);
        r.release();
        r.shift = false;
        r.run (0.1);
        CHECK (r.listener.strokes.size() == (ui::isBass (kind) ? 2u : 3u));
        for (const auto& g : r.listener.strokes) CHECK (g.stroke.palm > 0.99f && g.stroke.up);
        r.struck();
        r.run (2.2);
        CHECK (r.listener.count() == 0);
    }

    // To change it in the middle of a strum lets go of what was struck, where it was struck.
    r.press (r.beside (true, r.pick()));
    r.move (r.beside (false, r.pick()), 0.1);
    CHECK (r.listener.count() == 6);
    r.key ('6');
    CHECK (! r.stage().isHeld());
    r.run (2.3);
    CHECK (r.listener.count() == 0);
}

//============================================================================== silence
TEST ("playview", "whoever chooses a bass on screen and presses a key hears the bass, and the picture follows the parameter")
{
    Room r;
    using M = juce::MidiMessage;
    const auto lit = [&] { std::string s; for (int i = 0; i < r.stage().instrument().strings; ++i) if (r.stage().strings().isLit (i)) s += std::to_string (i); return s; };
    r.send (M::noteOn (1, 40, 1.0f));
    r.run (0.05);
    CHECK (r.struck() == "3:0" && lit() == "3");
    {
        History h (r.p);
        r.view->instrumentButton (InstrumentKind::FingerBass).onClick(); // with the key still down
        CHECK (h.gestures == 1 && h.open == 0 && r.valueOf ("keys_play") == 1.0f && r.valueOf ("bass_hand") == 1.0f);
    }
    r.run (0.05);
    CHECK (r.listener.count() == 0 && lit().empty());
    r.send (M::noteOff (1, 40));
    r.send (M::noteOn (1, 35, 1.0f));
    r.run (0.05);
    CHECK (r.struck().empty() && r.stage().shown() == InstrumentKind::FingerBass && lit() == "2");
    CHECK (r.p.playing().root() == 35 && r.view->rootButton (0).getToggleState());

    // Keys and mouse share the hand, as on the guitar: the strum plays what is held.
    r.send (M::noteOn (1, 42, 1.0f));
    r.run (0.05);
    r.struck();
    r.press (r.beside (true, r.pick()));
    r.move (r.beside (false, r.pick()), 0.05);
    r.release();
    r.run (0.2);
    CHECK (r.struck (Part::Bass) == "2:2 3:4");
    r.run (2.5);
    CHECK (r.listener.count() == 2); // the keys go on holding it

    // Automation takes the bass away in the middle of a drag. The hand goes on, on the guitar.
    for (const int note : { 35, 42 }) r.send (M::noteOff (1, note));
    r.run (0.2);
    r.press (r.beside (true, r.pick()));
    r.move (r.beside (false, r.pick()), 0.05);
    r.run (0.05);
    CHECK (r.listener.count() == 2);
    r.set ("keys_play", 0);
    r.run (0.05);
    CHECK (r.listener.count() == 0 && r.stage().shown() == InstrumentKind::Rhythm && lit().empty());
    r.struck();
    r.move (r.beside (true, r.pick()), 0.05);
    r.release();
    r.run (0.2);
    CHECK (r.struck (Part::GuitarLeft).size() > 3);
    r.run (2.5);
    CHECK (r.listener.count() == 0);

    // A chosen chord comes along, in the octave of each instrument.
    r.view->instrumentButton (InstrumentKind::DriveBass).onClick();
    r.run (0.02);
    r.view->rootButton (0).onClick();
    for (const auto& [kind, chord] : { std::pair { InstrumentKind::DriveBass, "0:0 1:2" }, { InstrumentKind::Heavy, "2:0 3:2 4:2" }, { InstrumentKind::DriveBass, "0:0 1:2" } })
    {
        r.view->instrumentButton (kind).onClick();
        r.run (0.02);
        r.struck();
        r.key (KeyPress::downKey);
        r.run (0.1);
        CHECK (r.struck (ui::isBass (kind) ? Part::Bass : Part::GuitarLeft) == chord);
        CHECK (r.p.playing().root() == 23);
    }
}

TEST ("playview", "stop, reset, a new project and all-notes-off leave nothing lit, on either instrument, also in the middle of a strum")
{
    Room r;
    juce::MemoryBlock project;
    r.p.getStateInformation (project);
    int n = 0;
    const auto lit = [&]
    {
        int count = 0;
        for (const auto part : { Part::GuitarLeft, Part::Bass })
            for (int s = 0; s < 9; ++s) count += r.p.playing().sounding (part, s).rings;
        for (int s = 0; s < r.stage().instrument().strings; ++s) count += r.stage().strings().isLit (s);
        return count;
    };
    for (const auto kind : { InstrumentKind::Rhythm, InstrumentKind::DriveBass })
        for (const bool held : { false, true })
            for (int how = 0; how < 6; ++how, ++n)
            {
                r.view->choice().choose (kind);
                r.send (juce::MidiMessage::noteOn (1, 40, 1.0f)); // a key too, and a riff with its bass
                r.send (juce::MidiMessage::noteOn (1, 12, 1.0f));
                r.p.riffs().choose (0);
                r.run (0.02);
                r.press (r.beside (true, r.pick()));
                r.move (r.beside (false, r.pick()), 0.1);
                if (! held) r.release();
                r.run (0.02);
                CHECK (lit() > 0);
                switch (how)
                {
                    case 0: r.p.reset(); break;
                    case 1: r.p.releaseResources(); break;
                    case 2: r.p.prepareToPlay (Room::rate, Room::block); break;
                    case 3: r.p.setStateInformation (project.getData(), static_cast<int> (project.getSize())); break;
                    case 4: r.send (juce::MidiMessage::allNotesOff (1)); r.play(); r.play(); break;
                    case 5: r.send (juce::MidiMessage::allSoundOff (1)); r.play(); r.play(); break;
                }
                r.view->advance (0.01);
                const int left = lit();
                if (left != 0) std::cout << "    case " << how << (held ? ", held" : "") << " on the " << r.stage().instrument().name << " leaves " << left << "\n";
                CHECK (left == 0);
                if (held) r.release();
                r.send (juce::MidiMessage::noteOff (1, 40));
                r.send (juce::MidiMessage::noteOff (1, 12));
                r.run (0.1);
                r.struck();
                if (r.listener.count() != 0 || lit() != 0) std::cout << "    later, case " << how << (held ? ", held" : "") << " on the " << r.stage().instrument().name << ": " << r.listener.count() << " and " << lit() << "\n";
                CHECK (r.listener.count() == 0 && lit() == 0);
            }
    CHECK (n == 24);
}

TEST ("playview", "when the host plays no sound, a stroke says so and does not come later")
{
    Room r;
    r.p.releaseResources();
    const auto hint = r.view->message();
    r.key (KeyPress::downKey);
    CHECK (r.view->message() != hint && r.view->message().contains ("not playing"));
    r.click (r.stage().placeOf (3, 3));
    r.struck();
    r.p.prepareToPlay (Room::rate, Room::block);
    r.run (0.2);
    CHECK (r.struck().empty());
    r.run (3.0);
    CHECK (r.view->message() == hint);
}

namespace {

/** 10,000 things that hands, keys and hosts do, in any order. `noted` is what has to be let go in the end. */
struct Storm
{
    explicit Storm (int seed, bool host) : r (seed), dice (seed), hostToo (host) {}

    Point<float> anywhere()
    {
        const auto area = r.stage().getLocalBounds().toFloat();
        if (dice.nextInt (10) == 0) return { (dice.nextFloat() * 3 - 1) * area.getWidth(), (dice.nextFloat() * 3 - 1) * area.getHeight() };
        const auto& i = r.stage().instrument();
        return r.stage().toScreen ({ -40.0f + dice.nextFloat() * (i.scale + 60.0f), (dice.nextFloat() - 0.5f) * 2.6f * i.half (i.scale) });
    }

    void one()
    {
        const auto send = [&] (const juce::MidiMessage& m) { r.midi.addEvent (m, dice.nextInt (400)); };
        const int what = dice.nextInt (hostToo ? 100 : 86);
        if (what < 14)      { if (! r.down) r.press (anywhere()); }
        else if (what < 40) { if (r.down) { r.hand = anywhere(); r.stage().mouseDrag (r.event (r.hand, r.mods())); } }
        else if (what < 50) { if (r.down) r.release(); }
        else if (what < 52) { r.down = false; } // nobody says so
        else if (what < 54) r.shift = dice.nextBool();
        else if (what < 58)
        {
            const std::array<int, 12> keys { KeyPress::downKey, KeyPress::upKey, KeyPress::downKey, KeyPress::upKey, KeyPress::leftKey, KeyPress::rightKey, '1', '2', '3', '4', '5', '6' };
            r.key (keys[static_cast<std::size_t> (dice.nextInt (12))], dice.nextInt (4) == 0);
        }
        else if (what < 59) r.key (KeyPress::escapeKey);
        else if (what < 68) { const int n = 20 + dice.nextInt (70); send (juce::MidiMessage::noteOn (1, n, dice.nextFloat() * 0.9f + 0.1f)); held.insert (n); }
        else if (what < 76) { if (! held.empty()) { const int n = *std::next (held.begin(), dice.nextInt (static_cast<int> (held.size()))); send (juce::MidiMessage::noteOff (1, n)); held.erase (n); } }
        else if (what < 77) { const int n = dice.nextBool() ? 12 : tkt::Hand::kStrumDown; send (juce::MidiMessage::noteOn (1, n, 1.0f)); held.insert (n); }
        else if (what < 78) send (juce::MidiMessage::controllerEvent (1, 1, dice.nextInt (128)));
        else if (what < 79) { pedal = dice.nextBool(); send (juce::MidiMessage::controllerEvent (1, 64, pedal ? 127 : 0)); }
        else if (what < 80) send (juce::MidiMessage::pitchWheel (1, dice.nextInt (16384)));
        else if (what < 81) r.set (dice.nextBool() ? "strum_mode" : "bass_lock", static_cast<float> (dice.nextInt (2)));
        else if (what < 82) { if (dice.nextInt (3) == 0) r.set ("bass_hand", static_cast<float> (dice.nextInt (3))); else r.set ("keys_play", static_cast<float> (dice.nextInt (2))); }
        else if (what < 83) r.view->rootButton (dice.nextInt (12)).onClick();
        else if (what < 84) r.view->setVisible (! r.view->isVisible());
        else if (what < 85) r.view->palmSwitch().setToggleState (dice.nextBool(), juce::sendNotificationSync);
        else if (what < 86) { r.down = false; r.openWindow(); }
        // What only a host does, and the strum controller, whose chord nobody holds.
        else if (what < 92) send (juce::MidiMessage::controllerEvent (1, 16, dice.nextInt (128)));
        else if (what < 94) { r.p.reset(); held.clear(); pedal = false; }
        else if (what < 95) { r.p.releaseResources(); if (dice.nextBool()) r.p.prepareToPlay (Room::rate, Room::block); held.clear(); pedal = false; }
        else if (what < 97) send (dice.nextBool() ? juce::MidiMessage::allNotesOff (1) : juce::MidiMessage::allSoundOff (1));
        else if (what < 98) send (juce::MidiMessage::controllerEvent (1, 121, 0));
        else if (what < 99) r.p.getStateInformation (project);
        else if (project.getSize() > 0) r.p.setStateInformation (project.getData(), static_cast<int> (project.getSize()));
    }

    /** What is seen is what sounds, after every block. */
    int lies()
    {
        int wrong = 0;
        for (const auto part : { Part::GuitarLeft, Part::Bass })
            for (int s = 0; s < 9; ++s) wrong += r.p.playing().sounding (part, s).rings != r.listener.rings (part, s);
        const auto part = ui::isBass (r.stage().shown()) ? Part::Bass : Part::GuitarLeft;
        for (int s = 0; s < r.stage().instrument().strings && r.view->isVisible(); ++s) wrong += r.stage().strings().isLit (s) != r.listener.rings (part, s);
        return wrong;
    }

    void run()
    {
        int wrong = 0, most = 0, late = 0;
        for (int i = 0; i < 10000; ++i)
        {
            one();
            r.play();
            r.view->advance (Room::block / Room::rate);
            late = lies() > 0 ? late + 1 : 0;
            wrong += late > 20; // a new project lets go at once, and of a string that a slow strum has yet to reach, after that
            most = juce::jmax (most, r.listener.count());
        }
        CHECK_NEAR ("strings that were shown otherwise than they sounded", wrong, 0, 0);
        CHECK (most > 9);

        // Everything that is held is let go, as hands do it.
        if (dice.nextBool() && r.down) r.release();
        else r.down = false; // or the mouse is lost
        r.view->setVisible (dice.nextBool());
        for (const int n : held) r.send (juce::MidiMessage::noteOff (1, n));
        r.send (juce::MidiMessage::controllerEvent (1, 64, 0));
        if (hostToo) r.send (juce::MidiMessage::allNotesOff (1));
        r.run (3.5);
        CHECK_NEAR ("strings that hang", r.listener.count(), 0, 0);
        CHECK (lies() == 0 && ! r.stage().isHeld());
        r.view->setVisible (true);
        for (int s = 0; s < r.stage().instrument().strings; ++s) CHECK (! r.stage().strings().isLit (s));
        r.run (2);
        r.loudest = 0;
        r.run (0.5);
        CHECK (r.loudest < 1e-4f);
    }

    Room r;
    juce::Random dice;
    std::set<int> held;
    juce::MemoryBlock project;
    bool hostToo, pedal = false;
};

} // namespace

TEST ("playview", "10,000 random things of mouse and keys: what is seen sounds, and when all is let go nothing hangs")
{
    Storm (11, false).run();
}

TEST ("playview", "10,000 more with a host that stops, resets, loads projects and turns the strum controller")
{
    Storm (12, true).run();
}

//============================================================================== the picture
TEST ("playview", "struck strings swing for a while, the lower the wider, and are lit until they are let go")
{
    Room r;
    const auto& strings = r.stage().strings();
    std::vector<float> widest;
    std::vector<double> lasts;
    for (int s = 0; s < 9; ++s)
    {
        r.p.playing().letGo (s);
        r.press (r.stage().placeOf (s, 2));
        r.run (0.03);
        CHECK (strings.isLit (s) && strings.isMoving (s) && strings.finger (s) > 1.99f && strings.finger (s) < 2.01f);
        widest.push_back (strings.swing (s));
        double t = 0;
        while (strings.isMoving (s) && t < 30) { r.run (0.05); t += 0.05; }
        lasts.push_back (t);
        CHECK (strings.isLit (s)); // it still sounds
        r.release();
        r.run (2.2);
        CHECK (! strings.isLit (s) && ! strings.isMoving (s));
    }
    std::cout << "    the lowest swings " << widest.front() << " mm wide for " << lasts.front() << " s, the highest " << widest.back() << " mm for " << lasts.back() << " s\n";
    for (std::size_t i = 1; i < widest.size(); ++i) CHECK (widest[i] < widest[i - 1] && lasts[i] <= lasts[i - 1]);
    CHECK (lasts.front() < 8 && lasts.back() > 0.3);

    // A muted one swings less, and shorter.
    r.shift = true;
    r.press (r.stage().placeOf (0, 2));
    r.run (0.03);
    CHECK (strings.isLit (0) && strings.swing (0) < 0.6f * widest.front());
    double t = 0;
    while (strings.isMoving (0) && t < 30) { r.run (0.05); t += 0.05; }
    CHECK (t < 0.5 * lasts.front());
    r.release();
    r.shift = false;

    // What a key slides, the finger follows.
    r.run (3);
    r.send (juce::MidiMessage::noteOn (1, 27, 1.0f));
    r.run (0.1);
    CHECK (std::abs (strings.finger (0) - 2) < 0.01f);
    r.p.engine().bend (0, 27, 500);
    r.run (0.3);
    CHECK_NEAR ("the finger after a slide of five frets", strings.finger (0), 7, 0.05);
    r.send (juce::MidiMessage::noteOff (1, 27));
    r.run (0.1);
    CHECK (! strings.isLit (0));
}

TEST ("playview", "at most 60 pictures a second, only while something moves, and only where it moves")
{
    Room r;
    juce::RectangleList<int> area;
    r.stage().setCachedComponentImage (new Asked (area));
    // Screens of all kinds, for two seconds each while a string rings.
    double now = 100;
    const auto pictures = [&] (double hertz, double seconds)
    {
        const int before = r.view->pictures();
        double next = now;
        for (double t = 0; t < seconds; t += Room::block / Room::rate)
        {
            r.play();
            now += Room::block / Room::rate;
            for (; next < now; next += 1.0 / hertz) r.view->tick (next);
        }
        return static_cast<double> (r.view->pictures() - before) / seconds;
    };
    pictures (60, 0.1);
    for (const double hertz : { 30.0, 59.94, 60.0, 75.0, 120.0, 144.0, 240.0 })
    {
        r.press (r.stage().placeOf (0, 3));
        const double drawn = pictures (hertz, 1);
        r.release();
        std::cout << "    a screen of " << hertz << " Hz: " << drawn << " pictures a second\n";
        CHECK (drawn <= 61 && drawn >= juce::jmin (hertz, 60.0) - 3);
        pictures (hertz, 0.5);
    }
    pictures (60, 4);
    area.clear();
    CHECK_NEAR ("pictures in ten seconds of silence", pictures (60, 10) * 10, 0, 0);
    CHECK (area.isEmpty());

    // One string that swings leaves the others and the body alone. Lightning may go anywhere, and has a test of its own.
    r.stage().setLightning (false);
    r.press (r.stage().placeOf (4, 5));
    pictures (60, 0.1);
    area.clear();
    pictures (60, 0.3);
    const auto moved = area.getBounds();
    const auto finger = r.stage().placeOf (4, 5), bridge = r.stage().toScreen ({ r.stage().instrument().scale, 0 });
    std::cout << "    one string: " << moved.toString() << " of " << r.stage().getLocalBounds().toString() << ", finger " << finger.toString() << ", bridge " << bridge.toString() << "\n";
    CHECK (moved.getHeight() < 24 && moved.getX() >= juce::roundToInt (finger.x) - 20 && moved.getRight() < juce::roundToInt (bridge.x) + 20 && ! moved.isEmpty());
    r.release();
    r.stage().setLightning (true);

    // Away from the screen nothing is drawn, and what happened meanwhile is not made up for.
    r.view->setVisible (false);
    pictures (60, 3);
    r.send (juce::MidiMessage::noteOn (1, 25, 1.0f));
    pictures (60, 3);
    r.view->setVisible (true);
    r.view->tick (now += 0.02);
    CHECK (r.stage().strings().isLit (0) && ! r.stage().strings().isMoving (0));
    CHECK_NEAR ("lightning of a stroke that nobody saw", r.stage().lightning().energy(), 0, 0);
    r.send (juce::MidiMessage::noteOff (1, 25));
    r.run (0.1);
    r.stage().setCachedComponentImage (nullptr);
}

TEST ("playview", "lightning follows the strokes twelve times a second, with at most three large bolts a second, and ends in silence")
{
    Room r;
    const auto& sky = r.stage().lightning();
    CHECK (sky.isOn() && sky.large() == 0 && sky.bolts() == 0);

    // The fastest hands there are: every string, 25 times a second for four seconds, then with a palm on them.
    juce::RectangleList<int> area;
    r.stage().setCachedComponentImage (new Asked (area));
    for (const bool muted : { false, true })
    {
        r.view->palmSwitch().setToggleState (muted, juce::sendNotificationSync);
        int before = sky.large(), wholes = 0, most = 0;
        std::vector<double> large;
        double t = 0;
        for (int n = 0; n < 100; ++n)
            for (int k = 0; k < 4; ++k)
            {
                if (k == 0)
                    for (int s = 0; s < 9; ++s)
                    {
                        tkt::Stroke stroke;
                        stroke.string = static_cast<std::uint8_t> (s);
                        stroke.palm = muted ? 0.9f : 0.0f;
                        CHECK (r.p.playing().strike (stroke));
                    }
                area.clear();
                r.run (0.01);
                t += 0.01;
                wholes += area.getBounds().getHeight() >= r.stage().getHeight();
                most = juce::jmax (most, sky.bolts());
                if (sky.large() != before) large.push_back (t);
                CHECK (sky.large() - std::exchange (before, sky.large()) <= 1);
            }
        double closest = 100;
        for (std::size_t i = 1; i < large.size(); ++i) closest = juce::jmin (closest, large[i] - large[i - 1]);
        std::cout << "    " << (muted ? "muted" : "open") << ": " << large.size() << " large bolts in " << t << " s, " << closest << " s apart at least; the whole stage "
                  << static_cast<double> (wholes) / t << " times a second, at most " << most << " bolts at once\n";
        CHECK (large.size() >= 4 && closest >= (muted ? 2 : 1) * ui::Lightning::leastBetweenLarge - 0.011);
        CHECK (wholes / t <= 25.5 && most <= 10 && most > 0); // a stroke does not wait for the next of the twelve
        CHECK (sky.energy() > 0.5f);
    }
    for (int s = 0; s < 9; ++s) r.p.playing().letGo (s);
    r.run (6);
    CHECK (sky.bolts() == 0 && juce::exactlyEqual (sky.energy(), 0.0f));
    area.clear();
    r.run (5);
    CHECK (area.isEmpty());

    // One soft note alone makes no large one.
    const int large = sky.large();
    tkt::Stroke soft;
    soft.string = 8;
    soft.velocity = 0.25f;
    CHECK (r.p.playing().strike (soft));
    r.run (0.2);
    CHECK (sky.energy() > 0 && sky.large() == large);
    r.stage().setCachedComponentImage (nullptr);
}

TEST ("playview", "the switch puts the lightning out, now and in the next window, and the strings still swing")
{
    Room r;
    auto& button = r.view->lightningSwitch();
    CHECK (button.isVisible() && button.getToggleState() && r.stage().isVisible());
    CHECK (r.view->getLocalBounds().contains (button.getBounds()));
    const auto click = [&] (bool to) { r.view->lightningSwitch().setToggleState (to, juce::sendNotificationSync); };
    const auto pictureOf = [&] { return r.stage().createComponentSnapshot (r.stage().getLocalBounds(), false, 1.0f, juce::SoftwareImageType()); };
    const auto differs = [] (const juce::Image& a, const juce::Image& b, juce::Rectangle<int> in)
    {
        int n = 0;
        for (int y = in.getY(); y < in.getBottom(); ++y)
            for (int x = in.getX(); x < in.getRight(); ++x) n += a.getPixelAt (x, y) != b.getPixelAt (x, y);
        return n;
    };
    // Above the neck, where only the lightning goes.
    const auto nut = r.stage().toScreen ({ 0, 0 }).roundToInt();
    const juce::Rectangle<int> air (nut.x + 40, 0, 200, juce::jmax (10, nut.y - juce::roundToInt (0.12f * static_cast<float> (r.stage().getHeight())) - 40));

    const auto strum = [&] { CHECK (r.p.playing().strum (false, 1.0f, 1.0f)); r.run (0.12); r.p.playing().endStrum(); };
    auto still = pictureOf();
    strum();
    CHECK (r.stage().lightning().bolts() > 0 && r.stage().lightning().energy() > 0.3f);
    CHECK (differs (still, pictureOf(), air) > 50);

    click (false);
    CHECK (r.stage().lightning().bolts() == 0 && ! r.stage().lightning().isOn());
    CHECK (differs (still, pictureOf(), air) == 0);
    strum();
    CHECK (r.stage().strings().isMoving (0) || r.stage().strings().isMoving (1) || r.stage().strings().isMoving (2));
    CHECK (r.stage().lightning().bolts() == 0 && differs (still, pictureOf(), air) == 0);

    r.openWindow();
    CHECK (! r.view->lightningSwitch().getToggleState() && ! r.stage().lightning().isOn());
    click (true);
    CHECK (r.stage().lightning().isOn());
}

TEST ("playview", "what a picture costs, still and with nine strings that swing")
{
    Room r;
    for (const float scale : { 1.0f, 2.5f })
    {
        juce::Image screen (juce::Image::RGB, juce::roundToInt (1180 * scale), juce::roundToInt (692 * scale), true, juce::SoftwareImageType());
        const auto draw = [&] (const juce::RectangleList<int>* area)
        {
            juce::Graphics g (screen);
            if (area != nullptr) // in the screen's own pixels, as a window asks for it
            {
                juce::RectangleList<int> pixels;
                for (const auto& each : *area) pixels.add ((each.toFloat() * scale).getSmallestIntegerContainer());
                if (! g.reduceClipRegion (pixels)) return;
            }
            g.addTransform (juce::AffineTransform::scale (scale));
            r.view->paintEntireComponent (g, true);
        };
        const double first = milliseconds ([&] { draw (nullptr); });
        double still = 0;
        for (int i = 0; i < 20; ++i) still += milliseconds ([&] { draw (nullptr); }) / 20;

        r.play(); // the host has not stopped, however long all that took
        for (int s = 0; s < 9; ++s)
        {
            tkt::Stroke stroke;
            stroke.string = static_cast<std::uint8_t> (s);
            CHECK (r.p.playing().strike (stroke));
        }
        r.run (0.05);
        double all = 0, most = 0;
        constexpr int pictures = 60;
        for (int i = 0; i < pictures; ++i)
        {
            juce::RectangleList<int> area;
            r.stage().setCachedComponentImage (new Asked (area));
            r.play();
            r.view->advance (1.0 / 60.0);
            r.stage().setCachedComponentImage (nullptr);
            area.offsetAll (r.stage().getPosition());
            CHECK (! area.isEmpty());
            const double one = milliseconds ([&] { draw (&area); });
            all += one / pictures;
            most = juce::jmax (most, one);
        }
        for (int s = 0; s < 9; ++s) r.p.playing().letGo (s);
        r.run (2.5);
        std::cout << "    at " << scale << " times 1180 by 692: the whole view " << still << " ms, the first one after a change of size " << first
                  << " ms; nine strings that swing " << all << " ms a picture, at most " << most << " ms\n";
        CHECK (all < 16.0 * 4); // 60 a second with room to spare, also on a slow machine that does other things
    }
}

TEST ("playview", "the skull alone, for the icon and the installer")
{
    // installer/pictures.py makes the program's icon and the installer's pictures from it.
    const ui::InstrumentPicture skull { ui::Instrument::of (InstrumentKind::Rhythm) };
    const auto all = skull.bounds().expanded (3);
    constexpr float scale = 4;
    juce::Image image (juce::Image::ARGB, juce::roundToInt (all.getWidth() * scale), juce::roundToInt (all.getHeight() * scale), true, juce::SoftwareImageType());
    {
        juce::Graphics g (image);
        g.addTransform (juce::AffineTransform::translation (-all.getX(), -all.getY()).scaled (scale));
        skull.draw (g);
    }
    CHECK (image.getPixelAt (1, 1).isTransparent() && ! image.getPixelAt (image.getWidth() / 2, image.getHeight() / 2).isTransparent());
    if (folder() == juce::File()) return;
    folder().createDirectory();
    const auto file = folder().getChildFile ("skull-alone.png");
    file.deleteFile();
    juce::FileOutputStream out (file);
    CHECK (juce::PNGImageFormat().writeImageToStream (image, out));
}

TEST ("playview", "pictures of all seven instruments, still and sounding")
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

    // What the palm mutes, a bend, the mouse over a fret, and the machine's knob turned by hand.
    r.view->choice().choose (InstrumentKind::Heavy);
    r.view->palmSwitch().setToggleState (true, juce::sendNotificationSync);
    r.key (KeyPress::downKey);
    r.run (0.03);
    r.send (juce::MidiMessage::noteOn (1, 60, 1.0f));
    r.run (0.03);
    r.p.engine().bend (0, 60, 200);
    r.run (0.15);
    r.key (KeyPress::downKey);
    r.run (0.03);
    r.hand = r.stage().placeOf (5, 9);
    r.stage().mouseMove (r.event (r.hand, {}));
    picture (*r.view, "play-muted", 2);

    // The thumb on the kill switch.
    r.press (r.stage().toScreen (r.stage().instrument().kill.place));
    r.run (0.05);
    picture (*r.view, "play-cut", 2);
    r.release();
}

TEST ("playview", "in the window, also at a size where nothing lies on whole pixels")
{
    Room r;
    r.view.reset();
    const std::unique_ptr<juce::AudioProcessorEditor> editor (r.p.createEditor());
    auto& window = dynamic_cast<ui::Window&> (*editor);
    CHECK (window.play() != nullptr);
    window.show (ui::Window::View::Play);
    for (const auto& size : { juce::Point<int> (1487, 937), juce::Point<int> (2100, 740), juce::Point<int> (900, 560) })
    {
        window.setSize (size.x, size.y);
        r.p.playing().setRoot (30);
        CHECK (r.p.playing().strum (false, 0.8f, 0.9f));
        for (int i = 0; i < 6; ++i)
        {
            r.play();
            window.play()->advance (0.01);
        }
        const auto image = window.createComponentSnapshot (window.getLocalBounds(), false, 1.0f, juce::SoftwareImageType());
        CHECK (image.getWidth() == size.x && image.getHeight() == size.y);
        picture (window, "window-" + std::to_string (size.x), 1);

        // The strings are where the mouse finds them.
        auto& stage = window.play()->stage();
        int lit = 0;
        for (int s = 0; s < 9; ++s)
            if (stage.strings().isLit (s))
            {
                const auto place = window.getLocalPoint (&stage, stage.toScreen ({ stage.instrument().scale + 5.0f, stage.instrument().stringY (s, stage.instrument().scale + 5.0f) })).roundToInt();
                int green = 0;
                for (const int y : { -1, 0, 1 }) // a thin one may lie between two rows
                {
                    const auto colour = image.getPixelAt (place.x, place.y + y);
                    green = juce::jmax (green, colour.getGreen() - colour.getRed());
                }
                CHECK (green > 60);
                ++lit;
            }
        CHECK (lit == 3);
        r.p.playing().endStrum();
        r.p.playing().endStrum();
        r.play();
    }
    window.setSize (ui::Window::width, ui::Window::height); // it is remembered, and other tests look at that
}
