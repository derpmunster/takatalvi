// A stand-in FL Studio. Loads a native plugin the way FL does, and plays it, slides it, automates it, saves
// it, and opens and closes its window. How FL behaves is taken from Image-Line's SDK and from a synth of the
// same owner that runs in the real one. It is still not FL: see the README for what only the real one shows.
//
//   tkt_fl_host <plugin file> <generator|effect> <work folder> [window]     exit code 0: every check passed
#if defined(_WIN32)
 #include <windows.h>
 #include <mmsystem.h>
 #include <mmreg.h>
#else
 #include <dlfcn.h>
#endif
#include "AudioThreadWatch.h"
#include "HostWindow.h"
#include "Script.h"
#include "measure/Measure.h"
#include <fp_plugclass.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace measure = tkt::measure;

int failed = 0;
const auto began = std::chrono::steady_clock::now();
void check (bool ok, const std::string& what)
{
    const auto seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count();
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << "  (" << std::lround (seconds) << " s)" << std::endl;
    if (! ok) ++failed;
}
template <typename... T> void say (const T&... parts)
{
    std::cout << "      ";
    ((std::cout << parts), ...);
    std::cout << std::endl;
}

/** Crashes and hangs end the program with a word, not with a dialog or in silence. */
std::atomic<const char*> step { "starting" };
void watchOver()
{
   #if defined(_WIN32)
    SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    SetUnhandledExceptionFilter ([] (EXCEPTION_POINTERS* x) -> LONG
    {
        HMODULE module = nullptr;
        char name[MAX_PATH] = "?";
        const auto at = reinterpret_cast<LPCSTR> (x->ExceptionRecord->ExceptionAddress);
        if (GetModuleHandleExA (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, at, &module))
            GetModuleFileNameA (module, name, MAX_PATH);
        std::printf ("FAIL  crash %08lx at %s+%llx while %s\n", x->ExceptionRecord->ExceptionCode, name,
                     static_cast<unsigned long long> (at - reinterpret_cast<LPCSTR> (module)), step.load());
        std::fflush (stdout);
        TerminateProcess (GetCurrentProcess(), 97);
        return EXCEPTION_EXECUTE_HANDLER;
    });
   #endif
    std::thread ([]
    {
        std::this_thread::sleep_for (std::chrono::seconds (240));
        std::printf ("FAIL  it hangs while %s\n", step.load());
        std::fflush (stdout);
        std::_Exit (98);
    }).detach();
}

//============================================================================== FL's stream for a project
struct Stream final : IStream
{
    std::vector<char> data;
    std::size_t at = 0;
    ULONG most = 1u << 30; ///< a stream may give less than it was asked for

    HRESULT STDMETHODCALLTYPE Read (void* to, ULONG n, ULONG* got) override
    {
        const auto k = std::min<std::size_t> ({ n, most, data.size() - at });
        std::memcpy (to, data.data() + at, k);
        at += k;
        tell (got, k);
        return k == n ? 0 : 1;
    }
    HRESULT STDMETHODCALLTYPE Write (const void* from, ULONG n, ULONG* put) override
    {
        data.insert (data.end(), static_cast<const char*> (from), static_cast<const char*> (from) + n);
        tell (put, n);
        return 0;
    }
    /** On a Mac the SDK's ULONG has 64 bits, and FL fills in 32 of them. */
    static void tell (ULONG* n, std::size_t v) { const auto w = static_cast<std::uint32_t> (v); if (n != nullptr) std::memcpy (n, &w, sizeof w); }

   #if defined(_WIN32)
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID, void**) override { return E_NOINTERFACE; }
   #else
    void QueryInterface() override {}
   #endif
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE Seek (LARGE_INTEGER, DWORD, ULARGE_INTEGER*) override { return 0; }
    HRESULT STDMETHODCALLTYPE SetSize (ULARGE_INTEGER) override { return 0; }
    HRESULT STDMETHODCALLTYPE CopyTo (IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*) override { return 0; }
    HRESULT STDMETHODCALLTYPE Commit (DWORD) override { return 0; }
    HRESULT STDMETHODCALLTYPE Revert() override { return 0; }
    HRESULT STDMETHODCALLTYPE LockRegion (ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return 0; }
    HRESULT STDMETHODCALLTYPE UnlockRegion (ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return 0; }
   #if defined(_WIN32)
    HRESULT STDMETHODCALLTYPE Stat (STATSTG*, DWORD) override { return 0; }
   #else
    HRESULT STDMETHODCALLTYPE Stat (void*, DWORD) override { return 0; }
   #endif
    HRESULT STDMETHODCALLTYPE Clone (IStream**) override { return 0; }
};

//============================================================================== FL itself
struct Host final : TFruityPlugHost
{
    struct Voice { TVoiceParams params {}; TVoiceHandle handle = FVH_Null; TFruityPlug* plugin = nullptr; int colour = 0; };

    Host() { HostVersion = 26001007; Flags = 0; AppHandle = {}; std::memset (Reserved, 0, sizeof Reserved); }

    intptr_t _stdcall Dispatcher (TPluginTag, intptr_t id, intptr_t, intptr_t value) override
    {
        static char edit[] = "Edit events", line[] = "-", clip[] = "Cr\xC3\xA9" "er un clip", link[] = "Verkn\xFCpfen";
        static TParamMenuEntry menu[] = { { edit, 0 }, { line, 0 }, { clip, 0 }, { link, FHP_Checked } };
        if (id == FHD_EditorResized) { ++resizes; if (onResize) onResize(); }
        if (id == FHD_SetDirty) ++dirty;
        if (id == FHD_SetLatency) latency = static_cast<int> (value);
        if (id == FHD_SetThreadSafe) threadSafe = value != 0;
        if (id == FHD_GetParamMenuEntry) { ++menus; return value < 4 ? reinterpret_cast<intptr_t> (&menu[value]) : 0; }
        if (id == FHD_AddNotesToPR)
        {
            const auto* all = reinterpret_cast<const TNotesParams*> (value);
            sent = { *all, { all->NoteParams, all->NoteParams + all->Count } };
        }
        if (id == FHD_GetMixingTime) { auto* t = reinterpret_cast<TFPTime*> (value); t->t = t->t2 = beat; }
        return 0;
    }
    void _stdcall OnParamChanged (TPluginTag, int index, int value) override { ++changes; lastChanged = index; lastValue = value; }
    void _stdcall OnHint (TPluginTag, char* text) override { const std::lock_guard<std::mutex> l (hintLock); hint = text; }
    void _stdcall ComputeLRVol_Old (float&, float&, int, float) override {}
    void _stdcall Voice_Release (intptr_t) override {}
    void _stdcall Voice_Kill (intptr_t tag, BOOL killHandle) override
    {
        ++kills;
        auto* v = reinterpret_cast<Voice*> (tag);
        const auto handle = v->handle;
        if (killHandle && handle != FVH_Null) v->plugin->Voice_Kill (handle);
        v->params = {}; // FL uses the memory again
        v->handle = FVH_Null;
    }
    int _stdcall Voice_ProcessEvent (intptr_t tag, intptr_t id, intptr_t, intptr_t) override { return id == FPV_GetColor ? reinterpret_cast<const Voice*> (tag)->colour : 0; }
    void _stdcall LockMix() override {}
    void _stdcall UnlockMix() override {}
    void _stdcall MIDIOut_Delayed (TPluginTag, intptr_t) override {}
    void _stdcall MIDIOut (TPluginTag, intptr_t) override {}
    void _stdcall AddWave_32FM_32FS_Ramp (void*, void*, int, float, float, float&, float&) override {}
    void _stdcall AddWave_32FS_32FS_Ramp (void*, void*, int, float, float, float&, float&) override {}
    bool _stdcall LoadSample (TSampleHandle&, char*, PWaveFormatExtensible, int) override { return false; }
    void* _stdcall GetSampleData (TSampleHandle, int&) override { return nullptr; }
    void _stdcall CloseSample (TSampleHandle) override {}
    int _stdcall GetSongMixingTime() override { return 0; }
    double _stdcall GetSongMixingTime_A() override { return 0; }
    double _stdcall GetSongPlayingTime() override { return 0; }
    void _stdcall OnControllerChanged (TPluginTag, intptr_t, intptr_t) override {}
    void* _stdcall GetSendBuffer (intptr_t) override { return nullptr; }
    void _stdcall PlugMsg_Delayed (TPluginTag, intptr_t) override {}
    void _stdcall PlugMsg_Kill (TPluginTag, intptr_t) override {}
    void _stdcall GetSampleInfo (TSampleHandle, PSampleInfo) override {}
    void _stdcall DistWave_32FM (int, int, void*, int, float, float, float) override {}
    void* _stdcall GetMixBuffer (int) override { return nullptr; }
    void* _stdcall GetInsBuffer (TPluginTag, int) override { return nullptr; }
    bool _stdcall PromptEdit (int, int, char*, char*, int&) override { return false; }
    void _stdcall SuspendOutput() override {}
    void _stdcall ResumeOutput() override {}
    void _stdcall GetSampleRegion (TSampleHandle, int, PSampleRegion) override {}
    void _stdcall ComputeLRVol (float& l, float& r, float pan, float vol) override { l = vol * std::min (1.0f, 1 - pan); r = vol * std::min (1.0f, 1 + pan); }
    void _stdcall LockPlugin (TPluginTag) override {}
    void _stdcall UnlockPlugin (TPluginTag) override {}
    void _stdcall LockMix_Shared_Old() override { ++mixLocks; }
    void _stdcall UnlockMix_Shared_Old() override { --mixLocks; }
    void _stdcall GetInBuffer (TPluginTag, intptr_t, PIOBuffer) override {}
    void _stdcall GetOutBuffer (TPluginTag, intptr_t, PIOBuffer) override {}
    TOutVoiceHandle _stdcall TriggerOutputVoice (TVoiceParams*, intptr_t, intptr_t) override { return -1; }
    void _stdcall OutputVoice_Release (TOutVoiceHandle) override {}
    void _stdcall OutputVoice_Kill (TOutVoiceHandle) override {}
    int _stdcall OutputVoice_ProcessEvent (TOutVoiceHandle, intptr_t, intptr_t, intptr_t) override { return 0; }

    std::atomic<int> kills { 0 }, changes { 0 }, lastChanged { -1 }, lastValue { 0 }, resizes { 0 }, menus { 0 }, mixLocks { 0 }, latency { -1 }, dirty { 0 };
    std::atomic<bool> threadSafe { false };
    struct { TNotesParams head {}; std::vector<TNoteParams> notes; } sent; ///< to the piano roll, the last time
    std::atomic<double> beat { 0 };
    std::mutex hintLock;
    std::string hint;
    void (*onResize)() = nullptr;
};

using Create = TFruityPlug* (_stdcall*) (TFruityPlugHost*, TPluginTag);
Host host;
Create create = nullptr;
bool generator = true;
std::string cabinetFile; ///< a recording of a cabinet, for the plugin to load

Create open (const char* path)
{
   #if defined(_WIN32)
    const auto module = LoadLibraryA (path);
    if (module == nullptr) { say ("error ", GetLastError()); return nullptr; }
    return reinterpret_cast<Create> (reinterpret_cast<void*> (GetProcAddress (module, "CreatePlugInstance")));
   #else
    void* module = dlopen (path, RTLD_NOW | RTLD_LOCAL);
    if (module == nullptr) { say (dlerror()); return nullptr; }
    return reinterpret_cast<Create> (dlsym (module, "CreatePlugInstance"));
   #endif
}

//============================================================================== a channel with the plugin in it
/** FL hands a plugin the level that it makes of a velocity, 0 to 128 and usually 100. */
float levelOf (float velocity) { return (std::pow (11.0f, velocity / 100) - 1) / 10; }

struct Channel
{
    TFruityPlug* plugin;
    std::vector<std::unique_ptr<Host::Voice>> voices;
    std::vector<float> left, right;
    float volume = 1; ///< the channel's knob

    explicit Channel (int rate = script::kRate) : plugin (create (&host, 42))
    {
        plugin->Dispatcher (FPD_SetSampleRate, 0, rate);
        const auto bpm = static_cast<float> (script::kTempo);
        int bits;
        std::memcpy (&bits, &bpm, sizeof bits);
        plugin->ProcessEvent (FPE_Tempo, bits, 0);
    }
    ~Channel() { plugin->DestroyObject(); }
    Channel (const Channel&) = delete;
    Channel& operator= (const Channel&) = delete;

    Host::Voice& on (float key, float velocity = 100, float pan = 0, float modX = 0, float modY = 0, int colour = 0)
    {
        voices.push_back (std::make_unique<Host::Voice>());
        auto& v = *voices.back();
        v.plugin = plugin;
        v.colour = colour;
        v.params.InitLevels = { pan, levelOf (velocity), key * 100, modX, modY };
        v.params.FinalLevels = { pan, volume * levelOf (velocity), key * 100 - 6000, modX, modY };
        v.handle = plugin->TriggerVoice (&v.params, reinterpret_cast<intptr_t> (&v));
        return v;
    }
    void off (Host::Voice& v) { if (v.handle != FVH_Null) plugin->Voice_Release (v.handle); }

    void block (int n)
    {
        float buffer[2048][2] = {};
        int length = n;
        {
            const AudioThreadWatch watch;
            plugin->Gen_Render (reinterpret_cast<PWAV32FS> (buffer), length);
        }
        for (int i = 0; i < n; ++i) { left.push_back (buffer[i][0]); right.push_back (buffer[i][1]); }
    }
    /** `each` runs before every block with the share of the time that has gone by. */
    template <typename Each> void run (double seconds, Each&& each, int size = 256)
    {
        const int total = static_cast<int> (seconds * script::kRate);
        for (int done = 0; done < total;)
        {
            each (static_cast<double> (done) / total);
            const int n = std::min (size, total - done);
            block (n);
            done += n;
        }
    }
    void run (double seconds) { run (seconds, [] (double) {}); }

    /** As a hand in the window does. */
    bool reorder (const char* board, bool bass = false) const { return plugin->Dispatcher (0x544b5401, bass ? 1 : 0, reinterpret_cast<intptr_t> (board)) == 1; }
    void undo() const { plugin->Dispatcher (0x544b5402, 0, 0); }
    void redo() const { plugin->Dispatcher (0x544b5402, 1, 0); }
    bool chooseRiff (int index) const { return plugin->Dispatcher (0x544b5403, index, 0) == 1; }
    /** By the name that projects save. Its number moves with every new riff. */
    bool chooseRiff (const char* id) const { return plugin->Dispatcher (0x544b5403, 0, reinterpret_cast<intptr_t> (id)) == 1; }
    bool sendRiff (bool bass) const { return plugin->Dispatcher (0x544b5406, bass ? 1 : 0, 0) == 1; }
    bool loadCabinet (const char* file) const { return plugin->Dispatcher (0x544b5404, 0, reinterpret_cast<intptr_t> (file)) == 1; }
    bool tie (const char* text) const { return plugin->Dispatcher (0x544b5405, 0, reinterpret_cast<intptr_t> (text)) == 1; }
    /** A controller, or pressure, as FL passes it on. */
    void midi (int number, int value) const
    {
        int m = number == script::kPressure ? 0xd0 | value << 8 : 0xb0 | number << 8 | value << 16;
        plugin->MIDIIn (m);
    }
    /** The value that shows this name, for a parameter with choices. */
    void choose (const std::string& parameter, const std::string& wanted) const
    {
        const int i = find (parameter);
        for (int v = 0; v <= 65536 && i >= 0; v += 128)
            if (name (FPN_ParamValue, i, v) == wanted) { set (i, v); return; }
        check (false, parameter + " has no " + wanted);
    }
    /** A switch goes from one of its places to the next. */
    bool isSwitch (int index) const { return (plugin->Dispatcher (FPD_GetParamInfo, index, 0) & PI_CantInterpolate) != 0; }

    std::vector<char> save() const { Stream s; plugin->SaveRestoreState (&s, 1); return s.data; }
    void reopen (const std::vector<char>& data, ULONG most = 1u << 30) const { Stream s; s.data = data; s.most = most; plugin->SaveRestoreState (&s, 0); }
    std::string name (int section, int index, int value = 0) const { char b[256] = "?"; plugin->GetName (section, index, value, b); return b; }
    int get (int index) const { return plugin->ProcessParam (index, 0, REC_GetValue); }
    void set (int index, int value, int flags = 0) const { plugin->ProcessParam (index, value, REC_UpdateValue | flags); }
    int find (const std::string& wanted) const
    {
        for (int i = 0; i < plugin->Info->NumParams; ++i) if (name (FPN_Param, i) == wanted) return i;
        return -1;
    }
    std::span<const float> last (double seconds) const { const auto n = static_cast<std::size_t> (seconds * script::kRate); return std::span<const float> (left).last (n); }
};

double rms (std::span<const float> x) { double e = 0; for (const float v : x) e += static_cast<double> (v) * static_cast<double> (v); return std::sqrt (e / static_cast<double> (x.size())); }
double db (double a, double b) { return 20 * std::log10 (std::max (a, 1e-12) / std::max (b, 1e-12)); }
bool clean (const std::vector<float>& x) { return std::all_of (x.begin(), x.end(), [] (float v) { return std::isfinite (v) && std::abs (v) <= 1.5f; }); }
/** The share of the sound over about 2 kHz, as a rough measure of brightness. */
double bright (std::span<const float> x)
{
    double low = 0, high = 0, all = 0;
    for (const float v : x) { low += 0.23 * (static_cast<double> (v) - low); const double h = static_cast<double> (v) - low; high += h * h; all += static_cast<double> (v) * static_cast<double> (v); }
    return high / std::max (all, 1e-20);
}
double cents (std::span<const float> x, double key)
{
    return measure::cents (measure::pitch (x, script::kRate).value_or (1), 440 * std::exp2 ((key - 69) / 12));
}

/** What a hand does to the boards while the script plays, and what the project has to begin with. */
struct Move { int at; bool bass; const char* board; };
const Move moves[] {
    { 60000, false, "pakkanen.1 kaiku.1 | routa.1" }, { 61000, false, "kaiku.1 | routa.1 pakkanen.1" }, { 61050, false, "| kaiku.1 usva.1" },
    { 120001, true, "napa.2 | paine.2" }, { 150000, false, "" }, { 150010, false, "usva.1 | kaiku.1 isku.2" }, { 300000, true, "" }, { 300000, false, "tuisku.1 | usva.1" },
};
void setUp (const Channel& c)
{
    // Settings far from the defaults. The pedals stay nearer to theirs, so that all of them still sound.
    const int own = c.find ("Routa 1 On");
    for (int i = 0; i < c.plugin->Info->NumParams; ++i)
        if (i < own)               c.set (i, 20000 + 1700 * i);
        else if (! c.isSwitch (i)) c.set (i, 28000 + 700 * (i % 13));
    c.set (c.find ("Output"), 52000);
    c.set (c.find ("Revontuli 1 Mode"), 65536);
    c.set (c.find ("Napa 2 On"), 0);
    // Of each kind another one than usual, and the user's own cabinet.
    c.choose ("Amp", "Crunch");
    c.choose ("Cabinet", "Own");
    bool more = c.loadCabinet (cabinetFile.c_str()) && ! c.loadCabinet ("nothing.wav") && c.tie (script::kTies) == generator && c.chooseRiff (1) == generator && ! c.tie ("cc 5: nothing");
    if (generator)
    {
        c.choose ("Pickup", "Thick");
        c.choose ("Takes", "Four");
        c.choose ("Bass hand", "Finger");
        c.choose ("Lock to guitar", "On");
    }
    check (more, "a cabinet is loaded, a riff chosen and controllers tied, and what makes no sense is refused");
    check (c.reorder ("routa.1 pakkanen.1 | revontuli.1 kaiku.1") && c.reorder ("napa.2 paine.2 |", true) == generator && ! c.reorder ("routa.1 routa.1 |"),
           "pedals are put on the boards, and an order that cannot be is refused");
}

//============================================================================== checks for both
void testBasics()
{
    step = "looking at the plugin";
    const Channel c;
    const auto& info = *c.plugin->Info;
    say (info.LongName, ", ", info.NumParams, " parameters, ", host.latency.load(), " samples late");
    check (c.plugin->HostTag == 42 && info.SDKVersion == CurrentSDKVersion && std::string (info.LongName).starts_with ("Takatalvi"), "FL makes a plugin of it");
    check ((info.Flags & FPF_NewVoiceParams) != 0 && ((info.Flags & FPF_Generator) != 0) == generator && host.latency >= 0, "it says what it is and how late it plays");
    if (generator) check (host.threadSafe && (info.Flags & FPF_CantSmartDisable) != 0, "it may play on a core of its own, and FL never puts it to sleep");

    // PERMANENT from the first public release: FL keeps an amp and a cabinet as one of sixteen places.
    const auto placed = [&] (const char* parameter, int place) { return c.name (FPN_ParamValue, c.find (parameter), (65536 * place + 7) / 15); };
    check (placed ("Amp", 0) == "Clean" && placed ("Amp", 3) == "Industrial" && placed ("Amp", 4) == "Spare 5" && placed ("Cabinet", 4) == "Fifteens" && placed ("Cabinet", 5) == "Own"
           && placed ("Cabinet", 15) == "Spare 16", "amps and cabinets have sixteen places, and the spare ones are at the end");

    std::set<std::string> names;
    bool all = true;
    int switches = 0;
    for (int i = 0; i < info.NumParams; ++i)
    {
        const auto name = c.name (FPN_Param, i);
        all &= ! name.empty() && names.insert (name).second && ! c.name (FPN_ParamValue, i, 30000).empty();
        const bool isSwitch = c.isSwitch (i);
        switches += isSwitch;
        for (const int v : { 0, 12345, 65536 }) { c.set (i, v); all &= std::abs (c.get (i) - v) <= (isSwitch ? 16384 : 1); }
        c.set (i, 1 << 29); // finer numbers than we asked for
        all &= isSwitch || std::abs (c.get (i) - 32768) <= 1;
    }
    all &= c.name (FPN_Param, 999).empty() && c.get (-1) == 0 && switches == 44 + (generator ? 12 : 2) && c.name (FPN_ParamValue, c.find ("Avanto 1 Mode"), 65536) == "In time"
           && c.name (FPN_ParamValue, c.find ("Amp"), 65536) == "Spare 16" && c.name (FPN_ParamValue, c.find ("Cabinet"), 0) == "Closed four";
    check (all, "every parameter has its name, shows its value, and can be moved and read back");
    say (c.name (FPN_Param, 0), " at half: ", c.name (FPN_ParamValue, 0, 32768));
    c.plugin->ProcessParam (0, 65536, REC_UpdateValue | REC_ShowHint);
    c.plugin->Idle_Public();
    say ("hint bar: ", host.hint);
    check (host.hint.starts_with (c.name (FPN_Param, 0) + ": "), "FL's hint bar shows a control's name and value");
    check (host.changes == 0, "FL is not told of what it did itself");
}

void testSaving()
{
    step = "saving";
    const Channel a, b;
    for (int i = 0; i < a.plugin->Info->NumParams; ++i) a.set (i, 3000 * (i + 1) % 65536);
    const auto state = a.save();
    b.reopen (state);
    bool same = true;
    for (int i = 0; i < a.plugin->Info->NumParams; ++i) same &= std::abs (a.get (i) - b.get (i)) <= 1;
    check (state.size() > 100 && same && b.save() == state, "a project saved and opened again is the same, byte for byte");
    const Channel slow;
    slow.reopen (state, 7);
    check (slow.save() == state, "also through a stream that hands it over in small pieces");

    host.changes = 0;
    auto wrong = state;
    wrong[0] = 'X';
    b.reopen (wrong);
    b.reopen ({});
    b.reopen (std::vector<char> (state.begin(), state.begin() + static_cast<std::ptrdiff_t> (state.size() / 2)));
    auto huge = state;
    std::memset (huge.data() + 4, 0x7f, 4);
    b.reopen (huge);
    check (b.save() == state && host.changes == 0, "a damaged project changes nothing");
}

//============================================================================== the generator
void testNotes()
{
    step = "playing notes";
    {
        Channel c;
        c.run (0.1);
        check (rms (c.last (0.1)) < 1e-6, "silent before the first note");
        host.kills = 0;
        auto& v = c.on (45, 128);
        c.run (0.8);
        const double off = cents (c.last (0.5), 45), loud = rms (c.last (0.3));
        say ("A2: ", off, " cents off, ", db (loud, 1), " dBFS");
        check (std::abs (off) < 20 && loud > 0.02, "a note sounds, at its pitch");
        c.off (v);
        c.block (64);
        check (host.kills == 1 && v.handle == FVH_Null, "a released note goes back to FL at once");
        c.run (1.5);
        check (rms (c.last (0.2)) < 1e-4, "and its string falls silent");
    }
    {
        // Slide notes: FL moves the note's pitch a little before every block.
        Channel c;
        auto& v = c.on (40, 128);
        c.run (0.6);
        const double before = cents (c.last (0.4), 40);
        const auto slide = [&] (float from, float to, double seconds) { c.run (seconds, [&] (double t) { v.params.FinalLevels.Pitch = -2000 + from + (to - from) * static_cast<float> (t); }); v.params.FinalLevels.Pitch = -2000 + to; };
        slide (0, 700, 0.25);
        c.run (0.6);
        const double up = cents (c.last (0.4), 47);
        slide (700, 200, 0.1);
        c.run (0.6);
        const double down = cents (c.last (0.4), 42);
        say ("a slide: ", before, " cents off before it, ", up, " after seven semitones up, ", down, " after five down");
        check (std::abs (up - before) < 12 && std::abs (down - before) < 12 && clean (c.left), "a slide note takes the ringing string up and down to the right pitch");
        for (const float pitch : { 6000.0f, -6000.0f, 0.0f }) { v.params.FinalLevels.Pitch = pitch; c.run (0.2); }
        check (clean (c.left) && clean (c.right), "an absurd slide stays tame");
    }
    {
        const auto play = [] (float velocity, float pan, float modX, float modY, float key = 40)
        {
            auto c = std::make_unique<Channel>();
            c->reopen (Channel().save()); // not the same performance every time, so compare with room
            c->on (key, velocity, pan, modX, modY);
            c->run (0.7);
            return c;
        };
        const auto centre = play (100, 0, 0, 0), left = play (100, -1, 0, 0), right = play (100, 1, 0, 0);
        check (rms (left->left) > 0.01 && rms (left->right) < 1e-6 && rms (right->right) > 0.01 && rms (right->left) < 1e-6 && rms (centre->right) > 0.01, "a note's own pan");
        const auto tail = [] (const Channel& c) { return db (rms (c.last (0.2)), rms (std::span<const float> (c.left).first (9600))); };
        const auto open = play (100, 0, -1, 0), tight = play (100, 0, 1, 0);
        say ("Mod X: the last 0.2 s of a note lie ", tail (*open), " dB under its start when open, ", tail (*centre), " as played, ", tail (*tight), " when tight");
        check (tail (*tight) < tail (*open) - 6, "Mod X is the palm");
        // No two strokes land in the same place, and once on Windows one of each was 0.1 dB apart. So eight of each are compared.
        const auto struck = [] (float modY)
        {
            Channel c;
            double sum = 0;
            for (int i = 0; i < 8; ++i)
            {
                auto& v = c.on (40, 128, 0, 0, modY);
                c.run (0.4);
                sum += bright (c.last (0.35)) / 8;
                c.off (v);
                c.run (0.2);
            }
            return sum;
        };
        const double bridge = struck (-1), neck = struck (1);
        say ("Mod Y: ", 100 * bridge, " % lies high at the bridge, ", 100 * neck, " % at the neck");
        check (db (bridge, neck) > 1, "Mod Y is the picking position");
        const double fine = cents (play (128, 0, 0, 0, 45.4f)->last (0.4), 45.4), plain = cents (play (128, 0, 0, 0, 45)->last (0.4), 45);
        say ("fine pitch: 40 cents up is ", 40 + fine - plain, " up");
        check (std::abs (fine - plain) < 8, "a note's own fine pitch");
        check (centre->name (FPN_VoiceLevel, 0).find ("palm") != std::string::npos && centre->name (FPN_VoiceLevel, 1).find ("position") != std::string::npos
               && centre->plugin->Dispatcher (FPD_UseVoiceLevels, 0, 0) == 2, "FL knows what Mod X and Mod Y do");
        Channel quiet;
        quiet.reopen (centre->save());
        quiet.volume = 0.25f;
        quiet.on (40);
        quiet.run (0.7);
        const double change = db (rms (quiet.left), rms (centre->left));
        say ("the channel's volume at a quarter: ", change, " dB");
        check (std::abs (change + 12.04) < 1, "the channel's volume knob turns the sound down, not the picking");
    }
    {
        // Notes that follow each other on one key without a gap, the new one first.
        Channel c;
        auto* v = &c.on (28, 128);
        double softest = 1;
        for (int i = 0; i < 40; ++i)
        {
            c.run (0.12);
            softest = std::min (softest, rms (c.last (0.06)));
            auto& next = c.on (28, 128);
            c.off (*v);
            v = &next;
        }
        say ("forty repeats: the softest is ", db (softest, 1), " dBFS");
        check (softest > 0.01, "a note repeated without a gap is never cut off by the one before");
        c.off (*v);
        c.run (1);
        check (rms (c.last (0.1)) < 1e-4, "and nothing is left ringing");
    }
    {
        Channel c;
        host.kills = 0;
        int refused = 0;
        for (int i = 0; i < 200; ++i) { refused += c.on (30 + i % 60).handle == FVH_Null; if (i % 10 == 9) c.block (32); }
        for (auto& v : c.voices) c.off (*v);
        c.run (1);
        const double left = rms (c.last (0.1));
        int again = 0;
        for (int i = 0; i < 60; ++i) again += c.on (30 + i).handle != FVH_Null;
        for (auto& v : c.voices) if (v->handle != FVH_Null) { c.plugin->Voice_Kill (v->handle); v->params = {}; v->handle = FVH_Null; } // FL may also take notes back by itself
        c.run (1);
        say ("200 notes at once: ", refused, " refused, ", host.kills.load(), " given back");
        check (refused > 0 && host.kills == 200 - refused && left < 1e-4 && again == 60 && rms (c.last (0.1)) < 1e-4 && clean (c.left), "far too many notes: the rest are refused, and none is stuck");
    }
    {
        Channel c;
        auto& killed = c.on (40);
        c.run (0.2);
        c.plugin->Voice_Kill (killed.handle);
        killed.handle = FVH_Null;
        c.run (1);
        check (rms (c.last (0.1)) < 1e-4, "a note that FL takes back in the middle ends");
        const auto cc = [&] (int number, int value) { int m = 0xb0 | number << 8 | value << 16; c.plugin->MIDIIn (m); };
        c.on (40);
        c.run (0.2);
        cc (123, 0);
        c.run (1);
        check (rms (c.last (0.1)) < 1e-4, "All notes off is heard");
    }
    {
        // Strum mode: FL's notes finger, the strum keys strike, and a note's own Mod X still is its palm.
        double tail[2] {}; // open, and with the palm
        Channel c;
        c.choose ("Strum mode", "On");
        bool good = true;
        for (const int palm : { 0, 1 })
        {
            c.on (28, 100, 0, static_cast<float> (palm));
            c.on (35, 100, 0, static_cast<float> (palm));
            c.run (0.3);
            const double held = rms (c.last (0.2));
            c.on (106); // the key for a down stroke
            c.run (0.7);
            const double struck = rms (c.last (0.7));
            tail[palm] = db (rms (c.last (0.2)), rms (c.last (0.7).first (9600)));
            for (auto& v : c.voices) c.off (*v);
            c.run (1);
            say ("strum mode: fingered ", db (held, 1), " dBFS, struck ", db (struck, 1), " dBFS, let go ", db (rms (c.last (0.1)), 1), " dBFS; the end ", -tail[palm], " dB under the start");
            good &= held < 1e-6 && struck > 0.01 && rms (c.last (0.1)) < 1e-4;
        }
        check (good, "in strum mode notes only finger the chord, and the strum keys strike it");
        check (tail[1] < tail[0] - 6, "and Mod X still is the palm");
        c.voices.clear();
        c.midi (16, 127); // nothing held: a power chord on the last root
        c.run (0.3);
        check (rms (c.last (0.2)) > 0.01, "controller 16 strums, also when no note is held");
        c.midi (16, 0);
        c.midi (123, 0);
        c.run (1);
        check (rms (c.last (0.1)) < 1e-4 && clean (c.left), "and all of it can be stopped");
    }
    {
        // The same notes, slides and Mod X on the bass. It goes two frets lower than the guitars.
        Channel c;
        c.choose ("Keys play", "Bass");
        auto& low = c.on (23, 128);
        c.run (1.5); // the driven amp hides the pitch of the first half second
        // Half a second holds only 15 turns of this note through a driven amp, and one reading in ninety is 20 cents beside: so the middle one of three.
        std::array<double, 3> offs {};
        for (auto& o : offs) { o = cents (c.last (0.5), 23); c.run (0.25); }
        std::sort (offs.begin(), offs.end());
        const double off = offs[1];
        c.off (low);
        c.run (0.8);
        const double silence = rms (c.last (0.1));
        auto& v = c.on (30, 128);
        c.run (0.2);
        c.run (0.2, [&] (double t) { v.params.FinalLevels.Pitch = 30 * 100 - 6000 + 500 * static_cast<float> (t); });
        v.params.FinalLevels.Pitch = 35 * 100 - 6000;
        c.run (0.6);
        const double slid = cents (c.last (0.4), 35);
        say ("on the bass: B0 is ", off, " cents off, and a slide up to B1 ", slid);
        check (std::abs (off) < 20 && std::abs (slid) < 20 && silence < 1e-4, "with the bass chosen FL's notes and slides are the bass's");
        c.choose ("Keys play", "Guitars"); // while FL still holds the note
        c.run (1);
        const double left = rms (c.last (0.1));
        v.params.FinalLevels.Pitch = 40 * 100 - 6000;
        c.run (0.2);
        c.off (v);
        c.on (40, 128);
        c.run (0.7);
        check (left < 1e-4 && rms (c.last (0.1)) > 0.01 && std::abs (cents (c.last (0.4), 40)) < 20 && clean (c.left), "a change in the middle of a note ends it, and the next one is the guitars'");
    }
    {
        // A pad is hit and let go between two blocks, and one that is tied moves its parameter.
        Channel c;
        check (c.tie ("cc 30: output_gain -60 0\n"), "a controller is tied");
        c.on (40, 128);
        c.run (0.3);
        const double before = rms (c.last (0.1));
        c.midi (30, 127);
        c.midi (30, 0);
        c.run (0.3);
        const double down = rms (c.last (0.1));
        check (c.get (c.find ("Output")) <= 1 && db (down, before) < -40, "a tied controller moves its parameter, the last of several counts, and FL can read it");
        Channel d;
        d.reopen (c.save());
        d.midi (30, 127);
        d.run (0.01);
        check (std::abs (d.get (d.find ("Output")) - 54613) <= 1, "and the tie comes back with the project");
    }
}

void testRepeatable (const std::string& work)
{
    step = "playing the script";
    Channel first;
    setUp (first); // the VST3 is given the same
    first.set (first.find ("Guitars"), 54000);
    first.set (first.find ("Bass"), 54000);
    const auto state = first.save();

    const auto play = [&] (Channel& c, int size, bool move = false)
    {
        struct Event { int at; bool on; std::size_t note; };
        const auto notes = script::notes();
        const auto knobs = script::controllers();
        std::vector<Event> events;
        for (std::size_t i = 0; i < notes.size(); ++i) { events.push_back ({ notes[i].at, true, i }); events.push_back ({ notes[i].at + notes[i].length, false, i }); }
        std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.at != b.at ? a.at < b.at : a.on < b.on; });
        std::vector<Host::Voice*> sounding (notes.size());
        c.left.clear();
        c.right.clear();
        std::size_t next = 0;
        const auto* hand = move ? std::begin (moves) : std::end (moves);
        std::size_t knob = 0;
        c.plugin->Dispatcher (FPD_SetFocus, 0, 1); // so that FL's controllers are for this channel
        for (int at = 0; at < script::kLength;)
        {
            for (; hand != std::end (moves) && hand->at == at; ++hand) c.reorder (hand->board, hand->bass);
            for (; knob < knobs.size() && knobs[knob].at == at; ++knob) c.midi (knobs[knob].number, knobs[knob].value);
            for (; next < events.size() && events[next].at == at; ++next)
            {
                const auto& n = notes[events[next].note];
                auto& v = sounding[events[next].note];
                if (events[next].on) v = &c.on (static_cast<float> (n.key), static_cast<float> (n.velocity));
                else                 c.off (*v);
            }
            int until = next < events.size() ? events[next].at : script::kLength;
            if (hand != std::end (moves)) until = std::min (until, hand->at);
            if (knob < knobs.size()) until = std::min (until, knobs[knob].at);
            const int n = std::min (size, until - at);
            c.block (n);
            at += n;
        }
    };
    Channel a, b;
    a.reopen (state);
    b.reopen (state);
    const auto start = std::chrono::steady_clock::now();
    play (a, 256);
    say (script::kLength / script::kRate, " s of playing took ", std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count(), " s of one core");
    play (b, 173);
    check (rms (a.left) > 0.01 && clean (a.left) && a.left == b.left && a.right == b.right, "the same project sounds the same to the last bit, at another block size too");
    a.reopen (state); // the controllers have moved what they are tied to
    play (a, 256);
    check (a.left == b.left, "and again from the project");
    a.reopen (state);
    b.reopen (state);
    check (a.tie ("") && b.tie (""), "all ties are taken away");
    play (a, 256);
    a.plugin->Dispatcher (FPD_Flush, 0, 0);
    play (a, 256);
    play (b, 173);
    check (a.left == b.left, "and again after Stop");
    a.reopen (state);
    play (a, 256);
    Channel d;
    d.reopen (state);
    b.reopen (state);
    play (d, 256, true);
    play (b, 173, true);
    check (rms (d.left) > 0.01 && clean (d.left) && d.left != a.left && d.left == b.left && d.right == b.right, "and with pedals that are moved while it plays");
    d.undo();
    d.undo();
    d.redo();
    check (d.save() != b.save(), "undo takes a move back");
    d.redo();
    check (d.save() == b.save() && host.dirty > 0, "redo does it again, and FL knows that there is something to save");

    script::save (work + "/fl.state", state.data(), state.size());
    auto both = a.left;
    both.insert (both.end(), a.right.begin(), a.right.end());
    script::save (work + "/fl.f32", both.data(), both.size() * sizeof (float));
}

/** The chosen riff into the piano roll, and back out of it as FL plays it. */
void testPianoRoll()
{
    step = "sending a riff to the piano roll";
    Channel c;
    check (! c.sendRiff (false) && host.sent.notes.empty(), "without a riff nothing goes to the piano roll");
    c.chooseRiff ("haka"); // eight bars of 4/4 with a hand's feel, a half-muted line and chords
    const auto velocityOf = [] (const TNoteParams& n) { float v; std::memcpy (&v, &n.Vol, sizeof v); return v; };
    const auto tell = [&] (int ppq) { TTimeSigInfo t { 16, 4, ppq }; c.plugin->Dispatcher (FPD_SetTimeSig, 0, reinterpret_cast<intptr_t> (&t)); };
    const auto lastTick = [] { int last = 0; for (const auto& n : host.sent.notes) last = std::max (last, n.Position + n.Length); return last; };

    c.plugin->Dispatcher (FPD_SetPlaying, 0, 0);
    const bool sent = c.sendRiff (false);
    const auto usual = host.sent.notes;
    const auto& head = host.sent.head;
    bool sane = sent && ! usual.empty() && head.Target == 1 && head.Flags == 0 && head.PatNum == -1 && head.ChanNum == -1 && head.Count == static_cast<int> (usual.size());
    bool pressed = false;
    for (const auto& n : usual)
    {
        sane = sane && n.Position >= 0 && n.Length > 0 && n.Note >= 25 && n.Note < 96 && n.Color >= 0 && n.Color < 10 && velocityOf (n) > 0 && velocityOf (n) <= 1 && std::abs (n.FCut) <= 1 && n.Pan == 0 && n.Pitch == 0;
        pressed = pressed || std::abs (n.FCut) > 0.1f;
    }
    say (usual.size(), " notes, the last one ends at tick ", lastTick(), " of ", 8 * 4 * 96);
    check (sane && pressed && lastTick() <= 8 * 4 * 96 && lastTick() > 7 * 4 * 96, "a riff goes to the open pattern of this channel, with velocities from 0 to 1 and palms, and adds no bar");

    // The length of a tick says what FL counts by, if the time signature has not.
    const float samples = static_cast<float> (60 * script::kRate / (script::kTempo * 192));
    std::int32_t bits;
    std::memcpy (&bits, &samples, sizeof bits);
    c.plugin->Dispatcher (FPD_SetSamplesPerTick, 0, bits);
    c.sendRiff (false);
    // A hand's feel lies between FL's usual ticks, so the same place in finer ones may be half a tick beside it.
    const auto finer = [&] (int by)
    {
        bool same = host.sent.notes.size() == usual.size();
        for (std::size_t i = 0; same && i < usual.size(); ++i) same = std::abs (host.sent.notes[i].Position - by * usual[i].Position) <= by / 2;
        return same;
    };
    const bool twice = finer (2);
    tell (960);
    c.sendRiff (false);
    check (twice && finer (10), "in the ticks of the project");
    const auto notes = host.sent.notes;
    const bool bass = c.sendRiff (true);
    check (bass && ! host.sent.notes.empty() && std::ranges::all_of (host.sent.notes, [&] (const auto& n) { return velocityOf (n) > 0 && n.Color == 0; }), "and so does its bass line");

    // FL plays what it was given: the same as the riff key.
    constexpr double perTick = 60.0 * script::kRate / (script::kTempo * 960);
    constexpr int block = 256, total = static_cast<int> (4 * 4 * 960 * perTick) / block * block;
    c.set (c.find ("Bass"), 0); // the riff key plays the bass line too, and the roll has the guitar's notes only
    const auto state = c.save();
    Channel byKey, byRoll;
    byKey.reopen (state);
    byRoll.reopen (state);
    auto& key = byKey.on (12, 127); // a riff key struck softer softens the riff
    std::vector<Host::Voice*> sounding (notes.size(), nullptr);
    // FL cuts its blocks where a note begins or ends.
    const auto sampleOf = [] (int tick) { return static_cast<int> (std::lround (tick * perTick)); };
    for (int at = 0; at < total;)
    {
        int until = std::min (total, at + block);
        for (std::size_t i = 0; i < notes.size(); ++i)
        {
            const int end = sampleOf (notes[i].Position + notes[i].Length);
            if (sounding[i] != nullptr && end == at) byRoll.off (*sounding[i]);
            if (end > at) until = std::min (until, end);
        }
        for (std::size_t i = 0; i < notes.size(); ++i)
        {
            const auto& n = notes[i];
            const int begin = sampleOf (n.Position);
            if (begin == at) sounding[i] = &byRoll.on (n.Note, 128 * velocityOf (n), 0, n.FCut, n.FRes, n.Color);
            if (begin > at) until = std::min (until, begin);
        }
        byKey.block (until - at);
        byRoll.block (until - at);
        at = until;
    }
    byKey.off (key);
    double apart = 0, most = 0;
    int parts = 0;
    constexpr int part = static_cast<int> (240 * perTick); // a sixteenth
    for (int at = 0; at + part <= total; at += part)
    {
        const double a = rms (std::span<const float> (byKey.left).subspan (static_cast<std::size_t> (at), part)), b = rms (std::span<const float> (byRoll.left).subspan (static_cast<std::size_t> (at), part));
        if (a < 0.003 && b < 0.003) continue;
        const double d = std::abs (db (a, b));
        apart += d;
        most = std::max (most, d);
        ++parts;
    }
    say ("from the piano roll and from the riff key: ", apart / parts, " dB apart over ", parts, " sixteenths, ", most, " dB at the most");
    check (parts > 30 && apart / parts < 1.5, "played from the piano roll it sounds as it does from the riff key");
}

/** The colours of notes and the names of keys, which only this host has. */
void testColours()
{
    step = "playing notes in every colour";
    const Channel names;
    std::string said;
    for (int i = 0; i < 16; ++i) said += (i > 0 ? ", " : "") + std::to_string (i + 1) + " " + names.name (FPN_VoiceColor, i);
    say (said);
    check (names.name (FPN_VoiceColor, 0) == "Plain" && names.name (FPN_VoiceColor, 8) == "Pinch harmonic" && names.name (FPN_VoiceColor, 15) == "Plain", "each colour has the name of its technique");
    check (names.name (FPN_Semitone, 12) == "Riff" && names.name (FPN_Semitone, 9) == "Riff -3" && names.name (FPN_Semitone, 97) == "Palm mute" && names.name (FPN_Semitone, 106) == "Strum down" && names.name (FPN_Semitone, 40).empty(),
           "keys that play no note of their own have a name");

    const auto state = names.save();
    const auto play = [&] (int colour)
    {
        auto c = std::make_unique<Channel>();
        c->reopen (state);
        c->on (33, 128, 0, 0, 0, colour);
        c->run (0.8);
        return c;
    };
    const auto plain = play (0), mute = play (1), last = play (15);
    const auto tail = [] (const Channel& c) { return db (rms (c.last (0.2)), rms (std::span<const float> (c.left).first (9600))); };
    say ("the last 0.2 s against the first: plain ", tail (*plain), " dB, palm mute ", tail (*mute), " dB, the sixteenth colour ", tail (*last), " dB");
    check (tail (*mute) < tail (*plain) - 6 && std::abs (tail (*last) - tail (*plain)) < 1, "a colour is a technique, and the last six are plain");
    // Against the note's own pitch before, because no two strokes are in tune to the cent.
    Channel c;
    c.reopen (state);
    auto& v = c.on (33, 100, 0, 0, 0, 11);
    c.run (0.6);
    const double before = cents (c.last (0.4), 33);
    v.params.FinalLevels.Pitch += 200;
    c.run (0.8);
    const double after = cents (c.last (0.4), 35);
    say ("in the twelfth colour: ", before, " cents off, and ", after, " after a bend by two semitones");
    check (std::abs (before) < 20 && std::abs (after - before) < 12, "and a slide note bends a note of any colour");
}

void testAutomation()
{
    step = "automating";
    Channel c;
    const int output = c.find ("Output");
    c.on (40, 128);
    c.run (0.3);
    const double before = rms (c.last (0.1));
    c.plugin->Dispatcher (FPD_SetPlaying, 0, 1);
    host.beat = 4;
    host.changes = 0;
    // An automation clip: the mixer's thread moves the knob between blocks.
    c.run (0.2, [&] (double t) { c.set (output, static_cast<int> (54600 * (1 - 0.5 * t)), REC_FromMIDI); });
    c.run (0.1);
    const double after = rms (c.last (0.05));
    say ("Output moved to ", c.name (FPN_ParamValue, output, c.get (output)), ": ", db (after, before), " dB");
    check (db (after, before) < -15 && host.changes == 0 && clean (c.left), "an automation clip moves a parameter while a note sounds");
    const auto state = c.save(); // without Idle in between
    const Channel d;
    d.reopen (state);
    check (std::abs (d.get (output) - c.get (output)) <= 1, "and what it moved is saved");
    c.plugin->Dispatcher (FPD_SetPlaying, 0, 0);
}

//============================================================================== the effect
void testEffect (const std::string& work)
{
    step = "playing through the effect";
    const auto in = script::guitar();
    const auto play = [&] (Channel& c, int size, bool move = false)
    {
        c.left.clear();
        c.right.clear();
        std::vector<float> buffer (static_cast<std::size_t> (2 * size));
        const auto* hand = move ? std::begin (moves) : std::end (moves);
        for (int at = 0, n = 0; at < script::kLength; at += n)
        {
            for (; hand != std::end (moves) && hand->at == at; ++hand) c.reorder (hand->board, hand->bass);
            n = std::min (size, (hand != std::end (moves) ? hand->at : script::kLength) - at);
            for (int i = 0; i < n; ++i) buffer[static_cast<std::size_t> (2 * i)] = buffer[static_cast<std::size_t> (2 * i + 1)] = in[static_cast<std::size_t> (at + i)];
            {
                const AudioThreadWatch watch;
                const auto b = reinterpret_cast<PWAV32FS> (buffer.data());
                c.plugin->Eff_Render (b, b, n); // FL works in place
            }
            for (int i = 0; i < n; ++i) { c.left.push_back (buffer[static_cast<std::size_t> (2 * i)]); c.right.push_back (buffer[static_cast<std::size_t> (2 * i + 1)]); }
        }
    };
    Channel first;
    setUp (first);
    const auto state = first.save();
    Channel a, b;
    a.reopen (state);
    b.reopen (state);
    play (a, 256);
    play (b, 700);
    say (db (rms (a.left), rms (in)), " dB louder than what went in");
    check (rms (a.left) > 0.01 && clean (a.left) && a.left != in && a.left == b.left && a.right == b.right, "it plays, and the same at another block size");
    {
        Channel d, e;
        d.reopen (state);
        e.reopen (state);
        play (d, 256, true);
        play (e, 700, true);
        check (clean (d.left) && d.left != a.left && d.left == e.left && d.right == e.right, "and with pedals that are moved while it plays");
    }
    a.set (a.find ("Output"), 20000);
    play (a, 256);
    check (db (rms (a.left), rms (b.left)) < -20, "a parameter moves the sound");

    script::save (work + "/fl.state", state.data(), state.size());
    auto both = b.left;
    both.insert (both.end(), b.right.begin(), b.right.end());
    script::save (work + "/fl.f32", both.data(), both.size() * sizeof (float));
}

//============================================================================== the window
std::string pictures; ///< a folder for them, or nothing
int coloursIn (void* child)
{
    if (child == nullptr) return 0;
    int width = 0;
    const auto p = window::picture (child, width);
    if (static int count = 0; ! pictures.empty())
    {
        std::ofstream out (pictures + "/window" + std::to_string (++count) + ".ppm", std::ios::binary);
        out << "P6 " << width << " " << p.size() / static_cast<std::size_t> (width) << " 255\n";
        for (const auto v : p) out << static_cast<char> (v >> 16) << static_cast<char> (v >> 8) << static_cast<char> (v);
    }
    return static_cast<int> (std::set<std::uint32_t> (p.begin(), p.end()).size());
}

struct Shown
{
    Channel& channel;
    void* frame;
    explicit Shown (Channel& c, int w = 1180, int h = 740) : channel (c), frame (window::openFrame (w, h)) { open(); }
    ~Shown() { close(); window::closeFrame (frame); }
    void open() const { channel.plugin->Dispatcher (FPD_ShowEditor, 0, reinterpret_cast<intptr_t> (frame)); }
    void close() const { channel.plugin->Dispatcher (FPD_ShowEditor, 0, 0); }
    void* child() const { return reinterpret_cast<void*> (static_cast<intptr_t> (reinterpret_cast<intptr_t> (channel.plugin->EditorHandle))); }
};

/** How many KB a thing keeps each time it is done. A system and its drawing hold on to a few pictures as large as
    the window, now more and now fewer, so one reading says nothing: the middle one of the slopes between all pairs of
    readings is taken. What leaks is in all of them, and a picture more or less in one reading moves nothing. */
double keptEachTime (int readings, int times, const std::function<void()>& doOnce)
{
    std::vector<double> kb;
    for (int r = 0; r < readings; ++r)
    {
        for (int i = 0; i < times; ++i) doOnce();
        window::pump (0.2);
        kb.push_back (static_cast<double> (window::memory()) / 1024);
    }
    std::string all;
    for (const double v : kb) all += " " + std::to_string (static_cast<long long> (v));
    say ("memory in KB, after every ", times, ":", all);
    std::vector<double> slopes;
    for (std::size_t b = 1; b < kb.size(); ++b)
        for (std::size_t a = 0; a < b; ++a) slopes.push_back ((kb[b] - kb[a]) / static_cast<double> (b - a));
    std::nth_element (slopes.begin(), slopes.begin() + static_cast<std::ptrdiff_t> (slopes.size() / 2), slopes.end());
    return slopes[slopes.size() / 2] / times;
}

void testWindow()
{
    step = "opening the window";
    {
        Channel c;
        const Shown w (c);
        window::pump (0.6);
        const auto size = window::sizeOf (w.child());
        int x = -1, y = -1;
        window::positionOf (w.child(), w.frame, x, y);
        const int colours = coloursIn (w.child());
        say ("the window: ", size.width, " x ", size.height, " at ", x, ", ", y, " in FL's, ", colours, " colours");
        check (window::isInside (w.child(), w.frame) && window::childrenOf (w.frame) == 1 && size.width >= 1180 && x == 0 && y == 0, "the window opens inside FL's own window, in its corner");
        check (colours > 10, "and draws itself");
        const double scale = size.width / 1180.0; // the window is drawn 1180 wide, and larger with the screen's own scale
        const auto at = [&] (double v) { return static_cast<int> (std::lround (v * scale)); };

        step = "moving a slider in the window";
        c.set (0, 60000);
        c.plugin->Idle_Public();
        window::pump (0.1);
        host.changes = 0;
        window::giveKeys (w.frame);
        window::mouse (w.child(), window::Mouse::Down, at (1080), at (24));
        window::mouse (w.child(), window::Mouse::Drag, at (1000), at (24));
        window::mouse (w.child(), window::Mouse::Up, at (1000), at (24));
        window::pump (0.1);
        say ("a drag in the window: ", host.changes.load(), " changes, parameter ", host.lastChanged.load(), " at ", host.lastValue.load(), ", hint \"", host.hint, "\"");
        check (host.changes > 0 && host.lastChanged == 0 && host.lastValue == c.get (0) && c.get (0) < 40000, "a control moved in the window moves the parameter, and FL is told");
        check (window::hasKeys (w.frame), "the computer's keys stay with FL after a click in the window");
        const auto before = window::picture (w.child(), x);
        c.set (0, 1000, REC_FromMIDI); // automation
        c.plugin->Idle_Public();
        window::pump (0.3);
        check (window::picture (w.child(), x) != before, "a parameter moved by FL moves the control in the window");

        step = "dragging the window larger";
        static const Shown* shown;
        static window::Size seen;
        shown = &w;
        host.resizes = 0;
        host.onResize = [] { seen = window::sizeOf (shown->child()); window::fitFrame (shown->frame, seen); };
        window::mouse (w.child(), window::Mouse::Down, size.width - at (4), size.height - at (4));
        for (int i = 1; i <= 5; ++i) window::mouse (w.child(), window::Mouse::Drag, size.width - at (4) + at (20 * i), size.height - at (4) + at (10 * i));
        window::mouse (w.child(), window::Mouse::Up, size.width - at (4) + at (100), size.height - at (4) + at (50));
        window::pump (0.3);
        host.onResize = nullptr;
        const auto larger = window::sizeOf (w.child());
        window::positionOf (w.child(), w.frame, x, y);
        say ("dragged by its corner: ", larger.width, " x ", larger.height, " at ", x, ", ", y, ", FL told ", host.resizes.load(), " times, the last time of ", seen.width, " x ", seen.height);
        check (host.resizes > 0 && larger.width > size.width + 50 && larger.height > size.height + 20 && seen.width == larger.width && seen.height == larger.height && x == 0 && y == 0, "dragged larger, it stays in its corner and FL hears of every size");
        check (coloursIn (w.child()) > 10, "and draws itself at the new size");

        step = "asking for FL's menu";
        host.menus = 0;
        const double zoom = std::min (larger.width / 1180.0, larger.height / 740.0);
        const int outputX = larger.width - static_cast<int> (150 * zoom), outputY = static_cast<int> (24 * zoom); // the output level, at the right of the top bar
        window::mouse (w.child(), window::Mouse::RightDown, outputX, outputY);
        window::mouse (w.child(), window::Mouse::RightUp, outputX, outputY);
        window::pump (0.3);
        say ("FL was asked for ", host.menus.load(), " entries");
        check (host.menus > 3, "a right click on a control asks FL for its own menu");
        w.close(); // while the menu is open
        window::pump (0.2);
        check (window::childrenOf (w.frame) == 0 && c.plugin->EditorHandle == decltype (c.plugin->EditorHandle) {}, "closed, also with the menu open, it leaves nothing in FL's window");
    }

    step = "opening and closing the window";
    {
        Channel c;
        const Shown w (c);
        c.on (40);
        int missing = 0;
        const auto cycle = [&]
        {
            window::turn ([&] { w.close(); });
            window::pump (0.01);
            window::turn ([&] { w.open(); });
            window::pump (0.03);
            c.run (0.02);
            c.left.clear(); // the sound is this host's memory, not the plugin's
            c.right.clear();
            missing += ! window::isInside (w.child(), w.frame);
        };
        for (int i = 0; i < 10; ++i) cycle(); // what the system keeps for later is there after these
        const int handles = window::handles();
        double kept = keptEachTime (10, 10, cycle);
        // macOS takes the pictures behind a window 2 MB at a time, and later than the first ten windows. That looks like
        // a leak once and then stops; a leak goes on, so it shows in the next hundred too.
        if (kept >= 20) kept = std::min (kept, keptEachTime (10, 10, cycle));
        const int more = window::handles() - handles, children = window::childrenOf (w.frame), colours = coloursIn (w.child());
        say ("100 times open and closed: ", more, " handles (of ", handles, ") more, ", kept, " KB kept each time, ", missing, " times no window, ", children, " window in FL's, ", colours, " colours");
        if (kept > 10) window::explainMemory();
        check (more < 25 && kept < 20 && missing == 0 && children == 1 && colours > 10, "the window opens and closes 100 times without a leak, and still draws");
    }

    step = "two channels with their windows open";
    {
        auto one = std::make_unique<Channel>();
        Channel two;
        auto* first = window::openFrame (1180, 740);
        one->plugin->Dispatcher (FPD_ShowEditor, 0, reinterpret_cast<intptr_t> (first));
        const Shown second (two);
        window::pump (0.2);
        const bool both = window::childrenOf (first) == 1 && window::childrenOf (second.frame) == 1;
        one.reset(); // deleted with its window open
        window::pump (0.2);
        check (both && window::childrenOf (first) == 0 && coloursIn (second.child()) > 10, "a channel that is deleted takes its window along, and the other keeps its own");
        window::closeFrame (first);
    }
}

//============================================================================== everything at once
/** FL's mixer goes on in its own thread while a hand is in the window and the project is saved. */
void testThreads()
{
    step = "playing beside the window";
    Channel c;
    std::atomic<bool> stop { false };
    std::atomic<long> blocks { 0 };
    std::atomic<bool> good { true };
    std::mutex held; // FL makes sure that a note is not taken back twice at once
    std::thread mixer ([&]
    {
        std::vector<Host::Voice*> down;
        unsigned dice = 5;
        const auto roll = [&dice] (int n) { dice = dice * 1103515245u + 12345u; return static_cast<int> ((dice >> 16) % static_cast<unsigned> (n)); };
        float buffer[256][2];
        while (! stop)
        {
            if (roll (12) == 0)
            {
                if (generator && down.size() < 6) down.push_back (&c.on (static_cast<float> (25 + roll (50)), static_cast<float> (1 + roll (127))));
                else if (! down.empty()) { c.off (*down.front()); down.erase (down.begin()); }
            }
            if (! down.empty() && down.back()->handle != FVH_Null) down.back()->params.FinalLevels.Pitch += static_cast<float> (roll (41) - 20);
            if (roll (4) == 0) c.set (roll (c.plugin->Info->NumParams), 15000 + roll (35000), REC_FromMIDI);
            if (roll (400) == 0) c.plugin->Dispatcher (FPD_Flush, 0, 0);
            std::memset (buffer, 0, sizeof buffer);
            int n = 1 + roll (256);
            {
                const AudioThreadWatch watch;
                const auto b = reinterpret_cast<PWAV32FS> (buffer);
                if (generator) c.plugin->Gen_Render (b, n);
                else           c.plugin->Eff_Render (b, b, n);
            }
            for (const auto& f : buffer) if (! std::isfinite (f[0]) || std::abs (f[0]) > 4) good = false;
            if (++blocks % 16 == 0) std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
        for (auto* v : down) c.off (*v);
    });

    c.reorder ("routa.1 paine.1 | kaiku.1 usva.1");
    const auto project = c.save();
    const char* names[] = { "routa", "paine", "isku", "pakkanen", "ahjo", "halla", "railo", "kide", "avanto", "tuisku", "revontuli", "napa", "kaiku", "usva" };
    std::minstd_rand hand (7);
    const auto randomBoard = [&]
    {
        std::vector<std::string> all;
        for (const auto* name : names) for (const char* copy : { ".1", ".2" }) all.push_back (std::string (name) + copy);
        std::shuffle (all.begin(), all.end(), hand);
        all.resize (hand() % 9);
        all.insert (all.begin() + static_cast<std::ptrdiff_t> (hand() % (all.size() + 1)), "|");
        std::string text;
        for (const auto& s : all) text += s + " ";
        return text;
    };
    int moved = 0;
    void* frame = window::available() ? window::openFrame (1180, 740) : nullptr;
    for (int i = 0; i < 60; ++i)
    {
        if (frame != nullptr) c.plugin->Dispatcher (FPD_ShowEditor, 0, i % 2 == 0 ? reinterpret_cast<intptr_t> (frame) : 0);
        if (i % 7 == 3) c.reopen (project);
        if (i % 11 == 5) c.plugin->Dispatcher (FPD_SetSampleRate, 0, i % 2 == 0 ? 44100 : 96000);
        (void) c.save();
        c.plugin->Idle_Public();
        for (int k = 0; k < 10; ++k) // a hand that cannot make up its mind
        {
            moved += c.reorder (randomBoard().c_str(), generator && k % 3 == 0);
            if (k == 2) c.chooseRiff (static_cast<int> (hand() % 4) - 1);
            if (k == 6) c.loadCabinet (hand() % 3 == 0 ? nullptr : cabinetFile.c_str());
            if (k == 8) c.tie (hand() % 2 == 0 ? script::kTies : "cc 21: amp_low");
            c.midi (static_cast<int> (hand() % 129), static_cast<int> (hand() % 128));
            if (k == 4) c.undo();
            window::pump (0.002);
            std::this_thread::sleep_for (std::chrono::milliseconds (i % 3));
        }
    }
    stop = true;
    mixer.join();
    if (frame != nullptr) { c.plugin->Dispatcher (FPD_ShowEditor, 0, 0); window::closeFrame (frame); }
    say (blocks.load(), " blocks played beside it, and ", moved, " orders of pedals");
    check (blocks > 200 && moved == 600 && good && host.mixLocks == 0, "sound, automation, controllers, saving, a new sample rate, pedals, riffs and cabinets changed and the window side by side");
}

void testLives()
{
    step = "making and deleting the plugin";
    const auto live = []
    {
        Channel c;
        if (generator) { auto& v = c.on (40); c.run (0.05); c.off (v); c.run (0.05); }
        if (window::available()) { const Shown w (c); window::pump (0.01); }
    };
    // What the system keeps for later has to be there first. A Mac keeps the pictures of the last thirty windows or so.
    const auto before = window::memory();
    for (int i = 0; i < 40; ++i) window::turn (live);
    window::pump (0.2);
    if (const auto after = window::memory(); after > before + 20'000'000) { say ("40 lives before that: ", (after - before) / 1024, " KB more"); window::explainMemory(); }
    const int handles = window::handles();
    const double kept = keptEachTime (10, 4, [&] { window::turn (live); });
    say ("40 lives: ", window::handles() - handles, " handles more, and ", kept, " KB kept each time");
    if (kept >= 200) window::explainMemory();
    check (kept < 200 && window::handles() - handles < 25, "made, played, opened and deleted 40 times without a leak");
}

} // namespace

int main (int argc, char** argv)
{
    if (argc < 4) return 2;
    generator = std::string (argv[2]) == "generator";
    watchOver();
    window::start();
    create = open (argv[1]);
    check (create != nullptr, "the plugin file opens");
    if (create == nullptr) return 1;

    if (argc > 4) // the window alone, with pictures of it, for whoever works on it
    {
        pictures = argv[3];
        testWindow();
        return failed;
    }
    cabinetFile = std::string (argv[3]) + "/cabinet.wav";
    const auto recording = script::cabinet();
    script::save (cabinetFile, recording.data(), recording.size());
    testBasics();
    testSaving();
    if (generator)
    {
        testNotes();
        testPianoRoll();
        testColours();
        testAutomation();
        testRepeatable (argv[3]);
    }
    else
        testEffect (argv[3]);
    if (window::available()) testWindow();
    testThreads();
    testLives();
    if (AudioThreadWatch::works())
    {
        const Channel c;
        const int before = AudioThreadWatch::allocations();
        {
            const AudioThreadWatch watch;
            (void) c.name (FPN_ParamValue, 0, 1000); // makes a text, which allocates inside the plugin
        }
        const int seen = AudioThreadWatch::allocations() - before;
        check (seen > 0, "the watch sees what the plugin does");
        say (before, " allocations and ", AudioThreadWatch::locks(), " locks on the audio thread");
        check (before == 0 && AudioThreadWatch::locks() == 0, "the audio thread never allocates and never locks");
    }

    std::cout << failed << " failed" << std::endl;
    std::_Exit (failed == 0 ? 0 : 1); // as FL ends: the plugins' own globals do not get a say
}
