#include "Board.h"
#include "KindSwitch.h"
#include <tkt/Engine.h>
#include <algorithm>
#include <cmath>
#include <utility>

// What the player does: the keys, the controllers, a riff, and the bass that follows the guitars.

namespace tkt {

//============================================================================== one thing after the other
/** While a riff runs, all that the player does waits for its own sample. Riff and keys then reach the hand in the
    order in which they are heard, whatever the size of the blocks. */
void Engine::does (Action a, int offset) noexcept
{
    if (riffs_.hasNews()) takeNews(); // a key may come right after its riff
    a.time = clock_ + std::max (0, offset);
    if (! riffRuns_)
    {
        act (a);
        return;
    }
    if (waitingCount_ == static_cast<int> (waiting_.size()))
    {
        // Far more than a hand can do. Early is better than lost: a lost release would leave a note ringing.
        for (const auto& w : waiting_) act (w);
        waitingCount_ = 0;
    }
    auto at = waitingCount_++;
    for (; at > 0 && waiting_[static_cast<std::size_t> (at - 1)].time > a.time; --at)
        waiting_[static_cast<std::size_t> (at)] = waiting_[static_cast<std::size_t> (at - 1)];
    waiting_[static_cast<std::size_t> (at)] = a;
}

void Engine::act (const Action& a) noexcept
{
    const int offset = static_cast<int> (a.time - clock_);
    auto& hand = this->hand();
    auto& strings = played();
    lock_.gathers = true;
    lock_.any = false;
    switch (a.what)
    {
        case What::NoteOn:
            if (a.key == Hand::kKill)
            {
                killId_ = a.touch.id >= 0 ? a.touch.id : a.key;
                changes (Change::KeyKills, offset, 1);
            }
            else if (riffNow_ != nullptr && riffNow_->program != nullptr && a.key >= 0 && a.key < std::min (kRiffKeys, lowestNote()))
                riffKeyDown (a.key, a.touch.id >= 0 ? a.touch.id : a.key, a.amount, a.time);
            else
                hand.noteOn (offset, a.key, a.amount, strings, a.touch);
            break;
        case What::NoteOff:
            if (a.key == killId_)
            {
                killId_ = -1;
                changes (Change::KeyKills, offset, 0);
                break;
            }
            riffKeyUp (a.key, a.time);
            hand.noteOff (offset, a.key, strings);
            break;
        case What::AllOff:
            // A riff player that does not run would keep this to itself, and stop the next riff with it.
            if (riffRuns_) riff_.allKeysUp (static_cast<int> (std::max (a.time, riffTo_) - riffTo_));
            riffKeyCount_ = 0;
            killId_ = -1;
            changes (Change::KeyKills, offset, 0);
            hand_.allNotesOff (offset, guitars_);
            bassHand_.allNotesOff (offset, bass_);
            break;
        case What::Bend:         hand.bend (offset, a.key, a.amount, strings); break;
        case What::Sustain:      hand.sustain (offset, a.on, strings); break;
        case What::PitchWheel:   hand.setBend (a.amount); break;
        case What::ModWheel:     hand.setPalmWheel (a.amount); break;
        case What::PickPosition: hand.setPickPosition (a.amount); break;
        case What::Strum:        hand.strum (offset, a.on, a.speed, a.amount, a.position >= 0 ? std::min (a.position, 1.0f) : hand.pickPosition(), strings, a.palm); break;
        case What::StrumWheel:   turnStrumWheel (a.amount, a.time); break;
        case What::EndStrum:     hand.endStrum (offset, strings); break;
        case What::Stroke:
        {
            auto s = a.stroke;
            s.sampleOffset = offset;
            hand_.perform (s, guitars_);
            break;
        }
        case What::Release:      hand_.perform (Release { offset, a.stroke.string }, guitars_); break;
        case What::BassStroke:
        {
            auto s = a.stroke;
            s.sampleOffset = offset;
            bassHand_.perform (s, bass_);
            break;
        }
        case What::Kill:         changes (Change::KeyKills, offset, a.on ? 1.0f : 0.0f); break;
        case What::BassRelease:  bassHand_.perform (Release { offset, a.stroke.string }, bass_); break;
    }
    lock_.gathers = false;
    followGathered();
}

/** Puts the bass or the guitars into the player's hands. What they hold is let go. The wheels and the pedal stay where
    they are, and what a riff has struck stays the riff's. */
void Engine::takeUp (bool bass) noexcept
{
    if (mode_ == Mode::Effect || bass == playsBass_)
        return;
    letBassGo (0); // it no longer follows
    auto& before = hand();
    auto& strings = played();
    playsBass_ = bass;
    hand().takeOver (before);
    if (riffRuns_) before.leave (0, strings);
    else           before.allNotesOff (0, strings);
}

//============================================================================== the player's side
void Engine::noteOn (int offset, int note, float velocity, const NoteTouch& touch) noexcept
{
    Action a;
    a.what = What::NoteOn;
    a.key = note;
    a.amount = velocity;
    a.touch = touch;
    does (a, offset);
}

/** For what has a key or an amount and nothing else. */
Engine::Action Engine::simple (What what, int key, float amount, bool on) noexcept
{
    Action a;
    a.what = what;
    a.key = key;
    a.amount = amount;
    a.on = on;
    return a;
}

void Engine::noteOff (int offset, int id) noexcept { does (simple (What::NoteOff, id, 0), offset); }
void Engine::bend (int offset, int id, float cents) noexcept { does (simple (What::Bend, id, cents), offset); }
void Engine::allNotesOff (int offset) noexcept { does (simple (What::AllOff, 0, 0), offset); }
void Engine::sustain (int offset, bool down) noexcept { does (simple (What::Sustain, 0, 0, down), offset); }
void Engine::pitchWheel (float cents, int offset) noexcept { does (simple (What::PitchWheel, 0, cents), offset); }
void Engine::modWheel (float amount, int offset) noexcept { does (simple (What::ModWheel, 0, amount), offset); }
void Engine::pickPosition (int offset, float position) noexcept { does (simple (What::PickPosition, 0, std::clamp (position, 0.0f, 1.0f)), offset); }
void Engine::strumWheel (int offset, float place) noexcept { does (simple (What::StrumWheel, 0, std::clamp (place, 0.0f, 1.0f)), offset); }
void Engine::endStrum (int offset) noexcept { does (simple (What::EndStrum, 0, 0), offset); }

void Engine::strum (int offset, bool up, float speed, float velocity, float position, float palm) noexcept
{
    auto a = simple (What::Strum, 0, velocity, up);
    a.speed = speed;
    a.position = position;
    a.palm = palm;
    does (a, offset);
}

Engine::Action Engine::striking (What what, const Stroke& s) noexcept
{
    Action a;
    a.what = what;
    a.stroke = s;
    return a;
}

void Engine::perform (const Stroke& s) noexcept { does (striking (What::Stroke, s), s.sampleOffset); }
void Engine::performBass (const Stroke& s) noexcept { does (striking (What::BassStroke, s), s.sampleOffset); }
void Engine::perform (const Release& r) noexcept
{
    Stroke s;
    s.string = r.string;
    does (striking (What::Release, s), r.sampleOffset);
}
void Engine::performBass (const Release& r) noexcept
{
    Stroke s;
    s.string = r.string;
    does (striking (What::BassRelease, s), r.sampleOffset);
}

void Engine::kill (const Kill& k) noexcept { does (simple (What::Kill, 0, 0, k.down), k.sampleOffset); }
void Engine::pressure (int offset, float amount) noexcept { changes (Change::Pressure, offset, std::clamp (amount, 0.0f, 1.0f)); }
/** A fader's middle is 12 dB down, as on a mixer. */
void Engine::expression (int offset, float amount) noexcept { amount = std::clamp (amount, 0.0f, 1.0f); changes (Change::Volume, offset, amount * amount); }

void Engine::changes (Change::Kind kind, int offset, float to) noexcept
{
    if (changeCount_ == static_cast<int> (changes_.size()))
        nextChange(); // a little early
    const Change c { clock_ + std::max (0, offset), kind, to };
    auto at = changeCount_++;
    for (; at > 0 && changes_[static_cast<std::size_t> (at - 1)].time > c.time; --at)
        changes_[static_cast<std::size_t> (at)] = changes_[static_cast<std::size_t> (at - 1)];
    changes_[static_cast<std::size_t> (at)] = c;
}

void Engine::nextChange() noexcept
{
    const auto c = changes_[0];
    std::move (changes_.begin() + 1, changes_.begin() + changeCount_, changes_.begin());
    --changeCount_;
    switch (c.kind)
    {
        case Change::Pressure:  pressure_ = c.value; break;
        case Change::Volume:    for (auto& p : parts_) p.volume.aim (c.value, rampSteps_); break;
        case Change::KeyKills:  setKill (KilledByKey, c.value > 0); break;
        case Change::RiffKills: setKill (KilledByRiff, c.value > 0); break;
    }
}

/** A switch in the guitar shorts its output to ground. What the pedals and the amp still have in them rings on. All takes are cut
    at the same moment, so that a stutter stays sharp. */
void Engine::setKill (KillBy who, bool down) noexcept
{
    const auto before = killed_;
    killed_ = down ? killed_ | who : killed_ & ~static_cast<unsigned> (who);
    if ((before != 0) == (killed_ != 0) || mode_ == Mode::Effect)
        return;
    for (std::size_t i = 0; i < parts_.size(); ++i)
        if (i != static_cast<std::size_t> (Part::Bass)) parts_[i].live.aim (killed_ != 0 ? 0.0f : 1.0f, killSteps_);
    if (observer_ != nullptr) observer_->killed (clock_, killed_ != 0);
}

/** One way strikes down and the other way up, once for every movement. A pad that sends all or nothing strikes down
    when it is hit and up when it is let go. */
void Engine::turnStrumWheel (float place, std::int64_t time) noexcept
{
    auto& w = strumWheel_;
    if (! w.known)
    {
        // Nobody knows where a knob stood before it moved. A pad starts from nothing.
        w.known = true;
        w.last = w.since = time;
        w.at = w.turn = place < 0.9f ? place : 0.0f;
    }
    if (place == w.at)
        return;

    const auto pause = static_cast<std::int64_t> (0.15 * sampleRate_);
    const bool up = place < w.at, rested = time - w.last > pause;
    if (up != w.up || rested)
    {
        w.up = up;
        w.turn = w.at;
        w.since = rested ? time : w.last;
        w.struck = false;
    }
    w.at = place;
    w.last = time;

    const float way = std::abs (place - w.turn);
    if (w.struck || way < 0.04f) // a knob that trembles does not strum
        return;
    w.struck = true;
    // From end to end in 3 s is as slow as it gets, and in 0.1 s as fast.
    const double perSecond = static_cast<double> (way) / std::max (0.01, static_cast<double> (time - w.since) / sampleRate_);
    const auto speed = static_cast<float> (std::clamp ((std::log10 (perSecond) + 0.5) / 1.5, 0.0, 1.0));
    hand().strum (static_cast<int> (time - clock_), up, speed, 0.6f + 0.4f * speed, hand().pickPosition(), played());
}

//============================================================================== a riff
/** Of the instrument that the keys play. */
int Engine::lowestNote() const noexcept
{
    const auto& t = playsBass_ ? bassTuning_ : tuning_;
    return t.strings > 0 ? *std::min_element (t.midi.begin(), t.midi.begin() + t.strings) : 0;
}

void Engine::riffKeyDown (int key, int id, float velocity, std::int64_t time) noexcept
{
    riffKeyUp (id, time);
    riffTo_ = std::max (riffTo_, clock_);
    if (riffKeyCount_ == static_cast<int> (riffKeys_.size()))
        riffKeyUp (riffKeys_[0].id, time);
    riffKeys_[static_cast<std::size_t> (riffKeyCount_++)] = { key, id, velocity };
    riff_.keyDown (static_cast<int> (std::max (time, riffTo_) - riffTo_), riffNow_->root + key - kRiffHome, velocity);
    riffRuns_ = true;
}

void Engine::riffKeyUp (int id, std::int64_t time) noexcept
{
    for (int i = 0; i < riffKeyCount_; ++i)
    {
        const auto k = riffKeys_[static_cast<std::size_t> (i)];
        if (k.id != id)
            continue;
        std::move (riffKeys_.begin() + i + 1, riffKeys_.begin() + riffKeyCount_, riffKeys_.begin() + i);
        --riffKeyCount_;
        riff_.keyUp (static_cast<int> (std::max (time, riffTo_) - riffTo_), riffNow_->root + k.key - kRiffHome);
        return;
    }
}

/** The riff, and what waits, up to `until`. */
void Engine::playHands (std::int64_t until, const Transport& transport, std::int64_t blockStart) noexcept
{
    riffTo_ = std::max (riffTo_, clock_);
    while (riffTo_ < until)
    {
        const auto to = waitingCount_ > 0 ? std::clamp (waiting_[0].time, riffTo_, until) : until;
        if (to > riffTo_)
        {
            riffGuitars_.offset = riffBass_.offset = static_cast<int> (riffTo_ - clock_);
            const double beat = transport.beat + (transport.playing ? static_cast<double> (riffTo_ - blockStart) * transport.bpm / (60.0 * sampleRate_) : 0.0);
            riff_.process (static_cast<int> (to - riffTo_), transport.bpm, beat, transport.playing, hand().pickPosition(), riffGuitars_, riffBass_);
            Handover<RiffSet>::finish (std::exchange (riffBefore_, nullptr));
            riffTo_ = to;
        }
        if (riffTo_ == until)
            break; // what waits now is for the next time
        const auto a = waiting_[0];
        std::move (waiting_.begin() + 1, waiting_.begin() + waitingCount_, waiting_.begin());
        --waitingCount_;
        act (a);
    }
    riffRuns_ = riffKeyCount_ > 0 || riff_.isPlaying() || waitingCount_ > 0;
}

void Engine::RiffHand::stroke (const Stroke& s) noexcept
{
    auto mine = lessMuted (s, engine.hand().palmDepth());
    mine.sampleOffset += offset;
    if (bass)
    {
        engine.letBassGo (mine.sampleOffset); // its own line wins over the lock
        engine.bassHand_.perform (mine, engine.bass_);
    }
    else
        engine.hand_.perform (mine, engine.guitars_);
}

void Engine::RiffHand::release (const Release& r) noexcept
{
    const Release mine { r.sampleOffset + offset, r.string };
    if (bass) engine.bassHand_.perform (mine, engine.bass_);
    else      engine.hand_.perform (mine, engine.guitars_);
}

void Engine::RiffHand::bend (const Bend& b) noexcept
{
    (bass ? engine.bass_ : engine.guitars_).bend ({ b.sampleOffset + offset, b.string, b.cents });
}

void Engine::RiffHand::kill (const Kill& k) noexcept { engine.changes (Change::RiffKills, k.sampleOffset + offset, k.down ? 1.0f : 0.0f); }

//============================================================================== from the hands to the parts
/** The takes that hear a guitar's strokes, or the bass. */
template <typename Function> void Engine::everyListener (bool bass, Function&& f) noexcept
{
    if (parts_.empty())
        return;
    if (bass)
    {
        f (part (Part::Bass));
        return;
    }
    f (part (Part::GuitarLeft));
    f (part (Part::GuitarRight));
    if (four_ || joinAt_ != kNever)
    {
        f (part (Part::GuitarInnerLeft));
        f (part (Part::GuitarInnerRight));
    }
}

void Engine::push (PartState& p, const EventQueue::Event& e) noexcept
{
    if (! p.queue.push (e))
        ++dropped_;
}

void Engine::Fan::stroke (const Stroke& s) noexcept
{
    const auto time = engine.clock_ + std::max (0, s.sampleOffset);
    if (! bass && ! engine.four_ && engine.innerBoard_ != nullptr && engine.choice (ParamId::GuitarTakes) == 2)
        engine.join (time);
    engine.everyListener (bass, [&] (PartState& p)
    {
        EventQueue::Event e;
        e.time = time;
        e.stroke = p.take.stroke (e.time, s);
        p.struckAt = e.time;
        p.queue.cancelReleasesAfter (e.time, s.string);
        engine.push (p, e);
    });
    if (! bass) engine.hearGuitar (s);
}

void Engine::Fan::release (const Release& r) noexcept
{
    engine.everyListener (bass, [&] (PartState& p)
    {
        EventQueue::Event e;
        e.time = p.take.release (engine.clock_ + std::max (0, r.sampleOffset), r.string);
        e.isRelease = true;
        e.release = r;
        p.queue.cancelStrokesAfter (e.time, r.string);
        engine.push (p, e);
    });
    if (! bass && r.string == engine.lock_.string) engine.letBassGo (r.sampleOffset);
}

void Engine::Fan::bend (const Bend& b) noexcept
{
    engine.everyListener (bass, [&] (PartState& p)
    {
        EventQueue::Event e;
        e.time = p.take.release (engine.clock_ + std::max (0, b.sampleOffset), b.string); // as late as its note
        e.isBend = true;
        e.bend = b;
        engine.push (p, e);
    });
    if (! bass && b.string == engine.lock_.string)
        engine.bass_.bend ({ b.sampleOffset, static_cast<std::uint8_t> (engine.lock_.bassString), b.cents });
}

//============================================================================== lock to guitar
void Engine::hearGuitar (const Stroke& s) noexcept
{
    if (! followsGuitar())
    {
        letBassGo (s.sampleOffset);
        return;
    }
    if (! lock_.gathers)
    {
        follow (s);
        return;
    }
    // One movement of the hand, for example a strum: the lowest string, together with the first.
    const auto time = clock_ + std::max (0, s.sampleOffset);
    lock_.first = lock_.any ? std::min (lock_.first, time) : time;
    if (! lock_.any || noteOf (s) < noteOf (lock_.lowest)) lock_.lowest = s;
    lock_.any = true;
}

void Engine::followGathered() noexcept
{
    if (! lock_.any)
        return;
    lock_.any = false;
    auto s = lock_.lowest;
    s.sampleOffset = static_cast<int> (lock_.first - clock_);
    follow (s);
}

/** The bass plays this stroke of the guitars, unless a lower one was struck together with it. */
void Engine::follow (const Stroke& wanted) noexcept
{
    if (wanted.art == Articulation::Scrape)
        return;
    auto s = wanted;
    if (s.art == Articulation::NaturalHarmonic || s.art == Articulation::PinchHarmonic) s.art = Articulation::Open;

    const auto time = clock_ + std::max (0, s.sampleOffset);
    const int note = noteOf (s);
    const bool together = lock_.string >= 0 && lock_.string != s.string && time >= lock_.from
                       && time - lock_.from < static_cast<std::int64_t> (0.02 * sampleRate_); // as in Hand
    if (together)
    {
        if (note >= lock_.note)
            return;
        // Keys never come down at quite the same time. The higher note is taken back if nobody has heard it yet.
        if (lock_.heard >= time)
            part (Part::Bass).queue.cancelStrokesAfter (lock_.heard - 1, lock_.bassString);
    }
    else
        lock_.from = time;

    lock_.string = s.string;
    lock_.note = note;
    lock_.bassString = bassHand_.follow (s, note, bass_);
    lock_.heard = part (Part::Bass).struckAt;
    if (lock_.bassString < 0) lock_.string = -1;
}

void Engine::letBassGo (int offset) noexcept
{
    if (lock_.string < 0)
        return;
    lock_.string = -1;
    bassHand_.perform (Release { offset, static_cast<std::uint8_t> (lock_.bassString) }, bass_);
}

} // namespace tkt
