#include "PluginPlayer.h"
#include "Test.h"
#include <EffectPresetData.h>
#include <InstrumentPresetData.h>
#include <atomic>
#include <cmath>
#include <set>
#include <thread>

// Presets and their eight macros, in both plugins.

namespace {
constexpr auto Guitar = tkt::BoardKind::Guitar;
constexpr auto Bass = tkt::BoardKind::Bass;

/** A folder of its own, gone afterwards. */
struct Folder
{
    Folder() { dir.createDirectory(); }
    ~Folder() { dir.deleteRecursively(); }
    void write (const juce::String& name, const juce::String& text) const { dir.getChildFile (name + ".preset").replaceWithText (text); }
    juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("takatalvi-presets-" + juce::Uuid().toString());
};

/** Plays a low note now and then, or hears a tone. */
std::vector<float> play (Player& a, int blocks)
{
    std::vector<float> all;
    for (int i = 0; i < blocks; ++i)
    {
        std::vector<float> one;
        if (isInstrument) one = i % 20 == 0 ? a.run (1, { juce::MidiMessage::noteOn (1, 25, 1.0f) }) : a.run (1);
        else
        {
            for (int c = 0; c < 2; ++c)
                for (int n = 0; n < 256; ++n) a.audio.setSample (c, n, 0.2f * std::sin (0.012f * static_cast<float> (256 * i + n)));
            const AllocationCounter counter;
            a.p.processBlock (a.audio, a.midi);
            a.allocations += counter.count();
            one.assign (a.audio.getReadPointer (0), a.audio.getReadPointer (0) + 256);
        }
        all.insert (all.end(), one.begin(), one.end());
    }
    return all;
}

float loudest (const std::vector<float>& x) { float m = 0; for (const float v : x) m = std::isfinite (v) ? juce::jmax (m, std::abs (v)) : 1e9f; return m; }

const char* const wild = "format: 1\nname: Wild\nuse: Everything somewhere else\namp_model: 1\namp_drive: 0.35\namp_low: 0.8\ncab_model: 1\noutput_gain: -4\n"
                         "input_gain: 9\nstrum_mode: 1\nped_ahjo_1_gain: 0.7\nped_routa_1_on: 0\nboard: routa.1 ahjo.1 | kaiku.1\n"
                         "macro 1: Weight 0.25 | amp_low -0.8 | ped_ahjo_1_gain 0.4\nmacro 3: Room 0 | ped_kaiku_1_blend 0.5\nmacro_3: 0.5\n";
}

TEST ("presets", "every preset of the plugin can be read, says what it is for, and has eight macros that stay in range")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Player a;
    auto& presets = a.p.presets();
    const int files = isInstrument ? InstrumentPresetData::namedResourceListSize : EffectPresetData::namedResourceListSize;
    CHECK (presets.count() == files && files > 0);
    const juce::StringArray groups = isInstrument ? juce::StringArray { "rhythm", "lead", "clean", "bass", "industrial", "wall" } : juce::StringArray { "effect" };
    std::set<juce::String> names;
    for (int i = 0; i < presets.count(); ++i)
    {
        const auto e = presets.entry (i);
        const auto wrong = [&] (const juce::String& what) { ++failures(); std::cout << "    " << e.name << ": " << what << "\n"; };
        names.insert (e.name);
        if (! groups.contains (e.group)) wrong ("is in the group '" + e.group + "'");
        if (e.own || e.use.length() < 20 || e.use.length() > 110) wrong ("says too little or too much of its use");
        CHECK (presets.choose (i) && presets.chosen() == i && presets.chosenName() == e.name);
        const auto p = presets.now();
        std::set<std::string> labels;
        tkt::MacroTable::Places low, high;
        for (std::size_t m = 0; m < p.macros.size(); ++m)
        {
            labels.insert (p.macros[m].name);
            if (p.macros[m].name.empty()) wrong ("macro " + juce::String (m + 1) + " is missing");
            for (const auto& t : p.macros[m].targets)
            {
                const auto* x = a.p.boards().parameters().getParameter (juce::String (t.parameter));
                if (x == nullptr) { wrong ("this plugin has no " + juce::String (t.parameter)); continue; }
                const auto range = tkt::parameterRange (t.parameter).value();
                for (const float place : { 0.0f, 1.0f })
                    if (const float to = valueOf (x) + (place - p.macros[m].rest) * t.amount; to < range.min - 1e-4f || to > range.max + 1e-4f)
                        wrong (juce::String (p.macros[m].name) + " takes " + juce::String (t.parameter) + " to " + juce::String (to));
            }
        }
        if (labels.size() != p.macros.size()) wrong ("two macros have the same name");
    }
    CHECK (static_cast<int> (names.size()) == presets.count());
    std::cout << "    " << presets.count() << " presets\n";
}

TEST ("presets", "a new plugin has the first preset, which is its own defaults")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Player a, b;
    CHECK (a.p.presets().chosen() == 0 && ! a.p.presets().canGoBack());
    for (auto* p : a.p.getParameters()) CHECK (juce::exactlyEqual (p->getValue(), p->getDefaultValue()));
    CHECK (b.p.presets().choose (0));
    a.p.reset(); b.p.reset();
    for (auto* p : b.p.getParameters()) CHECK (juce::exactlyEqual (p->getValue(), p->getDefaultValue()));
    CHECK (b.p.boards().order (Guitar) == tkt::BoardOrder {} && ! b.p.boards().canUndo());
    play (a, 2);
    for (const float v : a.p.presets().toParams()) CHECK (juce::exactlyEqual (v, 0.0f));
    for (const float v : a.p.presets().toPedals()) CHECK (juce::exactlyEqual (v, 0.0f));
}

TEST ("presets", "a macro sounds like its parameters turned by hand, and leaves them where they are")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Player a, b, still;
    const auto state = stateOf (a.p); // with one seed for all
    for (auto* p : { &a, &b, &still }) open (p->p, state);
    CHECK (a.p.presets().macros()[0].name == "Drive");
    a.set ("macro_1", 0.0f);
    b.set ("amp_drive", 0.2f);
    a.set ("macro_3", 1.0f);
    b.set ("amp_low", 1.0f);
    for (auto* p : { &a, &b, &still }) p->prepare();
    const auto x = play (a, 100), y = play (b, 100), z = play (still, 100);
    double apart = 0, moved = 0;
    for (std::size_t i = 0; i < x.size(); ++i) { apart = juce::jmax (apart, static_cast<double> (std::abs (x[i] - y[i]))); moved = juce::jmax (moved, static_cast<double> (std::abs (x[i] - z[i]))); }
    CHECK_NEAR ("apart from the parameters by hand", apart, 0, 1e-4);
    std::cout << "    moves the sound by " << moved << ", to " << loudest (x) << " at the most\n"; // the effect has no limiter
    CHECK (moved > 0.01 && a.value ("amp_drive") == 0.6f && loudest (x) < 2.0f);
}

TEST ("presets", "a preset sets the whole sound but not the player's own, and there is a way back")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const Folder folder;
    folder.write ("Wild", wild);
    folder.write ("Broken", "format: 1\nname: Broken\namp_drive: 7\n");
    Player a;
    auto& presets = a.p.presets();
    const int factory = presets.count();
    presets.setFolder (folder.dir);
    CHECK (presets.count() == factory); // it does not look by itself
    presets.refresh();
    CHECK (presets.count() == factory + 1);
    CHECK (presets.entry (factory).own && presets.entry (factory).name == "Wild" && presets.entry (factory).group == "own" && presets.entry (factory).use == "Everything somewhere else");

    // What the player had before, half turned.
    a.set ("amp_drive", 0.12f);
    a.set ("macro_2", 0.9f);
    a.set ("ped_kaiku_1_on", 0);
    CHECK (a.p.boards().setOrder (Guitar, boardOf ("paine.1 |")));
    const auto before = presets.now();

    CHECK (presets.choose (factory) && presets.chosen() == factory && ! presets.choose (factory + 1) && ! presets.choose (-1));
    CHECK (a.value ("amp_drive") == 0.35f && a.value ("amp_model") == 1 && std::abs (a.value ("output_gain") + 4) < 1e-5f && a.value ("ped_ahjo_1_gain") == 0.7f && a.value ("ped_routa_1_on") == 0 && a.value ("ped_kaiku_1_on") == 1);
    CHECK (a.value ("macro_1") == 0.25f && a.value ("macro_2") == 0.5f && a.value ("macro_3") == 0.5f);
    if (isInstrument) CHECK (a.value ("strum_mode") == 0);
    else              CHECK (a.value ("input_gain") == 0);
    CHECK (a.p.boards().order (Guitar) == boardOf ("routa.1 ahjo.1 | kaiku.1") && presets.macros()[0].name == "Weight" && presets.macros()[1].name.empty());
    play (a, 2);
    const auto echo = static_cast<std::size_t> (tkt::findPedalParam ("ped_kaiku_1_blend"));
    CHECK (std::abs (presets.toPedals()[echo] - 0.25f) < 1e-6f && presets.toPedals()[0] == 0.0f);

    CHECK (presets.canGoBack());
    a.set ("amp_low", 0.33f);
    presets.goBack();
    const auto back = presets.now();
    CHECK (back.values == before.values && back.pedals == before.pedals && back.board == before.board && back.macros == before.macros && presets.chosen() == 0);
    presets.goBack(); // forward again, with what was turned in between
    CHECK (presets.chosen() == factory && a.value ("amp_low") == 0.33f && a.value ("amp_model") == 1);

    // Both boards are one step.
    while (a.p.boards().canUndo()) a.p.boards().undo();
    dynamic_cast<Boards&> (a.p.boards()).setOrders (boardOf ("routa.1 | kaiku.1"), boardOf ("routa.1 | isku.2"));
    CHECK (a.p.boards().order (Bass) == (isInstrument ? boardOf ("| isku.2") : tkt::BoardOrder {}));
    a.p.boards().undo();
    CHECK (a.p.boards().order (Guitar) == tkt::BoardOrder {} && a.p.boards().order (Bass) == tkt::BoardOrder {} && ! a.p.boards().canUndo());
}

TEST ("presets", "one of your own is saved, found again and sounds the same, also with a macro half turned")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const Folder folder;
    Player a, b;
    open (b.p, stateOf (a.p));
    const int factory = a.p.presets().count();
    a.p.presets().setFolder (folder.dir.getChildFile ("not/there/yet"));
    CHECK (a.p.presets().save ("  ", {}).isNotEmpty() && a.p.presets().count() == factory);
    a.set ("amp_drive", 0.123456789f);
    a.set ("ped_halla_1_fuzz", 0.777f);
    a.set ("macro_3", 0.8125f);
    a.p.boards().setOrder (Guitar, boardOf ("halla.1 | usva.1"));
    CHECK (! a.p.presets().exists ("Night: 1/2"));
    CHECK (a.p.presets().save ("Night: 1/2", "For the end of the world\n# and after").isEmpty());
    CHECK (a.p.presets().exists ("Night: 1/2") && a.p.presets().count() == factory + 1 && a.p.presets().chosen() == factory);
    std::cout << "    it is called '" << a.p.presets().chosenName() << "': " << a.p.presets().entry (factory).use << "\n";

    b.p.presets().setFolder (a.p.presets().folder());
    b.p.presets().refresh();
    CHECK (b.p.presets().count() == factory + 1 && b.p.presets().choose (factory));
    for (int i = 0; i < a.p.getParameters().size(); ++i)
        if (! juce::exactlyEqual (a.p.getParameters()[i]->getValue(), b.p.getParameters()[i]->getValue())) { ++failures(); std::cout << "    another " << a.p.getParameters()[i]->getName (64) << "\n"; }
    a.prepare(); b.prepare();
    CHECK (play (a, 100) == play (b, 100));

    // Again under the same name, and a file that is taken away.
    a.set ("amp_drive", 0.5f);
    CHECK (a.p.presets().save ("Night: 1/2", {}).isEmpty() && a.p.presets().count() == factory + 1);
    a.p.presets().folder().deleteRecursively();
    a.p.presets().refresh();
    CHECK (a.p.presets().count() == factory && a.p.presets().chosen() == -1 && a.p.presets().chosenName().isNotEmpty());
}

TEST ("presets", "a project keeps the preset's name, its macros and the sound, also where the preset is not known")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const Folder folder;
    folder.write ("Wild", wild);
    Player a, b, old;
    a.p.presets().setFolder (folder.dir);
    a.p.presets().refresh();
    CHECK (a.p.presets().choose (a.p.presets().count() - 1));
    a.set ("macro_1", 0.875f);
    const auto state = stateOf (a.p);
    open (b.p, state);
    CHECK (b.p.presets().chosen() == -1 && b.p.presets().chosenName() == "Wild" && b.p.presets().macros() == a.p.presets().macros());
    CHECK (stateOf (b.p) == state);
    a.prepare(); b.prepare();
    const auto x = play (a, 100);
    CHECK (x == play (b, 100) && loudest (x) > 0.01f);

    // From before there were presets: what the first one's macros do, all at rest.
    auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), static_cast<int> (state.getSize()));
    for (const auto* name : { "macros", "preset", "preset_name" }) xml->removeAttribute (name);
    juce::MemoryBlock without;
    juce::AudioProcessor::copyXmlToBinary (*xml, without);
    open (old.p, without);
    CHECK (old.p.presets().chosen() == 0 && old.value ("macro_1") == 0.5f && old.value ("amp_drive") == 0.35f);
    play (old, 1);
    CHECK (juce::exactlyEqual (old.p.presets().toParams()[static_cast<std::size_t> (tkt::ParamId::AmpLow)], 0.0f));
}

TEST ("presets", "presets and macros change while it plays: no allocation, nothing wild, nothing left behind")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const Folder folder;
    folder.write ("Wild", wild);
    folder.write ("Other", juce::String (wild).replace ("Wild", "Other").replace ("amp_model: 1", "amp_model: 2").replace ("board: routa.1 ahjo.1 | kaiku.1", "board: halla.2 | usva.1").replace ("cab_model: 1", "cab_model: 2"));
    Player a;
    a.p.presets().setFolder (folder.dir);
    a.p.presets().refresh();
    const int n = a.p.presets().count();
    juce::Random dice (3);
    float peak = 0;
    for (int i = 0; i < 300; ++i)
    {
        if (i % 3 == 0) a.p.presets().choose (dice.nextInt (n));
        if (i % 7 == 0) a.p.presets().goBack();
        a.parameter (("macro_" + juce::String (1 + dice.nextInt (8))).toRawUTF8()).setValueNotifyingHost (dice.nextFloat());
        peak = juce::jmax (peak, loudest (play (a, 1 + dice.nextInt (8))));
    }
    CHECK_NEAR ("allocations on the audio thread", a.allocations, 0, 0);
    std::cout << "    the loudest sample: " << peak << "\n";
    CHECK (peak < 4.0f);

    // Afterwards it is the preset that was chosen last, and nothing of the others.
    Player fresh;
    fresh.p.presets().setFolder (folder.dir);
    fresh.p.presets().refresh();
    for (auto* p : { &a, &fresh }) CHECK (p->p.presets().choose (n - 1));
    const auto one = a.p.presets().now(), other = fresh.p.presets().now();
    CHECK (one.values == other.values && one.pedals == other.pedals && one.board == other.board && one.macros == other.macros);
}

TEST ("presets", "choosing, saving and opening from other threads while the sound goes on")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Player a;
    std::atomic<bool> stop { false };
    std::atomic<int> blocks { 0 };
    std::thread audio ([&] { while (! stop) { a.p.processBlock (a.audio, a.midi); ++blocks; } });
    std::thread host ([&] { while (! stop) { const auto s = stateOf (a.p); open (a.p, s); } });
    for (int i = 0; i < 300; ++i)
    {
        a.p.presets().choose (i % a.p.presets().count());
        a.p.presets().goBack();
        a.p.presets().macros();
        juce::Thread::sleep (1);
    }
    stop = true;
    audio.join();
    host.join();
    std::cout << "    " << blocks << " blocks beside it\n";
    CHECK (blocks > 10);
    // Whatever the last of them left behind, the next choice counts.
    a.p.presets().choose (0);
    CHECK (a.p.presets().chosen() == 0 && a.p.presets().macros()[0].name == Player().p.presets().macros()[0].name);
}
