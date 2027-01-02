#include "Render.h"
#include "measure/Json.h"
#include <tkt/BoardText.h>
#include <tkt/ControllerText.h>
#include <tkt/Models.h>
#include <tkt/SixStrings.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <utility>

using namespace tkt;

static constexpr const char* usage = R"(Usage
  takatalvi-render --riff R [--bass B] [--drums D] [--preset P] --out X.wav --json X.json
                   [--solo guitar|bass|drums] [--stems] [--loops 1] [--drum-level -3]
                   [--rate 48000] [--block 128] [--seed 1] [--tail 2]
                   [--reorder SECONDS BOARD] [--reorder-bass SECONDS BOARD]
                   [--set SECONDS PARAMETER VALUE] [--cabinet C.wav]
      Plays a riff and measures it. The bass and the drums repeat until the riff is over.
      --drums takes a pattern file, or "simple" for a plain beat in the riff's metre. Drum sounds are
      for judging a riff only, and are not part of the plugin. --drum-level is their loudness against
      everything else, in LU.
      --solo plays one of them exactly as it plays in the whole.
      --stems also writes, beside X.wav: X.guitar-left.wav, X.guitar-right.wav, X.bass.wav and
      X.drums.wav, and the signal before the amp as X.string.wav, X.string-right.wav and X.string-bass.wav.
      With four takes also X.guitar-inner-left.wav, X.string-inner-left.wav and the same with -right.
      --reorder puts the guitar's pedals in another order while the riff plays, as a hand in the window
      would, for example --reorder 4.5 "routa.1 | kaiku.1", where the bar is the amp. "" empties the board.
      It may be given again and again, with later times.
      --set moves a parameter while the riff plays, for example --set 4.5 amp_model 1, with the names and
      values of a preset, macro_1 to macro_8 too. It may be given again and again, with later times.
      --cabinet is the recording that cab_model 5 plays through, one or two channels, up to 200 ms.
      If the preset locks the bass to the guitars, the bass plays along, unless there is a --bass.
      Without --preset, or with "--preset default", every parameter has its default.

  takatalvi-render --riff R --bass B [--drums simple] --package DIR [--lufs -16] [the options above]
      Writes a listening package: 1-riff.wav, 2-riff-bass.wav and 3-riff-bass-drums.wav, equally loud and
      under -1 dBTP, each with its measurements, and package.json.

  takatalvi-render --match LUFS --out-dir DIR A.wav B.wav ...
      Copies the files to DIR, equally loud and under -1 dBTP. If the target is too loud for that, all of
      them end up equally loud a little lower.

  takatalvi-render --alias-test [--preset P] [--rate 48000] [--block 128] [--json X.json]
      A 5 kHz tone through the preset's amp at full drive, without the cabinet. Reports what folds back under it.

  takatalvi-render --measure X.wav [--json X.json]
      Loudness, peaks, spectrum, pitch and clicks of a recording.

Exit code: 0 done, 1 a file is wrong or cannot be used, 2 the command line is wrong.
)";

static constexpr double ceiling = -1.0; // dBTP, the limit every factory preset has to keep

struct UsageError : std::runtime_error { using std::runtime_error::runtime_error; };
struct TextFailure : std::runtime_error { using std::runtime_error::runtime_error; };

struct Options
{
    std::string preset, riff, bass, drums, solo, out, json, measure, package, outDir, cabinet;
    std::vector<std::string> files;
    bool stems = false, alias = false;
    int loops = 1;
    double lufs = -16;
    std::optional<double> match;
    RenderSettings settings;
};

static double toNumber (const std::string& name, const std::string& text, double low, double high, bool whole)
{
    char* end = nullptr;
    const double v = std::strtod (text.c_str(), &end);
    if (text.empty() || *end != 0 || ! (v >= low && v <= high) || (whole && v != std::floor (v)))
        throw UsageError (name + " must be a " + (whole ? "whole " : "") + "number from " + std::to_string (static_cast<long long> (low))
                          + " to " + std::to_string (static_cast<long long> (high)) + ", not '" + text + "'");
    return v;
}

static Options parse (int argc, char** argv)
{
    Options o;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--stems") { o.stems = true; continue; }
        if (a == "--alias-test") { o.alias = true; continue; }

        const auto next = [&]() -> std::string
        {
            if (i + 1 >= argc) throw UsageError (a + " needs a value");
            return argv[++i];
        };
        if (a == "--preset") o.preset = next();
        else if (a == "--riff") o.riff = next();
        else if (a == "--bass") o.bass = next();
        else if (a == "--drums") o.drums = next();
        else if (a == "--solo") o.solo = next();
        else if (a == "--package") o.package = next();
        else if (a == "--out-dir") o.outDir = next();
        else if (a == "--loops") o.loops = static_cast<int> (toNumber (a, next(), 1, 64, true));
        else if (a == "--lufs") o.lufs = toNumber (a, next(), -60, 0, false);
        else if (a == "--match") o.match = toNumber (a, next(), -60, 0, false);
        else if (a == "--drum-level") o.settings.drumLevel = toNumber (a, next(), -40, 20, false);
        else if (a == "--out") o.out = next();
        else if (a == "--json") o.json = next();
        else if (a == "--measure") o.measure = next();
        else if (a == "--rate") o.settings.rate = static_cast<int> (toNumber (a, next(), 8000, 384000, true));
        else if (a == "--block") o.settings.block = static_cast<int> (toNumber (a, next(), 1, 65536, true));
        else if (a == "--seed") o.settings.seed = static_cast<std::uint64_t> (toNumber (a, next(), 0, 4294967295.0, true));
        else if (a == "--reorder" || a == "--reorder-bass")
        {
            Reorder r;
            r.seconds = toNumber (a, next(), 0, 36000, false);
            r.board = a == "--reorder" ? BoardKind::Guitar : BoardKind::Bass;
            std::string why;
            const auto order = parseBoard (next(), why);
            if (! order) throw UsageError (a + ": " + why);
            r.order = *order;
            if (! o.settings.reorders.empty() && r.seconds < o.settings.reorders.back().seconds) throw UsageError (a + ": the times must go up");
            o.settings.reorders.push_back (r);
        }
        else if (a == "--set")
        {
            Turn t;
            t.seconds = toNumber (a, next(), 0, 36000, false);
            const auto id = next();
            t.param = findParam (id);
            t.pedal = t.param == nullptr ? findPedalParam (id) : -1;
            const auto range = parameterRange (id);
            if (! range) throw UsageError (a + ": there is no parameter '" + id + "'");
            t.value = static_cast<float> (toNumber (a + " " + id, next(), static_cast<double> (range->min), static_cast<double> (range->max), range->steps > 0));
            if (! o.settings.turns.empty() && t.seconds < o.settings.turns.back().seconds) throw UsageError (a + ": the times must go up");
            o.settings.turns.push_back (t);
        }
        else if (a == "--cabinet") o.cabinet = next();
        else if (a == "--tail") o.settings.tail = toNumber (a, next(), 0, 60, false);
        else if (a.empty() || a[0] == '-') throw UsageError ("unknown option " + a);
        else o.files.push_back (a);
    }
    if (o.match)
    {
        if (o.files.empty() || o.outDir.empty()) throw UsageError ("--match needs --out-dir and at least one WAV file");
        return o;
    }
    if (! o.files.empty()) throw UsageError ("'" + o.files[0] + "' is not an option; files need one in front, such as --riff");
    if (! o.alias && o.measure.empty())
    {
        if (o.riff.empty()) throw UsageError ("--riff is missing");
        if (! o.package.empty())
        {
            if (o.bass.empty()) throw UsageError ("--package needs --bass");
            if (! o.solo.empty() || ! o.out.empty() || ! o.json.empty() || o.stems) throw UsageError ("--package chooses its own files; leave out --out, --json, --stems and --solo");
            return o;
        }
        if (! o.solo.empty() && o.solo != "guitar" && o.solo != "bass" && o.solo != "drums") throw UsageError ("--solo must be guitar, bass or drums, not '" + o.solo + "'");
        if (o.solo == "drums" && o.drums.empty()) throw UsageError ("--solo drums needs --drums");
        if (o.out.empty() && o.json.empty()) throw UsageError ("give --out, --json or both");
        if (o.stems && o.out.empty()) throw UsageError ("--stems needs --out");
    }
    return o;
}

template <typename Parser>
static auto load (const std::string& path, Parser parser)
{
    const auto text = readFile (path);
    std::vector<TextError> errors;
    auto result = parser (text, errors);
    if (! result)
    {
        std::string all;
        for (const auto& e : errors) all += (all.empty() ? "" : "\n") + describe (e, path);
        throw TextFailure (all);
    }
    return *result;
}

static std::optional<DrumPattern> loadDrums (const std::string& path, const Riff& riff)
{
    if (path.empty()) return {};
    if (path == "simple") return simpleBeat (riff.beatsPerBar, riff.beatUnit);
    return load (path, parseDrums);
}

static Impulse loadCabinet (const std::string& path)
{
    const auto audio = readWav (path);
    if (audio.channels.size() > 2) throw std::runtime_error (path + ": more than two channels");
    if (static_cast<double> (audio.channels[0].size()) > 0.2 * audio.sampleRate) throw std::runtime_error (path + ": longer than 200 ms");
    return { static_cast<double> (audio.sampleRate), audio.channels[0], audio.channels.size() == 2 ? audio.channels[1] : std::vector<float> {} };
}

static void warnIfDropped (const Rendered& a)
{
    if (a.droppedEvents > 0)
        std::cerr << "warning: " << a.droppedEvents << " events were dropped, so the sound is incomplete\n";
}

static void writeStems (const Rendered& a, const Session& session, const std::string& out)
{
    const auto base = out.ends_with (".wav") ? out.substr (0, out.size() - 4) : out;
    const auto one = [&] (Part p, const char* name, const char* string)
    {
        const auto i = static_cast<std::size_t> (p);
        writeFile (base + name, wavBytes (a.parts[i]));
        writeFile (base + string, wavBytes ({ a.output.sampleRate, { a.strings[i] } }));
    };
    if (session.guitar)
    {
        one (Part::GuitarLeft, ".guitar-left.wav", ".string.wav");
        one (Part::GuitarRight, ".guitar-right.wav", ".string-right.wav");
    }
    if (a.plays (Part::GuitarInnerLeft))
    {
        one (Part::GuitarInnerLeft, ".guitar-inner-left.wav", ".string-inner-left.wav");
        one (Part::GuitarInnerRight, ".guitar-inner-right.wav", ".string-inner-right.wav");
    }
    if (a.plays (Part::Bass)) one (Part::Bass, ".bass.wav", session.guitar ? ".string-bass.wav" : ".string.wav");
    if (session.drums) writeFile (base + ".drums.wav", wavBytes (a.drums));
}

static int runRender (Options o, Preset preset)
{
    auto riff = load (o.riff, parseRiff);
    if (preset.values[static_cast<std::size_t> (ParamId::GuitarModel)] == 1) riff = onSixStrings (riff); // as the riff player does
    const auto bass = o.bass.empty() ? std::optional<Riff>() : std::optional (load (o.bass, parseRiff));
    if (! o.cabinet.empty()) o.settings.cabinet = loadCabinet (o.cabinet);
    if (bass || o.solo == "guitar") preset.values[static_cast<std::size_t> (ParamId::BassLock)] = 0; // also where the bass is left out
    auto session = makeSession (riff, bass, loadDrums (o.drums, riff), o.loops);

    if (! o.package.empty())
    {
        std::filesystem::create_directories (o.package);
        struct Piece { std::string name; Session session; Rendered audio; };
        std::vector<Piece> pieces;
        const auto add = [&] (const char* name, bool withBass, bool withDrums)
        {
            auto s = session;
            if (! withBass) s.bass.reset();
            if (! withDrums) s.drums.reset();
            const auto engine = createEngine (Engine::Mode::Instrument);
            pieces.push_back ({ name, s, render (*engine, s, preset, o.settings) });
            warnIfDropped (pieces.back().audio);
        };
        if (! session.drums) session.drums = makeSession (riff, bass, simpleBeat (riff.beatsPerBar, riff.beatUnit), o.loops).drums;
        add ("1-riff", false, false);
        add ("2-riff-bass", true, false);
        add ("3-riff-bass-drums", true, true);

        std::vector<Audio> audio;
        for (const auto& p : pieces) audio.push_back (p.audio.output);
        const auto matching = matchLoudness (audio, o.lufs, ceiling);

        Json j;
        j.object().integer ("format", 1).value ("target_lufs", o.lufs, 2).value ("reached_lufs", matching.lufs, 2).value ("ceiling_dbtp", ceiling, 2).array ("files");
        for (std::size_t i = 0; i < pieces.size(); ++i)
        {
            auto& p = pieces[i];
            applyGain (p.audio.output, matching.gainsDb[i]);
            applyGain (p.audio.band, matching.gainsDb[i]);
            const auto report = analyse (p.audio, p.session, o.settings);
            writeFile (o.package + "/" + p.name + ".wav", wavBytes (p.audio.output));
            writeFile (o.package + "/" + p.name + ".json", reportJson (report, p.audio, p.session, preset, o.settings));
            j.object().value ("file", p.name + ".wav").value ("seconds", static_cast<double> (p.audio.output.channels[0].size()) / o.settings.rate, 1)
                .value ("gain_db", matching.gainsDb[i], 2).value ("integrated_lufs", report.loudness, 2).value ("true_peak_dbtp", report.truePeak, 2).end();
        }
        writeFile (o.package + "/package.json", j.end().end().text());
        std::cout << j.text();
        return 0;
    }

    // The seeds of the parts do not depend on each other, so leaving the others out changes nothing here.
    if (o.solo == "guitar") { session.bass.reset(); session.drums.reset(); }
    if (o.solo == "bass") { session.guitar.reset(); session.drums.reset(); }
    if ((o.solo == "guitar" && ! session.guitar) || (o.solo == "bass" && ! session.bass)) throw UsageError ("--solo " + o.solo + ": there is no " + o.solo + " to play");

    const auto engine = createEngine (Engine::Mode::Instrument);
    auto audio = render (*engine, session, preset, o.settings);
    if (o.solo == "drums") audio.output = audio.drums;
    warnIfDropped (audio);
    if (measure::Signal left = audio.output.channels[0]; std::max (measure::samplePeakDb (left), measure::samplePeakDb (audio.output.channels[1])) > 0)
        std::cerr << "warning: the output goes over full scale; --package or --match brings it down\n";
    if (! o.out.empty())
    {
        writeFile (o.out, wavBytes (audio.output));
        if (o.stems) writeStems (audio, session, o.out);
    }
    if (! o.json.empty()) writeFile (o.json, reportJson (analyse (audio, session, o.settings), audio, session, preset, o.settings));
    return 0;
}

static int runMatch (const Options& o)
{
    std::vector<Audio> pieces;
    for (const auto& f : o.files) pieces.push_back (readWav (f));
    const auto m = matchLoudness (pieces, *o.match, ceiling);
    std::filesystem::create_directories (o.outDir);
    for (std::size_t i = 0; i < pieces.size(); ++i)
    {
        const auto target = std::filesystem::path (o.outDir) / std::filesystem::path (o.files[i]).filename();
        for (const auto& f : o.files)
            if (std::filesystem::exists (target) && std::filesystem::equivalent (target, f))
                throw std::runtime_error (target.string() + " would overwrite a file that is being read; choose another --out-dir");
        applyGain (pieces[i], m.gainsDb[i]);
        writeFile (target.string(), wavBytes (pieces[i]));
        std::printf ("%s  %+.2f dB  %.2f LUFS\n", target.string().c_str(), m.gainsDb[i], m.lufs);
    }
    if (m.lufs < *o.match - 0.005) std::printf ("the target was too loud for a ceiling of %.0f dBTP, so all files are at %.2f LUFS\n", ceiling, m.lufs);
    return 0;
}

static int run (const Options& o)
{
    Preset preset;
    if (! o.preset.empty() && o.preset != "default") preset = load (o.preset, parsePreset);

    if (o.match) return runMatch (o);
    if (! o.alias && o.measure.empty()) return runRender (o, preset);

    std::string json;
    if (! o.measure.empty())
    {
        const auto audio = readWav (o.measure);
        std::vector<measure::Signal> channels (audio.channels.begin(), audio.channels.end());
        if (channels.size() > 2) throw std::runtime_error (o.measure + ": more than two channels");
        std::vector<float> mono (channels[0].size());
        double truePeak = measure::kFloorDb, samplePeak = measure::kFloorDb;
        for (const auto& c : channels)
        {
            truePeak = std::max (truePeak, measure::truePeakDb (c));
            samplePeak = std::max (samplePeak, measure::samplePeakDb (c));
            for (std::size_t i = 0; i < mono.size(); ++i) mono[i] += c[i] / static_cast<float> (channels.size());
        }
        Json j;
        j.object().integer ("format", 1).integer ("rate", audio.sampleRate).value ("seconds", static_cast<double> (mono.size()) / audio.sampleRate)
            .value ("integrated_lufs", measure::loudness (channels, audio.sampleRate), 2)
            .value ("true_peak_dbtp", truePeak, 2).value ("sample_peak_dbfs", samplePeak, 2)
            .value ("pitch_hz", measure::pitch (measure::Signal (mono).first (std::min (mono.size(), static_cast<std::size_t> (audio.sampleRate) * 2)), audio.sampleRate))
            .array ("clicks");
        for (const auto& c : measure::clicks (mono, audio.sampleRate)) j.object().value ("time_s", c.seconds, 4).value ("step_dbfs", c.stepDb, 1).value ("sharpness_db", c.sharpness, 1).end();
        j.end().array ("third_octaves");
        for (const auto& b : measure::thirdOctaves (mono, audio.sampleRate)) j.object().value ("hz", b.hz, 1).value ("db", b.db, 2).end();
        json = j.end().end().text();
    }
    else
    {
        Engine::Kinds amps;
        for (const auto kind : { AmpKind::Clean, AmpKind::Crunch, AmpKind::Modern, AmpKind::Industrial }) amps.add (makeGuitarAmp (kind));
        Engine engine (Engine::GuitarChain { nullptr, std::move (amps), nullptr });
        const auto a = aliasTest (engine, preset, o.settings.rate, o.settings.block);
        Json j;
        json = j.object().integer ("format", 1).value ("test", "alias").value ("preset", preset.name).integer ("rate", o.settings.rate)
                   .value ("tone_hz", a.toneHz).value ("tone_dbfs", a.toneDb, 2)
                   .value ("worst_alias_db", a.worstDb, 2).value ("worst_alias_hz", a.worstHz, 1)
                   .value ("total_alias_db", a.totalDb, 2).end().text();
    }

    if (! o.json.empty()) writeFile (o.json, json);
    else std::cout << json;
    return 0;
}

int main (int argc, char** argv)
{
    if (argc < 2 || std::string (argv[1]) == "--help") { std::cout << usage; return argc < 2 ? 2 : 0; }
    try { return run (parse (argc, argv)); }
    catch (const UsageError& e) { std::cerr << "error: " << e.what() << "\n\n" << usage; return 2; }
    catch (const TextFailure& e) { std::cerr << e.what() << "\n"; return 1; }
    catch (const std::exception& e) { std::cerr << "error: " << e.what() << "\n"; return 1; }
}
