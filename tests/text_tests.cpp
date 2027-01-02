#include "Test.h"
#include <tkt/ControllerText.h>
#include "measure/Wav.h"
#include <tkt/BoardText.h>
#include <tkt/PedalParams.h>
#include <tkt/PresetText.h>
#include <tkt/RiffText.h>
#include <tkt/Rng.h>
#include <algorithm>
#include <set>
#include <tuple>

using namespace tkt;

static const std::string header = "format: 1\nname: T\ntype: riff\nbpm: 120\nmeter: 4/4\nbars: 2\ntuning: standard\nroot: C#1\n\n";

/** The first error for a riff that has this event on line 10. */
static std::string eventError (const std::string& event)
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (header + event + "\n", errors);
    return riff ? "no error" : describe (errors.at (0), "x.riff");
}

static void expect (const std::string& got, const std::string& start)
{
    std::cout << "    " << got << "\n";
    CHECK (got.compare (0, start.size(), start) == 0);
}

TEST ("text", "a good riff is read as written")
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (header + "1.1.0 9 0 d 1 0.5 1 # comment\r\n\n1.2.480 1 24 u 0 1 0 pinch\n2.4.0 3 2 d 0 1 0.5 bend=200\n", errors);
    CHECK (riff.has_value() && errors.empty());
    if (! riff) return;
    CHECK (riff->events.size() == 3 && riff->root == 25 && riff->tuning.midi[0] == 25);
    CHECK (riff->events[0].string == 0 && riff->events[0].art == Articulation::PalmMute && riff->events[0].line == 10);
    CHECK (riff->events[1].string == 8 && riff->events[1].start == 1.5 && riff->events[1].art == Articulation::PinchHarmonic && riff->events[1].up);
    CHECK (riff->events[2].bendCents == 200 && riff->events[2].start == 7);
    CHECK_NEAR ("seconds", riff->seconds(), 4, 1e-12);

    const auto timed = scheduleRiff (*riff, 48000, 0.2f);
    CHECK (timed.size() == 6);
    CHECK (timed[1].isRelease && timed[1].time == 12000);
}

TEST ("text", "a riff holds the kill switch down for so many beats, and never twice at once")
{
    std::vector<TextError> errors;
    const auto riff = parseRiff (header + "1.1.0 9 0 d 0 8 1\n2.1.0 kill 1\n1.2.480 kill 0.25 # a stutter\n1.3.0 kill 0.5\n1.3.480 kill 0.5\n", errors);
    CHECK (riff.has_value() && errors.empty());
    if (! riff) return;
    CHECK (riff->events.size() == 1 && riff->kills.size() == 4);
    CHECK (riff->kills[0].start == 1.5 && riff->kills[0].length == 0.25 && riff->kills[0].line == 12 && riff->kills[3].start == 4); // by time
    // Two that touch are one: no click of a contact between them.
    const auto timed = scheduleKills (*riff, 48000);
    const std::array want { std::pair { 36000, true }, std::pair { 42000, false }, std::pair { 48000, true }, std::pair { 72000, false }, std::pair { 96000, true }, std::pair { 120000, false } };
    CHECK (timed.size() == want.size() && std::equal (timed.begin(), timed.end(), want.begin(), [] (const TimedKill& t, const auto& w) { return t.time == w.first && t.down == w.second; }));

    expect (eventError ("1.1.0 kill"), "x.riff:10: the kill switch needs how long it is down, in beats");
    expect (eventError ("1.1.0 kill 0"), "x.riff:10: the kill switch needs how long it is down, in beats");
    expect (eventError ("3.1.0 kill 1"), "x.riff:10: bar 3 is outside the riff");
    expect (eventError ("2.4.0 kill 1.5"), "x.riff:10: the kill switch is held past the end of the riff");
    expect (eventError ("1.1.0 kill 1\n1.1.480 kill 1"), "x.riff:11: the kill switch is already down, since line 10");
    std::string bass = header;
    bass.replace (bass.find ("type: riff"), 10, "type: bass");
    CHECK (! parseRiff (bass + "1.1.0 kill 1\n", errors) && errors.size() == 1 && errors[0].message.starts_with ("only a guitar has a kill switch"));
}

TEST ("text", "mistakes name the file, the line and the cure")
{
    expect (eventError ("1.1.0 9 0 d 1 0.5"), "x.riff:10: expected 7 or 8 columns");
    expect (eventError ("3.1.0 9 0 d 1 0.5 1"), "x.riff:10: bar 3 is outside the riff");
    expect (eventError ("1.5.0 9 0 d 1 0.5 1"), "x.riff:10: beat 5 is outside the bar");
    expect (eventError ("1.1.960 9 0 d 1 0.5 1"), "x.riff:10: tick 960 is outside the beat");
    expect (eventError ("1.1 9 0 d 1 0.5 1"), "x.riff:10: position must be bar.beat.tick");
    expect (eventError ("1.1.0 10 0 d 1 0.5 1"), "x.riff:10: string must be 1 (highest) to 9 (lowest)");
    expect (eventError ("1.1.0 9 25 d 1 0.5 1"), "x.riff:10: fret must be 0 to 24");
    expect (eventError ("1.1.0 9 0 x 1 0.5 1"), "x.riff:10: stroke must be d (down) or u (up)");
    expect (eventError ("1.1.0 9 0 d 1,0 0.5 1"), "x.riff:10: palm must be 0 to 1");
    expect (eventError ("1.1.0 9 0 d 1 0 1"), "x.riff:10: length must be");
    expect (eventError ("1.1.0 9 0 d 1 0.5 1 wobble"), "x.riff:10: unknown articulation 'wobble'");
    expect (eventError ("1.1.0 3 7 d 0 2 1 slide bend=100 pull"), "x.riff:10: 'pull' cannot follow another articulation");
    expect (eventError ("1.1.0 3 7 d 0 2 1 over=1"), "x.riff:10: over=, wait= and back= belong to a bend");
    expect (eventError ("1.1.0 3 7 d 0 2 1 bend=200 over=1 back=0.5"), "x.riff:10: a bend goes back after it has arrived");
    expect (eventError ("1.1.0 3 7 d 0 2 1 vibrato=900"), "x.riff:10: a vibrato is 5 to 200 cents wide");
    expect (eventError ("1.1.0 3 7 d 0 2 1 fall=1"), "x.riff:10: a fall is 20 to 1200 cents");
    expect (eventError ("2.4.0 9 0 d 1 2 1"), "x.riff:10: the note runs past the end");
    expect (eventError ("1.1.0 9 0 d 1 1 1\n1.1.0 9 3 d 1 1 1"), "x.riff:11: string 9 is already struck");
    expect (eventError ("1.1.0 9 1 d 0 2 1\n1.2.0 8 9 d 0 1 1"), "x.riff:11: one hand cannot hold fret 1 (line 10) and fret 9 (line 11)");

    std::vector<TextError> errors;
    CHECK (! parseRiff ("format: 2\nname: T\ntype: riff\nbpm: fast\nmeter: 4/4\nbars: 2\ntuning: H1\nspeed: 3\n\n", errors));
    CHECK (errors.size() == 5); // unknown key, no root, format, bpm, tuning
    for (const auto& e : errors) std::cout << "    " << describe (e, "y.riff") << "\n";
}

TEST ("text", "what a finger does stands after the articulation, and is timed in beats")
{
    std::vector<TextError> errors;
    const auto riff = parseRiff ("format: 1\nname: T\ntype: solo\nbpm: 120\nmeter: 4/4\nbars: 1\ntuning: standard\nroot: C#1\n\n"
                                 "1.1.0 3 7 d 0 2 0.6 slide bend=200 over=0.5 back=1.5 vibrato=40 fall=300\n1.3.0 3 9 d 0 1 0.6 vibrato=25\n1.4.0 3 9 d 0 1 0.6 vibrato", errors);
    CHECK (riff && errors.empty());
    if (! riff) return;
    const auto timed = scheduleRiff (*riff, 48000, 0.2f);
    const auto& s = timed[0].stroke;
    CHECK (s.art == Articulation::Slide && s.bendCents == 200.0f);
    CHECK_NEAR ("the bend, s", s.finger.bendSeconds, 0.25, 1e-6);
    CHECK_NEAR ("back, s", s.finger.backSeconds, 0.75, 1e-6);
    CHECK (s.finger.shakeCents == 40.0f && s.finger.fallCents == 300.0f);
    CHECK (riff->events[1].art == Articulation::Vibrato && riff->events[1].shakeCents == 25.0f);
    CHECK (riff->events[2].art == Articulation::Vibrato && riff->events[2].shakeCents == 0.0f);
}

TEST ("text", "an odd metre counts its own beats, and a new stroke takes a string over")
{
    std::vector<TextError> errors;
    const auto riff = parseRiff ("format: 1\nname: T\ntype: bass\nbpm: 120\nmeter: 7/8\nbars: 1\ntuning: B0 E1 A1 D2 G2\nroot: B0\n\n1.1.0 5 0 d 0 3 1\n1.3.0 5 0 d 0 1 1\n", errors);
    CHECK (riff.has_value());
    if (! riff) return;
    CHECK_NEAR ("seconds", riff->seconds(), 7 * 0.25, 1e-12);
    const auto timed = scheduleRiff (*riff, 48000, 0.2f);
    CHECK (timed.size() == 3 && ! timed[1].isRelease && timed[1].time == 24000 && timed[2].isRelease);
}

TEST ("text", "presets read parameters and refuse unknown or wild ones")
{
    std::vector<TextError> errors;
    const auto p = parsePreset ("format: 1\nname: A\noutput_gain: -6.5\n", errors);
    CHECK (p.has_value() && p->values[static_cast<std::size_t> (ParamId::OutputGain)] == -6.5f);
    CHECK (! parsePreset ("format: 1\nname: A\noutput_gain: 60\nloudness: 1\n", errors));
    CHECK (errors.size() == 2 && errors[0].line == 3 && errors[1].line == 4);
}

TEST ("text", "presets read boards and pedals")
{
    std::vector<TextError> errors;
    const auto p = parsePreset ("format: 1\nname: A\nboard: routa.1 pakkanen.1 | kaiku.1\nbass_board: paine.2 |\nped_routa_1_on: 0\nped_kaiku_1_mode: 1\n", errors);
    CHECK (p.has_value() && boardText (p->board) == "routa.1 pakkanen.1 | kaiku.1" && boardText (p->bassBoard) == "paine.2 |");
    CHECK (p.has_value() && p->pedals[static_cast<std::size_t> (findPedalParam ("ped_routa_1_on"))] == 0 && p->pedals[static_cast<std::size_t> (findPedalParam ("ped_kaiku_1_mode"))] == 1);
    const auto plain = parsePreset ("format: 1\nname: A\nboard:\n", errors);
    CHECK (plain.has_value() && plain->board == BoardOrder {} && plain->pedals == Preset::pedalDefaults());

    CHECK (! parsePreset ("format: 1\nname: A\nboard: routa.1\n", errors) && errors.size() == 1 && errors[0].line == 3);
    errors.clear();
    CHECK (! parsePreset ("format: 1\nname: A\nboard: routa.1 |\nbass_board: | routa.1\n", errors) && errors.size() == 1);
    errors.clear();
    CHECK (! parsePreset ("format: 1\nname: A\nped_routa_1_on: 0.5\nped_routa_3_on: 1\nped_kaiku_1_mode: 9\n", errors) && errors.size() == 3);
    for (const auto& e : errors) std::cout << "    " << describe (e, "bad.preset") << "\n";
}

TEST ("text", "the macros of a preset are named, rest somewhere, and add to knobs only")
{
    std::vector<TextError> errors;
    const std::string head = "format: 1\nname: A\n";
    const auto p = parsePreset (head + "group: rhythm\nuse: Low chugs\namp_low: 0.45\nmacro 1: Weight 0.4 | amp_low 0.5 | ped_napa_1_mud -0.3 | guitar_level 6\nmacro 8: Air 0 | cab_distance 0.8\nmacro_8: 0.25\n", errors);
    CHECK (p.has_value() && errors.empty());
    if (! p) return;
    CHECK (p->group == "rhythm" && p->use == "Low chugs" && p->macros[0].name == "Weight" && p->macros[0].targets.size() == 3 && p->macros[1] == Macro {});
    const auto value = [&] (ParamId id) { return p->values[static_cast<std::size_t> (id)]; };
    CHECK (value (ParamId::Macro1) == 0.4f && value (ParamId::Macro2) == 0.5f && value (ParamId::Macro8) == 0.25f && value (ParamId::AmpLow) == 0.45f);

    const MacroTable table (p->macros);
    std::vector<float> params (kNumParams, 9.0f), pedals (pedalParams().size(), 9.0f);
    const auto added = [&] (ParamId id) { return params[static_cast<std::size_t> (id)]; };
    table.add ({ 0.4f, 1, 1, 1, 1, 1, 1, 0 }, params.data(), pedals.data());
    CHECK (std::all_of (params.begin(), params.end(), [] (float v) { return v == 0; }) && std::all_of (pedals.begin(), pedals.end(), [] (float v) { return v == 0; }));
    table.add ({ 1, 0, 0, 0, 0, 0, 0, 0.5f }, params.data(), pedals.data());
    CHECK_NEAR ("weight, all the way up: low", added (ParamId::AmpLow), 0.3, 1e-6);
    CHECK_NEAR ("guitars", added (ParamId::GuitarLevel), 3.6, 1e-6);
    CHECK_NEAR ("mud", pedals[static_cast<std::size_t> (findPedalParam ("ped_napa_1_mud"))], -0.18, 1e-6);
    CHECK_NEAR ("air, half way up: distance", added (ParamId::CabDistance), 0.4, 1e-6);

    for (const auto* wrong : { "macro 9: A 0.5 | amp_low 1", "macro 1: A | amp_low 1", "macro 1: A 2 | amp_low 1", "macro 1: A 0.5", "macro 1: A 0.5 | amp_low", "macro 1: A 0.5 | amp_low 1.5",
                               "macro 1: A 0.5 | amp_model 1", "macro 1: A 0.5 | ped_routa_1_on 1", "macro 1: A 0.5 | macro_2 1", "macro 1: A 0.5 | amp_low 1 | amp_low 1", "macro 1: Much too long 0.5 | amp_low 1", "macro 1: A 0.5 | nothing 1" })
    {
        errors.clear();
        CHECK (! parsePreset (head + wrong + "\n", errors) && errors.size() == 1 && errors[0].line == 3);
        if (! errors.empty()) std::cout << "    " << describe (errors[0], "bad.preset") << "\n";
    }
}

TEST ("text", "a preset that is written reads back the same to the last bit")
{
    Rng rng (7);
    const auto any = [&] { return rng.uniform(); };
    int longest = 0;
    for (int round = 0; round < 50; ++round)
    {
        Preset p;
        p.name = "Round " + std::to_string (round);
        p.use = "To see # nothing get lost";
        for (const auto& info : paramTable())
            if (any() < 0.5f) p.values[static_cast<std::size_t> (info.param)] = info.steps > 0 ? static_cast<float> (static_cast<int> (any() * 0.999f * static_cast<float> (info.steps))) : info.min + any() * (info.max - info.min);
        for (std::size_t i = 0; i < p.pedals.size(); ++i)
            if (const auto& info = pedalParams()[i]; any() < 0.5f) p.pedals[i] = info.steps > 0 ? static_cast<float> (static_cast<int> (any() * 0.999f * static_cast<float> (info.steps))) : any();
        std::string why;
        p.board = parseBoard ("routa.1 ahjo.2 | kaiku.1", why).value();
        p.macros[2] = { "Two words", any(), { { "amp_drive", any() - 1.0f }, { "ped_ahjo_2_gain", 0.0001f + 0.9f * any() } } };
        const auto text = writePreset (p);
        longest = std::max (longest, static_cast<int> (text.size()));
        std::vector<TextError> errors;
        const auto back = parsePreset (text, errors);
        CHECK (back && back->values == p.values && back->pedals == p.pedals && back->board == p.board && back->bassBoard == p.bassBoard && back->macros == p.macros && back->name == p.name && back->use == "To see   nothing get lost");
        for (const auto& e : errors) std::cout << "    " << describe (e, "round.preset") << "\n";
    }
    std::cout << "    " << longest << " bytes at the most, " << writePreset ({}).size() << " for nothing but defaults\n";
}

TEST ("text", "choices in a preset are whole numbers from 0, and their names stand in the error")
{
    std::vector<TextError> errors;
    const auto good = parsePreset ("format: 1\nname: A\namp_model: 2\nguitar_takes: 1\nmachine_level: 0.5\n", errors);
    CHECK (good && errors.empty() && good->values[static_cast<std::size_t> (ParamId::AmpModel)] == 2.0f && good->values[static_cast<std::size_t> (ParamId::GuitarTakes)] == 1.0f);
    // What an old preset does not say is what it always was.
    CHECK (good->values[static_cast<std::size_t> (ParamId::CabModel)] == 0.0f && good->values[static_cast<std::size_t> (ParamId::BassAmp)] == 1.0f);
    for (const auto* wrong : { "amp_model: 4", "amp_model: 1.5", "amp_model: -1", "guitar_takes: four" })
        CHECK (! parsePreset ("format: 1\nname: A\n" + std::string (wrong) + "\n", errors));
    CHECK (errors.size() == 4);
    for (const auto& e : errors) std::cout << "    " << describe (e, "bad.preset") << "\n";
    CHECK (errors[0].message == "'amp_model' must be 0 (Clean), 1 (Crunch), 2 (Modern) or 3 (Industrial), not '4'");
}

TEST ("text", "every choice has as many names as steps, and its default is one of them")
{
    int choices = 0;
    for (const auto& p : paramTable())
    {
        if (p.steps == 0) { CHECK (p.choices[0].empty()); continue; }
        ++choices;
        CHECK (p.steps <= kMaxChoices && p.min == 0.0f && p.max == static_cast<float> (std::max (p.steps, p.places) - 1) && p.def < static_cast<float> (p.steps));
        for (int i = 0; i < kMaxChoices; ++i) CHECK (p.choices[static_cast<std::size_t> (i)].empty() == (i >= p.steps));
    }
    CHECK_NEAR ("choices", choices, 12, 0);
}

TEST ("text", "amps, cabinets and guitars have 16 places in a host, and each one keeps its own")
{
    // PERMANENT from the first public release: only ever add a name at the end of a list.
    const std::vector<std::string> amps { "Clean", "Crunch", "Modern", "Industrial" };
    const std::vector<std::string> cabinets { "Closed four", "Open two", "Boxy", "Old four", "Fifteens", "Own" }, guitars { "Nine-string", "Six-string" };
    for (const auto& [param, names, usual] : { std::tuple { ParamId::AmpModel, amps, 3.0f }, std::tuple { ParamId::CabModel, cabinets, 0.0f }, std::tuple { ParamId::GuitarModel, guitars, 0.0f } })
    {
        const auto& p = paramInfo (param);
        CHECK (p.places == 16 && p.min == 0.0f && p.max == 15.0f && p.def == usual && p.instrument && p.effect == (param != ParamId::GuitarModel));
        CHECK (p.steps == static_cast<int> (names.size()));
        for (int i = 0; i < p.steps && i < static_cast<int> (names.size()); ++i) CHECK (p.choices[static_cast<std::size_t> (i)] == names[static_cast<std::size_t> (i)]);
        for (int i = 0; i < 16; ++i) CHECK (settled (p, static_cast<float> (i)) == (i < p.steps ? static_cast<float> (i) : p.def)); // a spare one is the usual one
        // No preset names a spare place, and no controller goes there.
        std::vector<TextError> errors;
        CHECK (! parsePreset ("format: 1\nname: A\n" + std::string (p.id) + ": " + std::to_string (p.steps) + "\n", errors) && errors.size() == 1);
        CHECK (tieFor (21, p.id).from == 0.0f && tieFor (21, p.id).to == static_cast<float> (p.steps - 1));
    }
    CHECK (paramInfo (ParamId::CabModel).choices[kOwnCabinet] == "Own");
}

TEST ("text", "what a controller does is a small text that reads back the same")
{
    std::vector<TextError> errors;
    const auto map = parseControllers ("format: 1\nname: Eight knobs\n# a comment\ncc 21: amp_drive\ncc 7: guitar_level -24 0\n"
                                       "cc 21: ped_routa_1_threshold 1 0.25\n", errors);
    CHECK (map && errors.empty() && map->name == "Eight knobs" && map->ties.size() == 3);
    for (const auto& e : errors) std::cout << "    " << describe (e, "good.controllers") << "\n";
    if (! map) return;
    CHECK ((map->ties[0] == ControllerTie { 21, "amp_drive", 0, 1 }) && (map->ties[1] == ControllerTie { 7, "guitar_level", -24, 0 }));
    const auto text = writeControllers (*map);
    CHECK (text == "format: 1\nname: Eight knobs\ncc 7: guitar_level -24 0\ncc 21: amp_drive\ncc 21: ped_routa_1_threshold 1 0.25\n");
    const auto again = parseControllers (text, errors);
    CHECK (again && writeControllers (*again) == text);
    CHECK (parseControllers ("cc 21: amp_drive", errors).has_value() && parseControllers ("", errors)->ties.empty());

    CHECK (! parseControllers ("cc 120: amp_drive\ncc 1: nothing\nknob 3: amp_drive\ncc 2: amp_drive 0\ncc 3: guitar_level -200 0\n"
                               "cc 4: amp_low\ncc 5: amp_low\nformat: 2\nhello", errors));
    CHECK_NEAR ("errors found in nine lines", static_cast<double> (errors.size()), 8, 0);
    for (const auto& e : errors) std::cout << "    " << describe (e, "bad.controllers") << "\n";
}

TEST ("text", "the IDs of the pedals: 180, and the first and last of them")
{
    const auto& all = pedalParams();
    CHECK (all.size() == 180 && all.front().id == "ped_routa_1_on" && all[90].id == "ped_routa_2_on");
    std::set<std::string> ids;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        ids.insert (all[i].id);
        CHECK (findPedalParam (all[i].id) == static_cast<int> (i) && all[i].def >= 0 && all[i].def <= all[i].max());
    }
    CHECK (ids.size() == all.size());
}

TEST ("text", "names and hints are in US English, and the IDs keep the spelling they were saved with")
{
    std::vector<std::string> shown;
    for (const auto& p : paramTable())
    {
        shown.emplace_back (p.name);
        for (const auto c : p.choices) shown.emplace_back (c);
    }
    for (const auto& p : pedalParams())
    {
        shown.emplace_back (p.name);
        shown.emplace_back (pedalInfo (p.pedal.type).job);
        for (const auto m : pedalInfo (p.pedal.type).modes) shown.emplace_back (m);
    }
    for (const auto& s : shown)
        for (const auto* british : { "olour", "qualis", "etre", "entre", "avour", "ehaviour", "Grey", "grey", "odelled", "icence" })
        {
            if (s.find (british) != std::string::npos) std::cout << "    '" << s << "' has '" << british << "' in it\n";
            CHECK (s.find (british) == std::string::npos);
        }
    for (const auto* id : { "ped_revontuli_1_colour", "ped_revontuli_2_colour" }) // PERMANENT
    {
        const int i = findPedalParam (id);
        CHECK (i >= 0 && std::string (pedalParams()[static_cast<std::size_t> (std::max (i, 0))].name).ends_with ("Color"));
    }
}

TEST ("text", "parameter IDs are unique and still the published ones")
{
    std::string all;
    for (const auto& p : paramTable()) all += std::string (p.id) + " ";
    CHECK (all == "output_gain input_gain amp_drive palm_depth pick_position "
                  "gate_threshold gate_release amp_low amp_mid amp_high amp_tight amp_level cab_position cab_distance "
                  "guitar_level guitar_width bass_level bass_drive bass_low bass_high bass_tone master_amount "
                  "guitar_pickup guitar_takes amp_model cab_model strum_mode bass_hand bass_amp bass_lock "
                  "machine_level machine_sine machine_saw machine_noise machine_octave machine_decay machine_tone "
                  "keys_play macro_1 macro_2 macro_3 macro_4 macro_5 macro_6 macro_7 macro_8 guitar_touch guitar_kill guitar_model "); // add at the end, never change
}
