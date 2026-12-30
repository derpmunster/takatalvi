#include "Playing.h"
#include "EngineKeeper.h"
#include <algorithm>
#include <cmath>
#include <utility>

using tkt::kMaxFret;
using tkt::kMaxStrings;
using tkt::Part;

namespace {

/** One string in one number, so that nobody ever sees half of a stroke. */
struct Packed
{
    static std::uint64_t pack (const ui::PlayModel::Sounding& s) noexcept
    {
        const auto part = [] (float v) { return static_cast<std::uint64_t> (std::lround (std::clamp (v, 0.0f, 1.0f) * 127.0f)); };
        const auto bend = static_cast<std::uint16_t> (static_cast<std::int16_t> (std::lround (std::clamp (s.bendCents, -8000.0f, 8000.0f) * 4.0f)));
        return (s.rings ? 1u : 0u) | static_cast<std::uint64_t> (s.fret) << 1u | part (s.velocity) << 6u | part (s.palm) << 13u
             | static_cast<std::uint64_t> (bend) << 20u | static_cast<std::uint64_t> (s.strokes & strokeBits) << 36u;
    }
    static ui::PlayModel::Sounding unpack (std::uint64_t v) noexcept
    {
        ui::PlayModel::Sounding s;
        s.rings = (v & 1u) != 0;
        s.fret = static_cast<int> (v >> 1u & 31u);
        s.velocity = static_cast<float> (v >> 6u & 127u) / 127.0f;
        s.palm = static_cast<float> (v >> 13u & 127u) / 127.0f;
        s.bendCents = static_cast<float> (static_cast<std::int16_t> (static_cast<std::uint16_t> (v >> 20u & 0xffffu))) / 4.0f;
        s.strokes = static_cast<std::uint32_t> (v >> 36u);
        return s;
    }
    static constexpr std::uint32_t strokeBits = 0x0fffffff;
};

/** The same note, octaves away if the instrument has not got it. */
int within (int note, const tkt::Tuning& t) noexcept
{
    const int low = t.midi[0], high = t.midi[static_cast<std::size_t> (t.strings - 1)] + kMaxFret;
    while (note < low) note += 12;
    while (note > high) note -= 12;
    return note;
}

struct Nobody final : tkt::PerformanceSink
{
    void stroke (const tkt::Stroke&) noexcept override {}
    void release (const tkt::Release&) noexcept override {}
};

/** What a hand is going to strike and to let go. */
struct Chord final : tkt::PerformanceSink
{
    void stroke (const tkt::Stroke& s) noexcept override { strokes[s.string] = s; has[s.string] = true; }
    void release (const tkt::Release& r) noexcept override { ends[r.string] = true; }
    void bend (const tkt::Bend& b) noexcept override { bends[b.string] = true; }
    std::array<tkt::Stroke, kMaxStrings> strokes {};
    std::array<bool, kMaxStrings> has {}, ends {}, bends {};
};

/** What a hand holds that nobody else will let go of: neither a key nor the pedal. */
struct Loose
{
    explicit Loose (tkt::Hand hand) noexcept // a copy, to try things on
    {
        Chord keyless, pedal, alone;
        hand.bend (0, -1, 0.0f, keyless); // every finger that no key has put there
        for (std::size_t s = 0; s < single.size(); ++s) single[s] = keyless.bends[s] && hand.fretOn (static_cast<int> (s)) >= 0;
        hand.sustain (0, false, pedal);
        hand.endStrum (0, alone);
        chord = alone.ends;
        for (std::size_t s = 0; s < single.size(); ++s) single[s] = single[s] && ! pedal.ends[s] && ! chord[s];
    }
    std::array<bool, kMaxStrings> single {}; ///< struck by itself, from the window or in a riff
    std::array<bool, kMaxStrings> chord {};  ///< of a chord that was struck while no key was down
};

constexpr int noRoot = 0xff;

} // namespace

Playing::Playing (juce::AudioProcessor& p, WindowHands& h) : processor_ (p), hands_ (h), instrument_ (p)
{
    instrument_.onOtherSide = [this] { tellHost (processor_); };
    wantedRoot_ = seenRoot_ = noRoot;
    root_ = guitar_.midi[0];
    bassHand_.setTuning (bass_);
}

//============================================================================== the window
/** False when the host has stopped calling. What is struck then would come all at once later. */
bool Playing::someoneListens() const noexcept
{
    return running_.load (std::memory_order_relaxed) && juce::Time::getMillisecondCounter() - lastBlock_.load (std::memory_order_relaxed) < 1000u;
}

void Playing::setRoot (int note)
{
    note = juce::jlimit (0, 127, note);
    const int before = wantedRoot_;
    if ((before & 0xff) == note && root() == note)
        return;
    wantedRoot_ = ((before >> 8) + 1) % (1 << 20) * 256 + note;
    tellHost (processor_);
}

int Playing::root() const
{
    const int wanted = wantedRoot_;
    if (seenRoot_.load (std::memory_order_acquire) == wanted)
        return root_;
    return (wanted & 0xff) == noRoot ? guitar_.midi[0] : wanted & 0xff;
}

bool Playing::strum (bool up, float speed, float velocity, float position, float palm)
{
    const bool bass = instrument_.showsBass();
    if (! someoneListens() || ! hands_.strum (up, speed, velocity, position, palm, bass))
        return false;
    strumHeld_[bass] = true;
    return true;
}

void Playing::endStrum()
{
    bool held = false;
    for (const bool bass : { false, true })
        if (std::exchange (strumHeld_[bass], false))
        {
            hands_.endStrum (ringSeconds, bass);
            held = true;
        }
    if (! held && someoneListens()) hands_.endStrum (0, instrument_.showsBass());
}

bool Playing::strike (const tkt::Stroke& s)
{
    const bool bass = instrument_.showsBass();
    if (s.string >= tuning (partOf (bass)).strings || ! someoneListens() || ! hands_.strike (s, bass))
        return false;
    heldString_[bass][s.string] = true;
    return true;
}

void Playing::letGo (int string)
{
    if (string < 0 || string >= kMaxStrings)
        return;
    bool held = false;
    for (const bool bass : { false, true })
        if (std::exchange (heldString_[bass][static_cast<std::size_t> (string)], false))
        {
            hands_.letGo (string, ringSeconds, bass);
            held = true;
        }
    if (! held && someoneListens()) hands_.letGo (string, 0, instrument_.showsBass());
}

ui::PlayModel::Sounding Playing::sounding (Part p, int string) const
{
    if (string < 0 || string >= kMaxStrings)
        return {};
    auto s = Packed::unpack (shown_[static_cast<std::size_t> (p)][static_cast<std::size_t> (string)].load (std::memory_order_relaxed));
    s.rings = s.rings && someoneListens() && projects_ == projectSeen_;
    return s;
}

tkt::Tuning Playing::tuning (Part p) const { return p == Part::Bass ? bass_ : guitar_; }

//============================================================================== the project
void Playing::save (juce::ValueTree& state) const
{
    if (instrument_.showsBass()) state.setProperty ("instrument", "bass", nullptr);
    else                         state.removeProperty ("instrument", nullptr);
    if (const int note = wantedRoot_ & 0xff; note != noRoot) state.setProperty ("strum_root", note, nullptr);
    else                                                     state.removeProperty ("strum_root", nullptr);
}

void Playing::load (const juce::ValueTree& state)
{
    instrument_.showBass (state.getProperty ("instrument").toString() == "bass");
    const int note = state.getProperty ("strum_root", noRoot);
    wantedRoot_ = ((wantedRoot_ >> 8) + 1) % (1 << 20) * 256 + (note >= 0 && note < 128 ? note : noRoot);
    ++projects_;
}

//============================================================================== the audio thread
void Playing::prepare (double sampleRate) noexcept
{
    sampleRate_ = sampleRate;
    bassHand_.prepare (sampleRate);
    hands_.forget();
    lastBlock_ = juce::Time::getMillisecondCounter(); // it will come soon
    running_ = true;
}

void Playing::startOver (tkt::Engine& engine) noexcept
{
    nothingSounds();
    projectSeen_ = projects_.load();
    seenRoot_ = -1;
    takeRoot (engine);
}

void Playing::nothingSounds() noexcept
{
    for (auto& part : shown_)
        for (auto& string : part)
            string.fetch_and (~std::uint64_t { 1 }, std::memory_order_relaxed);
    sides_ = {};
    bassHand_.reset();
    pedal_ = false;
}

/** What the window chose stands until another key comes down, also when the performance starts again. */
void Playing::takeRoot (tkt::Engine& engine) noexcept
{
    const int wanted = wantedRoot_;
    if (wanted == seenRoot_.load (std::memory_order_relaxed))
        return;
    chosenRoot_ = (wanted & 0xff) == noRoot ? -1 : wanted & 0xff;
    engine.hand().setRoot (chosenRoot_ < 0 ? -1 : within (chosenRoot_, guitar_));
    engineRoot_ = engine.hand().root();
    root_ = rootNow (engine);
    seenRoot_.store (wanted, std::memory_order_release);
}

/** The bass goes lower than the guitar, so what was chosen may be another octave than what the guitar plays. */
int Playing::rootNow (tkt::Engine& engine) const noexcept
{
    const int played = engine.hand().root();
    return chosenRoot_ >= 0 && played == engineRoot_ ? chosenRoot_ : played;
}

tkt::Hand& Playing::handOf (tkt::Engine& engine, bool bass) noexcept { return bass ? bassHand_ : engine.hand(); }

void Playing::begin (tkt::Engine& engine, float wheel) noexcept
{
    lastBlock_.store (juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
    if (! running_.exchange (true)) // it was stopped, and goes on as if nothing had been
    {
        engine.allNotesOff (0);
        nothingSounds();
    }

    if (const auto project = projects_.load(); project != projectSeen_.load (std::memory_order_relaxed))
    {
        bool any = engine.riffPosition() >= 0;
        for (int s = 0; s < kMaxStrings; ++s)
            any = any || engine.hand().fretOn (s) >= 0 || (shownAt (Part::GuitarLeft, s).load (std::memory_order_relaxed) & 1u) != 0
                      || (shownAt (Part::Bass, s).load (std::memory_order_relaxed) & 1u) != 0 || sides_[1].strings[static_cast<std::size_t> (s)].how != Mine::How::Nothing;
        if (any) engine.allNotesOff (0);
        nothingSounds();
        projectSeen_ = project;
    }
    takeRoot (engine);
    bassHand_.setPalmWheel (wheel);
    forgetWhatIsGone (engine);

    hands_.take ([&] (const Gesture& g)
    {
        auto& strings = sides_[g.bass].strings;
        const auto letRing = [&] (Mine& m) { m.ends = std::max (now_, m.struck + static_cast<std::int64_t> (static_cast<double> (g.ring) * sampleRate_)); };
        switch (g.what)
        {
            case WindowHands::What::Strum:  strum (engine, g); break;
            case WindowHands::What::Strike: strike (engine, g, wheel); break;
            case WindowHands::What::EndStrum:
                for (auto& m : strings) if (m.how == Mine::How::Chord) letRing (m);
                if (g.ring <= 0 && ! g.bass) engine.endStrum (0); // also what a controller has struck
                break;
            case WindowHands::What::LetGo:
                if (auto& m = strings[g.stroke.string]; m.how == Mine::How::Single) letRing (m);
                break;
            case WindowHands::What::HoldRiff:  engine.noteOn (0, tkt::Engine::kRiffHome, 1.0f); break;
            case WindowHands::What::LetRiffGo: engine.noteOff (0, tkt::Engine::kRiffHome); break;
        }
        endDue (engine); // before what comes next in this block
    });
    endDue (engine);
}

void Playing::end (tkt::Engine& engine, int n) noexcept
{
    now_ += n;
    root_.store (rootNow (engine), std::memory_order_relaxed);
}

/** What a key, a riff or the pedal has taken over on the guitar is theirs from then on, and they let go of it. */
void Playing::forgetWhatIsGone (tkt::Engine& engine) noexcept
{
    auto& strings = sides_[0].strings;
    if (std::all_of (strings.begin(), strings.end(), [] (const Mine& m) { return m.how == Mine::How::Nothing; }))
        return;
    const Loose loose (engine.hand());
    for (std::size_t s = 0; s < strings.size(); ++s)
        if (auto& m = strings[s]; m.how != Mine::How::Nothing && m.struck < now_)
            if (engine.hand().fretOn (static_cast<int> (s)) != m.fret || ! (m.how == Mine::How::Chord ? loose.chord : loose.single)[s])
                m = {};
}

/** A take is up to 12 ms late. */
std::int64_t Playing::arrival (const tkt::Stroke& s) const noexcept
{
    return now_ + s.sampleOffset + static_cast<std::int64_t> (0.03 * sampleRate_);
}

void Playing::Side::sends (const tkt::Stroke& s, std::int64_t until) noexcept
{
    auto& next = nextOwn[s.string];
    own[s.string][next] = { s, until };
    next = static_cast<std::uint8_t> ((next + 1u) % own[s.string].size());
}

bool Playing::Side::sent (const tkt::Stroke& s, std::int64_t now) const noexcept
{
    const auto& all = own[s.string];
    return std::any_of (all.begin(), all.end(), [&] (const Own& o)
    {
        return now <= o.until && o.stroke.fret == s.fret && o.stroke.up == s.up && o.stroke.art == s.art && std::abs (o.stroke.palm - s.palm) < 1e-3f;
    });
}

void Playing::strum (tkt::Engine& engine, const Gesture& g) noexcept
{
    auto& side = sides_[g.bass];
    auto& strings = side.strings;
    auto& hand = handOf (engine, g.bass);
    const float position = g.stroke.position >= 0 ? g.stroke.position : engine.hand().pickPosition();
    const bool riff = ! g.bass && engine.riffPosition() >= 0;

    // The hand comes off what it still lets ring, so that this strum finds the chord of now. Nobody hears that yet.
    Nobody nobody;
    std::array<bool, kMaxStrings> before {}, riffs {};
    for (std::size_t s = 0; s < strings.size(); ++s)
    {
        riffs[s] = riff && strings[s].shared;
        before[s] = strings[s].how != Mine::How::Nothing && ! riffs[s];
        if (before[s]) hand.perform (tkt::Release { 0, static_cast<std::uint8_t> (s) }, nobody);
    }
    // A chord that a controller has struck while no key was down is anybody's. What keys or the pedal hold is theirs.
    const Loose loose (hand);
    bool held = false;
    for (std::size_t s = 0; s < strings.size(); ++s) held = held || (hand.fretOn (static_cast<int> (s)) >= 0 && ! loose.chord[s]);
    if (g.bass) bassHand_.setRoot (within (rootNow (engine), bass_));

    Chord chord;
    auto ahead = hand;
    ahead.strum (0, g.stroke.up, g.speed, g.stroke.velocity, position, chord, g.stroke.palm);
    for (std::size_t s = 0; s < strings.size(); ++s)
        if (before[s] && (riff || ! chord.has[s])) // while a riff runs, what was struck just now is still to come
            damp (engine, g.bass, static_cast<int> (s));

    if (g.bass)
    {
        ToBass toBass (engine);
        bassHand_.strum (0, g.stroke.up, g.speed, g.stroke.velocity, position, toBass, g.stroke.palm);
    }
    else
        engine.strum (0, g.stroke.up, g.speed, g.stroke.velocity, position, g.stroke.palm);

    for (std::size_t s = 0; s < strings.size(); ++s)
    {
        if (chord.has[s]) side.sends (chord.strokes[s], arrival (chord.strokes[s]));
        if (chord.has[s] && ! held) strings[s] = { Mine::How::Chord, false, now_, kNever, chord.strokes[s].fret };
        else if (! riffs[s])        strings[s] = {};
    }
}

void Playing::strike (tkt::Engine& engine, Gesture g, float wheel) noexcept
{
    auto& s = g.stroke;
    if (s.string >= tuning (partOf (g.bass)).strings)
        return;
    auto& mine = sides_[g.bass].strings[s.string];
    auto& hand = handOf (engine, g.bass);
    int fingered = hand.fretOn (s.string);
    if (g.bass && fingered < 0)
        if (const auto now = Packed::unpack (shownAt (Part::Bass, s.string).load (std::memory_order_relaxed)); now.rings) fingered = now.fret;

    if (s.fret > kMaxFret) s.fret = static_cast<std::uint8_t> (std::max (0, fingered));
    if (s.position < 0) s.position = engine.hand().pickPosition();
    if (s.palm < 0) s.palm = wheel;
    if (s.palm > 0 && s.art == tkt::Articulation::Open) s.art = tkt::Articulation::PalmMute;
    s.sampleOffset = 0;
    sides_[g.bass].sends (s, arrival (s));

    if (g.bass)
    {
        ToBass toBass (engine);
        bassHand_.perform (s, toBass);
    }
    else if (mine.how == Mine::How::Nothing && fingered == s.fret && engine.riffPosition() < 0)
    {
        // A key holds this string at this fret, and goes on holding it: one string of its chord is strummed.
        Nobody nobody;
        const auto before = hand;
        for (int other = 0; other < guitar_.strings; ++other)
            if (other != s.string) hand.perform (tkt::Release { 0, static_cast<std::uint8_t> (other) }, nobody);
        engine.strum (0, s.up, 1.0f, s.velocity, s.position, s.palm);
        hand = before;
        return;
    }
    else
        engine.perform (s);
    mine = { Mine::How::Single, false, now_, kNever, s.fret };
}

void Playing::damp (tkt::Engine& engine, bool bass, int string) noexcept
{
    const tkt::Release r { 0, static_cast<std::uint8_t> (string) };
    if (! bass)
    {
        engine.perform (r);
        return;
    }
    ToBass toBass (engine);
    bassHand_.perform (r, toBass);
}

/** What has rung long enough. It ends where a block begins, so that it is over before a key of this block takes the
    string. The pedal lets it ring on. */
void Playing::endDue (tkt::Engine& engine) noexcept
{
    const bool riff = engine.riffPosition() >= 0;
    for (const bool bass : { false, true })
    {
        bool chordEnds = false;
        auto& strings = sides_[bass].strings;
        for (std::size_t s = 0; s < strings.size(); ++s)
        {
            auto& m = strings[s];
            const bool handKnows = m.how == Mine::How::Chord && ! bass; // of the pedal, and of keys that took it over
            if (m.how == Mine::How::Nothing || m.ends > now_ || (pedal_ && ! handKnows))
                continue;
            if (m.shared && riff)
                continue; // a riff lets go of its own notes, at the latest when it stops
            if (m.how == Mine::How::Chord) chordEnds = true;
            else                           damp (engine, bass, static_cast<int> (s));
            m = {};
        }
        if (! chordEnds)
            continue;
        if (! bass)
        {
            engine.endStrum (0);
            continue;
        }
        ToBass toBass (engine);
        bassHand_.endStrum (0, toBass);
    }
}

//============================================================================== what the strings get
void Playing::played (Part part, std::int64_t, const tkt::Stroke& stroke) noexcept
{
    auto& shown = shownAt (part, stroke.string);
    auto s = Packed::unpack (shown.load (std::memory_order_relaxed));
    s.strokes = s.strokes + 1;
    s.rings = true;
    s.fret = stroke.fret;
    s.velocity = stroke.velocity;
    s.palm = stroke.art == tkt::Articulation::Dead ? 1.0f : stroke.palm;
    s.bendCents = stroke.bendCents;
    shown.store (Packed::pack (s), std::memory_order_relaxed);

    if (part != Part::GuitarLeft && part != Part::Bass)
        return;
    auto& side = sides_[part == Part::Bass];
    auto& m = side.strings[stroke.string];
    if (m.how == Mine::How::Nothing || side.sent (stroke, now_))
        return;
    if (part == Part::GuitarLeft && m.how == Mine::How::Single)
    {
        m.shared = true;
        return;
    }
    m = {}; // whoever has struck it now lets go of it
    Nobody nobody;
    if (part == Part::Bass) bassHand_.perform (tkt::Release { 0, stroke.string }, nobody);
}

void Playing::released (Part part, std::int64_t, const tkt::Release& r) noexcept
{
    shownAt (part, r.string).fetch_and (~std::uint64_t { 1 }, std::memory_order_relaxed);
}

void Playing::bent (Part part, std::int64_t, const tkt::Bend& b) noexcept
{
    auto& shown = shownAt (part, b.string);
    auto s = Packed::unpack (shown.load (std::memory_order_relaxed));
    s.bendCents = b.cents;
    shown.store (Packed::pack (s), std::memory_order_relaxed);
}
