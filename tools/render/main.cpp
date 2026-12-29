#include "Render.h"
#include "measure/Json.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

using namespace tkt;

static constexpr const char* usage = R"(Usage
  takatalvi-render --riff R [--preset P] --out X.wav --json X.json
                   [--rate 48000] [--block 128] [--seed 1] [--tail 2] [--stems]
      Plays a riff and measures it. --stems also writes X.string.wav, the signal before the amp.
      Without --preset, or with "--preset default", every parameter has its default.

  takatalvi-render --alias-test [--preset P] [--rate 48000] [--block 128] [--json X.json]
      A 5 kHz tone through the amp at full drive. Reports what folds back under it.

  takatalvi-render --measure X.wav [--json X.json]
      Loudness, peaks, spectrum and pitch of a recording.

Exit code: 0 done, 1 a file is wrong or cannot be used, 2 the command line is wrong.
)";

struct UsageError : std::runtime_error { using std::runtime_error::runtime_error; };
struct TextFailure : std::runtime_error { using std::runtime_error::runtime_error; };

struct Options
{
    std::string preset, riff, out, json, measure;
    bool stems = false, alias = false;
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
        else if (a == "--out") o.out = next();
        else if (a == "--json") o.json = next();
        else if (a == "--measure") o.measure = next();
        else if (a == "--rate") o.settings.rate = static_cast<int> (toNumber (a, next(), 8000, 384000, true));
        else if (a == "--block") o.settings.block = static_cast<int> (toNumber (a, next(), 1, 65536, true));
        else if (a == "--seed") o.settings.seed = static_cast<std::uint64_t> (toNumber (a, next(), 0, 4294967295.0, true));
        else if (a == "--tail") o.settings.tail = toNumber (a, next(), 0, 60, false);
        else throw UsageError ("unknown option " + a);
    }
    if (! o.alias && o.measure.empty())
    {
        if (o.riff.empty()) throw UsageError ("--riff is missing");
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

static int run (const Options& o)
{
    Preset preset;
    if (! o.preset.empty() && o.preset != "default") preset = load (o.preset, parsePreset);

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
            .array ("third_octaves");
        for (const auto& b : measure::thirdOctaves (mono, audio.sampleRate)) j.object().value ("hz", b.hz, 1).value ("db", b.db, 2).end();
        json = j.end().end().text();
    }
    else if (o.alias)
    {
        const auto engine = createEngine (Engine::Mode::Effect);
        const auto a = aliasTest (*engine, preset, o.settings.rate, o.settings.block);
        Json j;
        json = j.object().integer ("format", 1).value ("test", "alias").value ("preset", preset.name).integer ("rate", o.settings.rate)
                   .value ("tone_hz", a.toneHz).value ("tone_dbfs", a.toneDb, 2)
                   .value ("worst_alias_db", a.worstDb, 2).value ("worst_alias_hz", a.worstHz, 1)
                   .value ("total_alias_db", a.totalDb, 2).end().text();
    }
    else
    {
        const auto riff = load (o.riff, parseRiff);
        const auto engine = createEngine (Engine::Mode::Instrument);
        const auto audio = render (*engine, riff, preset, o.settings);
        if (! o.out.empty())
        {
            writeFile (o.out, wavBytes (audio.output));
            if (o.stems)
            {
                const auto dot = o.out.size() > 4 && o.out.ends_with (".wav") ? o.out.size() - 4 : o.out.size();
                writeFile (o.out.substr (0, dot) + ".string.wav", wavBytes ({ o.settings.rate, { audio.strings } }));
            }
        }
        if (! o.json.empty()) json = reportJson (analyse (audio, riff, o.settings), audio, riff, preset, o.settings);
        if (audio.droppedEvents > 0)
            std::cerr << "warning: " << audio.droppedEvents << " events were dropped, so the sound is incomplete\n";
    }

    if (! o.json.empty()) writeFile (o.json, json);
    else if (! json.empty()) std::cout << json;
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
