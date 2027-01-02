#include "ParameterOrder.h"
#include "PianoRoll.h"
#include "Voices.h"
#include <tkt/BoardText.h>
#include <array>
#include <atomic>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The native FL Studio shell: the same PluginProcessor as the VST3, driven through Image-Line's SDK.
// Parameters, saved state, window and sound are the processor's. This file only translates.
//
// Threads: FL calls from its window thread and from its mixer. The audio thread never waits here. When
// the window thread has to rebuild the engine (a new sample rate, an opened project), a block that comes
// at that moment is silent.

namespace {

constexpr bool isInstrument = tkt::Engine::Mode::TKT_ENGINE_MODE == tkt::Engine::Mode::Instrument;
constexpr int kKnob = FromMIDI_Max; // a parameter goes from 0 to this in FL
constexpr int kBlock = 512;
/** Not messages of FL's. The stand-in host in tests/fl does with them what a hand in the window would: moves pedals,
    chooses a riff, loads a cabinet, ties controllers, and sends the chosen riff to the piano roll. */
constexpr intptr_t kReorder = 0x544b5401, kUndo = 0x544b5402, kRiff = 0x544b5403, kCabinet = 0x544b5404, kControllers = 0x544b5405, kPianoRoll = 0x544b5406;
constexpr char kStateMark[4] = { 'T', 'K', 'T', '1' };

TFruityPlugInfo* pluginInfo()
{
    static char name[] = JucePlugin_Name;
    static TFruityPlugInfo info = [] // the SDK packs this to 4 bytes, which Apple's linker refuses as constant data
    {
        TFruityPlugInfo i {};
        i.SDKVersion = CurrentSDKVersion;
        i.LongName = i.ShortName = name;
        // FL's smart disable stops asking a quiet generator for sound. A riff or the picture of the guitar
        // starts without a note of FL's, so the generator has to stay awake.
        i.Flags = isInstrument ? (FPF_Type_FullGen | FPF_CantSmartDisable) : FPF_Type_Effect;
       #if JUCE_MAC
        i.Flags |= 1 << 27; // FPF_MacNeedsNSView, newer than the public header
       #endif
        i.NumParams = static_cast<int> (isInstrument ? std::size (tkt::fl::kInstrumentOrder) : std::size (tkt::fl::kEffectOrder));
        return i;
    }();
    return &info;
}

juce::String hostText (const char* text)
{
    // FL writes its menus in UTF-8, older ones in Windows' own letters.
    if (juce::CharPointer_UTF8::isValidString (text, std::numeric_limits<int>::max()))
        return juce::String::fromUTF8 (text);
    juce::String s;
    for (; *text != 0; ++text)
        s += juce::String::charToString (static_cast<juce::juce_wchar> (static_cast<unsigned char> (*text)));
    return s;
}

//==============================================================================
class FLStudioPlugin final : public TFruityPlug,
                             private juce::AudioPlayHead,
                             private juce::AudioProcessorListener,
                             private juce::ComponentListener,
                             private juce::AudioProcessorEditorHostContext
{
public:
    FLStudioPlugin (TFruityPlugHost* host, TPluginTag tag) : host_ (*host)
    {
        HostTag = tag;
        Info = pluginInfo();

        numbers_.assign (static_cast<std::size_t> (processor_.getParameters().size()), -1);
        for (int i = 0; i < kParams; ++i)
        {
            auto* p = processor_.boards().parameters().getParameter (juce::String (order()[i].data(), order()[i].size()));
            jassert (p != nullptr);
            knobs_[i].parameter = p;
            numbers_[static_cast<std::size_t> (p->getParameterIndex())] = i;
        }

        processor_.setPlayHead (this);
        prepare (44100); // FL says its real rate before the first block
        processor_.addListener (this);

        if (isInstrument)
        {
            host_.Dispatcher (HostTag, FHD_WantMIDIInput, 0, 1);
            host_.Dispatcher (HostTag, FHD_SetThreadSafe, 0, 1); // each channel may play on a core of its own
            processor_.riffs().pianoRoll = [this] (const tkt::Riff& riff)
            {
                tkt::fl::PianoRoll roll (riff, tkt::fl::ticksPerQuarter (ticks_, bpm_, processor_.getSampleRate(), static_cast<double> (samplesPerTick_.load())));
                host_.Dispatcher (HostTag, FHD_AddNotesToPR, 0, reinterpret_cast<intptr_t> (roll.message()));
            };
            active = this;
        }
        host_.Dispatcher (HostTag, FHD_WantIdle, 0, 2); // also while the window is closed
    }

    ~FLStudioPlugin() override
    {
        closeEditor();
        processor_.removeListener (this);
        processor_.setPlayHead (nullptr);
        auto* me = this;
        active.compare_exchange_strong (me, nullptr);
    }

    //============================================================================== messages
    intptr_t _stdcall Dispatcher (intptr_t id, intptr_t index, intptr_t value) override
    {
        switch (id)
        {
            case FPD_ShowEditor:
                if (value != 0) { active = this; openEditor (reinterpret_cast<void*> (value)); }
                else            closeEditor();
                break;
            case FPD_SetFocus:     if (value != 0) active = this; break;
            case FPD_MIDIIn:       if ((value & 0xf0) == 0x90) active = this; break; // a key played live. FL goes on with it
            case FPD_SetSampleRate:
                if (value > 0 && static_cast<double> (value) != processor_.getSampleRate())
                    prepare (static_cast<double> (value));
                break;
            case FPD_Flush:        voices_.flush(); break;
            case FPD_SetPlaying:   playing_ = value != 0; break;
            case FPD_SetTimeSig:   if (value != 0) ticks_ = reinterpret_cast<const TTimeSigInfo*> (value)->PPQ; break;
            case FPD_SetSamplesPerTick: // a float in the lower half
            {
                const auto bits = static_cast<juce::int32> (value);
                float samples = 0;
                std::memcpy (&samples, &bits, sizeof samples);
                samplesPerTick_ = samples;
                break;
            }
            case FPD_UseVoiceLevels: return isInstrument && (index == 0 || index == 1) ? 2 : 0; // ours, under our own names
            case FPD_GetParamInfo:
                if (auto* p = parameterAt (index))
                {
                    const auto& range = p->getNormalisableRange();
                    return (juce::approximatelyEqual (range.start, -range.end) ? PI_Centered : 0) | (p->isDiscrete() ? PI_CantInterpolate : 0);
                }
                break;
            case kReorder:
                if (value != 0)
                {
                    std::string why;
                    const auto wanted = tkt::parseBoard (reinterpret_cast<const char*> (value), why);
                    return wanted && processor_.boards().setOrder (index == 0 ? tkt::BoardKind::Guitar : tkt::BoardKind::Bass, *wanted) ? 1 : 0;
                }
                break;
            case kUndo:
                if (index == 0) processor_.boards().undo(); else processor_.boards().redo();
                break;
            case kRiff:
            {
                int wanted = static_cast<int> (index);
                if (value != 0) // by its name, as projects save it
                {
                    const auto& all = Riffs::all();
                    wanted = static_cast<int> (std::find_if (all.begin(), all.end(), [&] (const auto& e) { return e.id == reinterpret_cast<const char*> (value); }) - all.begin());
                }
                processor_.riffs().choose (wanted);
                return processor_.riffs().chosen() == wanted ? 1 : 0;
            }
            case kCabinet:
                if (value == 0) { processor_.ownCabinet().clear(); return 1; }
                return processor_.ownCabinet().load (juce::File (juce::String::fromUTF8 (reinterpret_cast<const char*> (value)))).isEmpty() ? 1 : 0;
            case kPianoRoll:
            {
                auto& riffs = processor_.riffs();
                const int i = riffs.chosen();
                const auto* riff = i < 0 ? nullptr : index == 0 ? &riffs.guitar (i) : riffs.bass (i);
                if (riff == nullptr || ! riffs.hasPianoRoll()) return 0;
                riffs.toPianoRoll (*riff);
                return 1;
            }
            case kControllers:
                return value != 0 && processor_.controllers().setText (juce::String::fromUTF8 (reinterpret_cast<const char*> (value))).isEmpty() ? 1 : 0;
            default: break;
        }
        return 0;
    }

    void _stdcall Idle_Public() override
    {
        publish();
        for (int i = 0; i < kParams; ++i)
            if (knobs_[i].hint.exchange (false)) hint (i);
    }

    void _stdcall GetName (int section, int index, int value, char* name) override
    {
        if (name == nullptr)
            return;
        const auto write = [name] (const juce::String& s) { s.copyToUTF8 (name, 255); };
        name[0] = 0;
        if (section == FPN_Param)           { if (auto* p = parameterAt (index)) write (p->getName (100)); }
        else if (section == FPN_ParamValue) { if (auto* p = parameterAt (index)) write (valueText (*p, static_cast<float> (own (value)) / kKnob)); }
        else if (section == FPN_VoiceLevel && isInstrument)
        {
            if (index == 0) write ("Mod X (palm mute)");
            if (index == 1) write ("Mod Y (picking position)");
        }
        else if (section == FPN_VoiceLevelHint && isInstrument)
        {
            if (index == 0) write ("Palm mute: left opens the note, right mutes it");
            if (index == 1) write ("Picking position: left is the bridge, right is the neck");
        }
        else if (section == FPN_Semitone && isInstrument) write (keyName (index));
        else if (section == FPN_VoiceColor && isInstrument) write (tkt::fl::kTechniques[static_cast<std::size_t> (juce::jmax (0, tkt::fl::techniqueOf (index)))]);
    }

    int _stdcall ProcessEvent (int id, int value, int) override
    {
        if (id == FPE_Tempo)
        {
            float bpm = 0;
            std::memcpy (&bpm, &value, sizeof bpm);
            if (bpm > 0) bpm_ = static_cast<double> (bpm);
        }
        return 0;
    }

    /** From any thread, so it only writes an atomic value. The window and the saved state hear of it in publish(). */
    int _stdcall ProcessParam (int index, int value, int flags) override
    {
        auto* p = parameterAt (index);
        if (p == nullptr)
            return 0;
        value = own (value);
        if ((flags & REC_UpdateValue) != 0)
        {
            static_cast<juce::AudioProcessorParameter*> (p)->setValue (juce::jlimit (0.0f, 1.0f, static_cast<float> (value) / kKnob));
            knobs_[index].moved = true;
        }
        else if ((flags & REC_GetValue) != 0)
            value = numberOf (*p);
        if ((flags & REC_ShowHint) != 0)
            knobs_[index].hint = true;
        return value;
    }

    //============================================================================== saving
    void _stdcall SaveRestoreState (IStream* stream, BOOL save) override
    {
        if (save)
        {
            publish();
            juce::MemoryBlock state;
            processor_.getStateInformation (state);
            const auto size = static_cast<juce::int32> (state.getSize());
            write (stream, kStateMark, sizeof kStateMark);
            write (stream, &size, sizeof size);
            write (stream, state.getData(), state.getSize());
            return;
        }

        char mark[4];
        juce::int32 size = 0;
        if (! read (stream, mark, sizeof mark) || std::memcmp (mark, kStateMark, sizeof mark) != 0
            || ! read (stream, &size, sizeof size) || size <= 0 || size > (1 << 24))
            return;
        juce::MemoryBlock state (static_cast<std::size_t> (size));
        if (! read (stream, state.getData(), state.getSize()))
            return;
        publish(); // or what FL has moved would stay where it is
        const juce::ScopedValueSetter<bool> quiet (hostKnows_, true);
        processor_.setStateInformation (state.getData(), size);
        prepare (processor_.getSampleRate()); // the project's own performance, from its start
    }

    //============================================================================== sound
    void _stdcall Eff_Render (PWAV32FS source, PWAV32FS dest, int length) override
    {
        const auto* in = reinterpret_cast<const float (*)[2]> (source);
        auto* out = reinterpret_cast<float (*)[2]> (dest);
        render (length, [&] (int at, int n)
        {
            for (int i = 0; i < n; ++i) { left_[i] = in[at + i][0]; right_[i] = in[at + i][1]; }
        },
        [&] (int at, int n)
        {
            for (int i = 0; i < n; ++i) { out[at + i][0] = left_[i]; out[at + i][1] = right_[i]; }
        });
    }

    void _stdcall Gen_Render (PWAV32FS dest, int& length) override
    {
        auto* out = reinterpret_cast<float (*)[2]> (dest);
        render (length, [] (int, int) {}, [&] (int at, int n)
        {
            const auto level = voices_.level();
            float l = 1, r = 1;
            host_.ComputeLRVol (l, r, level.pan, level.volume);
            gainL_.aim (l);
            gainR_.aim (r);
            for (int i = 0; i < n; ++i) { left_[i] *= gainL_.next(); right_[i] *= gainR_.next(); }
            // Other channels may be adding to the same buffer. This is FL's own lock, and its rule for
            // plugins that play on a core of their own. It is held only while these numbers are added.
            host_.LockMix_Shared_Old();
            for (int i = 0; i < n; ++i) { out[at + i][0] += left_[i]; out[at + i][1] += right_[i]; }
            host_.UnlockMix_Shared_Old();
        });
        voices_.giveBack (host_);
    }

    //============================================================================== notes
    TVoiceHandle _stdcall TriggerVoice (PVoiceParams p, intptr_t tag) override
    {
        if (! isInstrument || p == nullptr) return FVH_Null;
        return voices_.trigger (p, tag, tkt::fl::techniqueOf (static_cast<int> (host_.Voice_ProcessEvent (tag, FPV_GetColor, 0, 0))));
    }
    void _stdcall Voice_Release (TVoiceHandle h) override { voices_.release (h); }
    void _stdcall Voice_Kill (TVoiceHandle h) override { voices_.kill (h); }
    int _stdcall Voice_ProcessEvent (TVoiceHandle, int, int, int) override { return 0; }
    int _stdcall Voice_Render (TVoiceHandle, PWAV32FS, int&) override { return FVR_NoMoreData; }
    void _stdcall NewTick() override {}
    void _stdcall MIDITick() override {}
    void _stdcall MsgIn (intptr_t) override {}
    int _stdcall OutputVoice_ProcessEvent (TOutVoiceHandle, int, int, int) override { return 0; }
    void _stdcall OutputVoice_Kill (TVoiceHandle) override {}

    /** Controllers and pressure. FL turns the pitch wheel into the notes' own pitch by itself. */
    void _stdcall MIDIIn (int& message) override
    {
        const int kind = message & 0xf0;
        if (! isInstrument || (kind != 0xb0 && kind != 0xd0))
            return;
        FLStudioPlugin* none = nullptr;
        active.compare_exchange_strong (none, this);
        if (active == this) // FL gives a controller to every channel; only the one in use follows it
            messages_.put (message);
    }

private:
    static constexpr int kParams = static_cast<int> (isInstrument ? std::size (tkt::fl::kInstrumentOrder) : std::size (tkt::fl::kEffectOrder));
    static constexpr const std::string_view* order() { return isInstrument ? tkt::fl::kInstrumentOrder.data() : tkt::fl::kEffectOrder.data(); }

    struct Knob
    {
        juce::RangedAudioParameter* parameter = nullptr;
        std::atomic<bool> moved { false }, hint { false };
    };

    /** Reaches a new level in 96 samples, before a new note has come through the amp (116 at 48 kHz). */
    struct Gain
    {
        void aim (float to) noexcept { if (! juce::exactlyEqual (to, target)) { target = to; left = 96; step = (to - value) / 96; } }
        float next() noexcept
        {
            if (left > 0) value = --left == 0 ? target : value + step;
            return value;
        }
        float value = 1, target = 1, step = 0;
        int left = 0;
    };

    /** What has come from FL's threads since the last block, in order. A hand that moves faster than it can be played
        loses the oldest. */
    class MidiQueue
    {
    public:
        static constexpr std::size_t kMost = 256;
        void put (int message) noexcept { at (last_.fetch_add (1)).store (message | kThere, std::memory_order_release); }
        template <typename Function> void take (Function&& f) noexcept
        {
            const auto last = last_.load (std::memory_order_acquire);
            if (last - next_ > messages_.size()) next_ = last - static_cast<unsigned> (messages_.size());
            for (; next_ != last; ++next_)
            {
                const int m = at (next_).exchange (0, std::memory_order_acquire);
                if (m == 0)
                    return; // it is being written at this moment, and comes with the next block
                f (m & ~kThere);
            }
        }

    private:
        static constexpr int kThere = 1 << 24; // so that no message is 0
        std::atomic<int>& at (unsigned i) noexcept { return messages_[i % messages_.size()]; }
        std::array<std::atomic<int>, kMost> messages_ {};
        std::atomic<unsigned> last_ { 0 };
        unsigned next_ = 0;
    };

    juce::RangedAudioParameter* parameterAt (intptr_t i) const noexcept { return i >= 0 && i < kParams ? knobs_[i].parameter : nullptr; }
    static int numberOf (const juce::RangedAudioParameter& p) noexcept
    {
        const float v = static_cast<const juce::AudioProcessorParameter&> (p).getValue();
        return juce::roundToInt ((p.isDiscrete() ? p.convertTo0to1 (p.convertFrom0to1 (v)) : v) * static_cast<float> (kKnob)); // a switch knows only its steps
    }
    static juce::String valueText (const juce::RangedAudioParameter& p, float normalised)
    {
        return (static_cast<const juce::AudioProcessorParameter&> (p).getText (normalised, 64) + " " + p.getLabel()).trim();
    }
    /** What a key does that plays no note of its own, for the piano roll. */
    static juce::String keyName (int key)
    {
        using tkt::Hand;
        if (key == Hand::kStrumDown) return "Strum down";
        if (key == Hand::kStrumUp) return "Strum up";
        if (key == Hand::kKill) return "Kill switch";
        if (const int technique = key - Hand::kFirstSwitch; technique >= 0 && technique < static_cast<int> (tkt::fl::kTechniques.size()))
            return tkt::fl::kTechniques[static_cast<std::size_t> (technique)];
        if (key == tkt::Engine::kRiffHome) return "Riff";
        if (key >= 0 && key < tkt::Engine::kRiffKeys) return "Riff " + juce::String (key < tkt::Engine::kRiffHome ? "" : "+") + juce::String (key - tkt::Engine::kRiffHome);
        return {};
    }
    /** FL can also send 0 to 2^30, to plugins that ask for it. We do not, so a number that large is one of those. */
    static int own (int value) noexcept { return value > (1 << 20) ? static_cast<int> ((static_cast<juce::int64> (value) + 8192) >> 14) : value; }

    void hint (int i)
    {
        auto& p = *knobs_[i].parameter;
        auto text = (p.getName (100) + ": " + valueText (p, static_cast<juce::AudioProcessorParameter&> (p).getValue())).toStdString();
        host_.OnHint (HostTag, text.data());
    }

    /** Window thread: tells the window and the saved state what FL has moved. */
    void publish()
    {
        const juce::ScopedValueSetter<bool> quiet (hostKnows_, true);
        for (auto& k : knobs_)
            if (k.moved.exchange (false))
                k.parameter->sendValueChangedMessageToListeners (static_cast<juce::AudioProcessorParameter*> (k.parameter)->getValue());
    }

    //==============================================================================
    /** Window thread. Waits for the block that is being played. */
    void prepare (double sampleRate)
    {
        while (busy_.exchange (true, std::memory_order_acquire))
            juce::Thread::sleep (1);
        processor_.setRateAndBufferSizeDetails (sampleRate, kBlock);
        processor_.prepareToPlay (sampleRate, kBlock);
        midi_.ensureSize (static_cast<int> (MidiQueue::kMost) * 9); // each takes three bytes and six for its place
        busy_.store (false, std::memory_order_release);
        host_.Dispatcher (HostTag, FHD_SetLatency, 0, processor_.getLatencySamples());
    }

    /** `fill` puts the input of n samples into left_ and right_, and `take` fetches the output. The engine is
        never held while FL is called: FL's window thread may be waiting in prepare() with a lock of FL's. */
    template <typename Fill, typename Take>
    void render (int length, Fill&& fill, Take&& take) noexcept
    {
        time_ = {};
        blockPlaying_ = playing_;
        if (blockPlaying_)
            host_.Dispatcher (HostTag, FHD_GetMixingTime, 0, reinterpret_cast<intptr_t> (&time_));

        for (int at = 0; at < length;)
        {
            const int n = juce::jmin (kBlock, length - at);
            fill (at, n);
            if (! busy_.exchange (true, std::memory_order_acquire))
            {
                if (at == 0) takeEvents();
                offset_ = at;
                float* channels[] = { left_, right_ };
                juce::AudioBuffer<float> audio (channels, 2, n);
                processor_.processBlock (audio, noMidi_);
                busy_.store (false, std::memory_order_release);
            }
            else
            {
                juce::FloatVectorOperations::clear (left_, n);
                juce::FloatVectorOperations::clear (right_, n);
            }
            take (at, n);
            at += n;
        }
    }

    /** Everything that has arrived since the last block. */
    void takeEvents() noexcept
    {
        if (voices_.takeFlush())
            processor_.reset();
        if (! isInstrument)
            return;
        midi_.clear();
        messages_.take ([this] (int m)
        {
            const juce::uint8 bytes[] = { static_cast<juce::uint8> (m & 0xf0), static_cast<juce::uint8> ((m >> 8) & 127), static_cast<juce::uint8> ((m >> 16) & 127) };
            midi_.addEvent (bytes, 3, 0);
        });
        processor_.takeIn (midi_, 1);
        voices_.play (processor_.engine());
    }

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        const double bpm = bpm_;
        info.setBpm (bpm);
        info.setPpqPosition (time_.t + (blockPlaying_ ? offset_ * bpm / (60.0 * processor_.getSampleRate()) : 0.0));
        info.setIsPlaying (blockPlaying_);
        return info;
    }

    //============================================================================== the window
    void openEditor (void* parent)
    {
        closeEditor();
        publish();
        editor_.reset (processor_.createEditorAndMakeActive());
        if (editor_ == nullptr)
            return;
        editor_->setHostContext (this);
        editor_->setOpaque (true);
        editor_->setTopLeftPosition (0, 0);
        int flags = editor_->wantsLayerBackedView() ? 0 : juce::ComponentPeer::windowRequiresSynchronousCoreGraphicsRendering;
       #if JUCE_MAC && ! JucePlugin_EditorRequiresKeyboardFocus
        flags |= juce::ComponentPeer::windowIgnoresKeyPresses; // FL's space bar and its typing keyboard stay FL's
       #endif
        editor_->addToDesktop (flags, parent);
        if (auto* peer = editor_->getPeer())
            peer->setWindowsCanUseMultiTouch (editor_->usesWindowsMultiTouch());
        editor_->setVisible (true);
        editor_->addComponentListener (this);
        EditorHandle = reinterpret_cast<decltype (EditorHandle)> (editor_->getWindowHandle());
    }

    void closeEditor()
    {
        if (editor_ == nullptr)
            return;
        EditorHandle = {};
        juce::PopupMenu::dismissAllActiveMenus();
        editor_->removeComponentListener (this);
        editor_->removeFromDesktop();
        processor_.editorBeingDeleted (editor_.get());
        editor_.reset();
    }

    void componentMovedOrResized (juce::Component&, bool, bool resized) override
    {
        if (resized) host_.Dispatcher (HostTag, FHD_EditorResized, 0, 0); // FL fits its window to ours
    }

    // What our own window, or a preset, has moved.
    void audioProcessorParameterChanged (juce::AudioProcessor*, int index, float) override
    {
        if (hostKnows_)
            return;
        const int i = numbers_[static_cast<std::size_t> (index)];
        if (i < 0)
            return;
        host_.OnParamChanged (HostTag, i, numberOf (*knobs_[i].parameter));
        hint (i);
    }
    /** An order of pedals is no parameter, so FL has to be told that there is something to save. */
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& details) override
    {
        if (details.nonParameterStateChanged) host_.Dispatcher (HostTag, FHD_SetDirty, 0, 0);
    }

    /** FL's own menu for a parameter: automation clip, link to controller and so on. The window asks for it
        the way it asks a VST3 host, with getHostContext(). */
    struct Menu final : juce::HostProvidedContextMenu
    {
        Menu (TFruityPlugHost& h, TPluginTag t, int i) : host (h), tag (t), index (i) {}

        juce::PopupMenu getEquivalentPopupMenu() const override
        {
            juce::PopupMenu menu;
            for (int item = 0; item < 100; ++item)
            {
                const auto* e = reinterpret_cast<const TParamMenuEntry*> (host.Dispatcher (tag, FHD_GetParamMenuEntry, index, item));
                if (e == nullptr || e->Name == nullptr)
                    break;
                if (const auto name = hostText (e->Name); name == "-")
                    menu.addSeparator();
                else
                    menu.addItem (name, (e->Flags & FHP_Disabled) == 0, (e->Flags & FHP_Checked) != 0,
                                  [&h = host, t = tag, i = index, item] { h.Dispatcher (t, FHD_ParamMenu, i, item); });
            }
            return menu;
        }
        void showNativeMenu (juce::Point<int>) const override { getEquivalentPopupMenu().showMenuAsync ({}); }

        TFruityPlugHost& host;
        const TPluginTag tag;
        const int index;
    };

    std::unique_ptr<juce::HostProvidedContextMenu> getContextMenuForParameter (const juce::AudioProcessorParameter* p) const override
    {
        const int i = p != nullptr ? numbers_[static_cast<std::size_t> (p->getParameterIndex())] : -1;
        return i >= 0 ? std::make_unique<Menu> (host_, HostTag, i) : nullptr;
    }

    //==============================================================================
    static void write (IStream* s, const void* data, std::size_t size)
    {
        ULONG written = 0;
        s->Write (data, static_cast<ULONG> (size), &written);
    }

    /** False if the stream ends first. On a Mac the SDK's ULONG has 64 bits, and a host may fill in 32 of them. */
    static bool read (IStream* s, void* data, std::size_t size)
    {
        auto* to = static_cast<char*> (data);
        while (size > 0)
        {
            ULONG got = 0;
            s->Read (to, static_cast<ULONG> (size), &got);
            const auto n = static_cast<std::size_t> (static_cast<juce::uint32> (got));
            if (n == 0 || n > size)
                return false;
            to += n;
            size -= n;
        }
        return true;
    }

    static inline std::atomic<FLStudioPlugin*> active { nullptr }; // the channel last opened, focused or played

    const juce::ScopedJuceInitialiser_GUI juce_; // first in, last out
    TFruityPlugHost& host_;
    PluginProcessor processor_;
    Knob knobs_[kParams];
    std::vector<int> numbers_; // FL's number for a parameter, by the processor's
    std::unique_ptr<juce::AudioProcessorEditor> editor_;
    bool hostKnows_ = false; // window thread

    std::atomic<bool> busy_ { false }, playing_ { false };
    std::atomic<double> bpm_ { 120.0 };
    std::atomic<float> samplesPerTick_ { 0.0f };
    int ticks_ = 0; // to a quarter note, as told with the time signature. Window thread
    MidiQueue messages_;
    tkt::fl::Voices voices_;

    // Audio thread only.
    juce::MidiBuffer midi_, noMidi_;
    float left_[kBlock] {}, right_[kBlock] {};
    Gain gainL_, gainR_;
    TFPTime time_ {};
    int offset_ = 0;
    bool blockPlaying_ = false;
};

} // namespace

//==============================================================================
#if JUCE_WINDOWS
extern "C" __declspec (dllexport) TFruityPlug* _stdcall CreatePlugInstance (TFruityPlugHost* host, TPluginTag tag) { return new FLStudioPlugin (host, tag); }

extern "C" BOOL WINAPI DllMain (HINSTANCE instance, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
        juce::Process::setCurrentModuleInstanceHandle (instance);
    return TRUE;
}
#else
extern "C" __attribute__ ((visibility ("default"))) TFruityPlug* CreatePlugInstance (TFruityPlugHost* host, TPluginTag tag) { return new FLStudioPlugin (host, tag); }
#endif
