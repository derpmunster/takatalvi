#include "Board.h"
#include "KindSwitch.h"
#include <tkt/DenormalGuard.h>
#include <tkt/Engine.h>
#include <tkt/SixStrings.h>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace tkt {

static float fromDb (float db) noexcept { return std::pow (10.0f, db / 20.0f); }

/** A seed of its own for every user of the performance seed (SplitMix64). */
static std::uint64_t derive (std::uint64_t seed, std::uint64_t index) noexcept
{
    auto z = seed + (index + 1) * 0x9e3779b97f4a7c15ull;
    z = (z ^ (z >> 30u)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27u)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31u);
}

/** The guitars by take, and of a board's lanes: first the two that always play, then the inner two. */
static constexpr std::array<Part, 4> kGuitars { Part::GuitarLeft, Part::GuitarRight, Part::GuitarInnerLeft, Part::GuitarInnerRight };

Engine::Chain::Chain() : amp (std::make_unique<KindSwitch>()), cabinet (std::make_unique<KindSwitch>()) {}
Engine::Chain::Chain (GuitarChain m) : Chain() { models = std::move (m); }
Engine::Chain::~Chain() = default;
Engine::Chain::Chain (Chain&&) noexcept = default;
Engine::Chain& Engine::Chain::operator= (Chain&&) noexcept = default;

int Engine::Chain::latency() const noexcept
{
    const auto of = [] (const Kinds& kinds)
    {
        int most = 0;
        for (const auto& p : kinds.models) most = std::max (most, p->latencySamples());
        return most;
    };
    return (models.gate != nullptr ? models.gate->latencySamples() : 0) + of (models.amp) + of (models.cabinet);
}

void Engine::Chain::process (float* l, float* r, int n, const Context& context, float* spareL, float* spareR) noexcept
{
    if (models.gate != nullptr) models.gate->process (l, r, n, context);
    amp->process (l, r, n, context, spareL, spareR);
    cabinet->process (l, r, n, context, spareL, spareR);
}

Engine::Engine (Models m) : mode_ (Mode::Instrument), master_ (std::move (m.master)), pedals_ (std::make_unique<PedalValues>()),
                            boards_ { std::make_unique<Board> (2, *pedals_), std::make_unique<Board> (1, *pedals_) }, parts_ (kNumParts)
{
    const auto fill = [this] (Part p, std::unique_ptr<StringInstrument>& strings, GuitarChain&& chain)
    {
        part (p).strings = std::move (strings);
        part (p).chain = Chain (std::move (chain));
    };
    fill (Part::GuitarLeft, m.guitarLeft, std::move (m.left));
    fill (Part::GuitarRight, m.guitarRight, std::move (m.right));
    fill (Part::Bass, m.bass, { nullptr, std::move (m.bassRig), nullptr });
    if (m.guitarInnerLeft != nullptr && m.guitarInnerRight != nullptr)
    {
        fill (Part::GuitarInnerLeft, m.guitarInnerLeft, std::move (m.innerLeft));
        fill (Part::GuitarInnerRight, m.guitarInnerRight, std::move (m.innerRight));
        innerBoard_ = std::make_unique<Board> (2, *pedals_);
    }

    for (const auto& info : paramTable())
        params_[static_cast<std::size_t> (info.param)] = info.def;
    setTuning (Tuning::guitarStandard());
    setBassTuning (Tuning::bassStandard());
}

Engine::Engine (GuitarChain chain) : mode_ (Mode::Effect), pedals_ (std::make_unique<PedalValues>()),
                                     boards_ { std::make_unique<Board> (1, *pedals_), std::make_unique<Board> (1, *pedals_) }, effect_ (std::move (chain))
{
    for (const auto& info : paramTable())
        params_[static_cast<std::size_t> (info.param)] = info.def;
}

Engine::~Engine() = default;

template <typename Function> void Engine::everyGuitar (Function&& f) noexcept
{
    for (std::size_t take = 0; take < kGuitars.size() && ! parts_.empty(); ++take)
        if (auto& p = part (kGuitars[take]); p.strings != nullptr) f (p, take);
}

/** `plays` is false for the inner takes while there are two. */
template <typename Function> void Engine::everyChain (Function&& f) noexcept
{
    if (mode_ == Mode::Effect) f (effect_, std::size_t { 0 }, true);
    else everyGuitar ([&] (PartState& p, std::size_t take) { f (p.chain, take, take < 2 || four_); });
}

void Engine::prepare (double sampleRate, int maxBlock)
{
    sampleRate_ = sampleRate;
    maxBlock_ = std::max (1, maxBlock);
    rampSteps_ = std::max (1, static_cast<int> (0.02 * sampleRate));
    killSteps_ = std::max (1, static_cast<int> (0.001 * sampleRate));
    vibratoStep_ = std::max (1, static_cast<int> (std::lround (0.004 * sampleRate)));
    const auto size = static_cast<std::size_t> (maxBlock_);
    for (auto* v : { &clean_, &rigL_, &rigR_, &rigClean_, &spareL_, &spareR_ }) v->assign (size, 0.0f);

    hand_.prepare (sampleRate);
    bassHand_.prepare (sampleRate);
    riff_.prepare (sampleRate);
    chooseKinds (true); // nothing fades any more, so that a new cabinet need not wait
    takeNews();
    const auto prepareChain = [&] (Chain& c)
    {
        c.every ([&] (Processor& p) { p.prepare (sampleRate, maxBlock_); });
        for (auto* s : { c.amp.get(), c.cabinet.get() }) s->prepare (sampleRate);
        // Every cabinet is one model for good (Models.h, parameter 2), and the switch goes from one to the other.
        const auto& cabinets = c.models.cabinet.models;
        for (std::size_t i = 0; i < cabinets.size() && cabinets.size() > 1; ++i)
            cabinets[i]->setParam (2, static_cast<float> (i) / static_cast<float> (kOwnCabinet - 1));
    };
    if (own_ != nullptr)
        for (auto& p : own_->takes) p->prepare (sampleRate, maxBlock_);

    if (mode_ == Mode::Effect)
    {
        prepareChain (effect_);
        partLatency_ = latency_ = effect_.latency();
    }
    else
    {
        if (master_ != nullptr) master_->prepare (sampleRate, maxBlock_);
        partLatency_ = 0;
        for (auto& p : parts_)
        {
            prepareChain (p.chain);
            partLatency_ = std::max (partLatency_, p.chain.latency());
        }
        latency_ = partLatency_ + (master_ != nullptr ? master_->latencySamples() : 0);

        for (auto& p : parts_)
        {
            for (auto* v : { &p.clean, &p.layer, &p.l, &p.r }) v->assign (size, 0.0f);
            p.take.prepare (sampleRate);
            p.delay.assign (static_cast<std::size_t> (partLatency_ - p.chain.latency()), 0.0f);
            if (p.strings != nullptr) p.strings->prepare (sampleRate, maxBlock_);
            if (auto* machine = p.chain.models.machine.get()) machine->prepare (sampleRate, maxBlock_);
        }
    }

    for (auto& b : boards_) b->prepare (sampleRate, maxBlock_);
    if (innerBoard_ != nullptr) innerBoard_->prepare (sampleRate, maxBlock_);
    for (const auto& info : paramTable())
        applyParam (info.param);
    reset (1);
}

//============================================================================== from outside the audio thread
void Engine::setBoard (BoardKind kind, const BoardOrder& order)
{
    boardOf (kind).setOrder (order);
    if (kind == BoardKind::Guitar && innerBoard_ != nullptr)
    {
        auto before = order; // the pedals behind the amp are one set for all takes
        before.count = before.beforeAmp;
        innerBoard_->setOrder (before);
    }
}
BoardOrder Engine::board (BoardKind kind) const { return boardOf (kind).order(); }

void Engine::setPedalFactory (PedalFactory f)
{
    for (auto& b : boards_) b->setFactory (f);
    if (innerBoard_ != nullptr) innerBoard_->setFactory (f);
}

void Engine::setOwnCabinet (const Impulse& impulse)
{
    OwnCabinets set;
    const std::size_t takes = impulse.l.empty() ? 0 : mode_ == Mode::Effect ? 1 : innerBoard_ != nullptr ? 4 : 2;
    for (std::size_t i = 0; i < takes; ++i)
    {
        set.takes.push_back (makeOwnCabinet_ (impulse));
        if (maxBlock_ > 0) set.takes.back()->prepare (sampleRate_, maxBlock_);
    }
    ownCabinets_.give (std::move (set));
}

void Engine::setRiff (const Riff* guitar, const Riff* bass, const Tuning& tuning, const Tuning& ofBass)
{
    RiffSet set;
    if (guitar != nullptr)
        set = { RiffPlayer::compile (*guitar, bass, tuning, ofBass), RiffPlayer::compile (onSixStrings (*guitar), bass, Tuning::guitarSix(), ofBass), guitar->root, bass != nullptr };
    riffs_.give (std::move (set));
}

void Engine::collect()
{
    for (auto& b : boards_) b->collect();
    if (innerBoard_ != nullptr) innerBoard_->collect();
    ownCabinets_.collect();
    riffs_.collect();
}

//============================================================================== what comes from there
void Engine::takeNews() noexcept
{
    retireCabinet();
    if (ownBefore_ == nullptr)
        if (auto* set = ownCabinets_.take())
        {
            ownBefore_ = std::exchange (own_, set);
            chooseKinds (false);
            retireCabinet(); // at once if nobody listens to it
        }

    if (riffBefore_ == nullptr)
        if (auto* set = riffs_.take())
        {
            riffBefore_ = std::exchange (riffNow_, set);
            riff_.use (programOf (*set));
            if (set->program == nullptr)
            {
                riff_.allKeysUp (0);
                riffKeyCount_ = 0;
            }
            else if (riffBefore_ != nullptr && riffBefore_->root != set->root)
                for (int i = 0; i < riffKeyCount_; ++i) // the same keys are other notes now
                {
                    const auto& k = riffKeys_[static_cast<std::size_t> (i)];
                    riff_.keyUp (0, riffBefore_->root + k.key - kRiffHome);
                    riff_.keyDown (0, set->root + k.key - kRiffHome, k.velocity);
                }
            riffRuns_ = true; // until it has let go of what sounded
        }
}

/** Marks the user's cabinet before this one as done when no take fades from it any more. */
void Engine::retireCabinet() noexcept
{
    if (ownBefore_ == nullptr)
        return;
    bool used = false;
    everyChain ([&] (Chain& c, std::size_t, bool)
    {
        for (const auto& p : ownBefore_->takes) used = used || c.cabinet->uses (p.get());
    });
    if (! used)
        Handover<OwnCabinets>::finish (std::exchange (ownBefore_, nullptr));
}

void Engine::chooseKinds (bool atOnce) noexcept
{
    everyChain ([&] (Chain& c, std::size_t take, bool plays)
    {
        const int cabinet = choice (ParamId::CabModel);
        const bool own = cabinet == kOwnCabinet && own_ != nullptr && take < own_->takes.size();
        c.amp->choose (c.models.amp.at (choice (ParamId::AmpModel)));
        c.cabinet->choose (own ? own_->takes[take].get() : c.models.cabinet.at (cabinet));
        if (atOnce || ! plays)
            for (auto* s : { c.amp.get(), c.cabinet.get() }) s->snap();
    });
    if (mode_ == Mode::Effect)
        return;
    auto& rig = part (Part::Bass).chain;
    rig.amp->choose (rig.models.amp.at (choice (ParamId::BassAmp)));
    if (atOnce) rig.amp->snap();
}

bool Engine::isChanging() const noexcept
{
    const auto fades = [] (const Chain& c) { return c.amp->isChanging() || c.cabinet->isChanging(); };
    bool any = boards_[0]->isChanging() || boards_[1]->isChanging() || (four_ && innerBoard_->isChanging()) || fades (effect_);
    for (std::size_t i = 0; i < parts_.size(); ++i)
        any = any || ((i < 3 || four_) && fades (parts_[i].chain));
    return any;
}

void Engine::reset (std::uint64_t seed) noexcept
{
    seed_ = seed;
    clock_ = 0;
    dropped_ = joins_ = 0;
    changeCount_ = waitingCount_ = riffKeyCount_ = 0;
    pressure_ = 0;
    killed_ &= KilledByKnob;
    killId_ = -1;
    lock_ = {};
    strumWheel_ = {};
    hand_.reset();
    bassHand_.reset();
    hand().setPickPosition (value (ParamId::PickPosition));

    takeNews();
    riff_.reset();
    if (riffNow_ != nullptr) riff_.use (programOf (*riffNow_));
    riffRuns_ = riffNow_ != nullptr; // for one block, in which it lets go of the riff before
    riffTo_ = 0;

    joinAt_ = leaveAt_ = kNever;
    four_ = innerBoard_ != nullptr && choice (ParamId::GuitarTakes) == 2;
    applyLevels();

    std::uint64_t index = 0;
    for (auto& p : parts_)
    {
        const auto ofStrings = derive (seed, index++), ofTake = derive (seed, index++);
        p.take.reset (ofTake);
        p.queue.clear();
        if (p.strings != nullptr) silence (p, ofStrings);
        p.live = {};
        for (auto* ramp : { &p.left, &p.right, &p.panLeft, &p.panRight }) ramp->snap();
    }
    everyGuitar ([this] (PartState& p, std::size_t) { p.live.aim (killed_ != 0 ? 0.0f : 1.0f, 1); p.live.snap(); });
    for (auto& ramp : rigLevel_) ramp.snap();
    for (auto& b : boards_) b->reset();
    if (innerBoard_ != nullptr) innerBoard_->reset();

    chooseKinds (true);
    everyChain ([] (Chain& c, std::size_t, bool) { c.amp->reset(); c.cabinet->reset(); if (c.models.gate != nullptr) c.models.gate->reset(); });
    if (mode_ == Mode::Instrument) part (Part::Bass).chain.amp->reset();
    retireCabinet();
    if (master_ != nullptr) master_->reset();
    inputGain_.snap();
    outputGain_.snap();
    if (observer_ != nullptr)
    {
        observer_->silenced();
        observer_->killed (0, killed_ != 0);
    }
}

/** Nothing rings. What waits to be played stays. */
void Engine::silence (PartState& p, std::uint64_t seed) noexcept
{
    p.strings->reset (seed);
    if (auto* machine = p.chain.models.machine.get()) machine->reset (derive (seed, 1));
    std::fill (p.delay.begin(), p.delay.end(), 0.0f);
    p.delayAt = 0;
    p.vibrato = {};
    p.rings = {};
    p.volume = {};
}

void Engine::setTuning (const Tuning& t) noexcept
{
    nineTuning_ = t;
    tuneGuitars();
}

void Engine::tuneGuitars() noexcept
{
    const auto t = tuning_ = sixStrings_ ? Tuning::guitarSix() : nineTuning_;
    hand_.setTuning (t);
    everyGuitar ([&] (PartState& p, std::size_t)
    {
        p.strings->setTuning (t);
        if (auto* machine = p.chain.models.machine.get()) machine->setTuning (t);
    });
}

/** The guitar and its pickup. What the hand holds on the one guitar cannot be held on the other, so it is let go. */
void Engine::chooseGuitar() noexcept
{
    const auto model = choice (ParamId::GuitarModel) == 1 ? GuitarModel::SixString : GuitarModel::NineString;
    const bool six = model == GuitarModel::SixString;
    if (six != sixStrings_)
    {
        letBassGo (0);
        for (int s = 0; s < tuning_.strings; ++s)
            if (hand_.fretOn (s) >= 0) hand_.perform (Release { 0, static_cast<std::uint8_t> (s) }, guitars_);
        sixStrings_ = six;
        tuneGuitars();
        if (riffNow_ != nullptr)
        {
            riff_.use (programOf (*riffNow_)); // a key that is held plays it from the start on the other guitar
            riffRuns_ = true;
        }
    }
    everyGuitar ([&] (PartState& g, std::size_t) { g.strings->setKind (guitarKind (model, choice (ParamId::GuitarPickup))); });
}

void Engine::setBassTuning (const Tuning& t) noexcept
{
    bassTuning_ = t;
    bassHand_.setTuning (t);
    if (mode_ == Mode::Instrument)
        part (Part::Bass).strings->setTuning (t);
}

//==============================================================================
void Engine::setParam (ParamId p, float value) noexcept
{
    value = settled (paramInfo (p), value);
    auto& stored = params_[static_cast<std::size_t> (p)];
    if (stored == value)
        return;
    stored = value;
    if (maxBlock_ > 0) // before prepare() the models are not ready to listen; prepare() passes it on
        applyParam (p);
}

void Engine::setPedalParam (int index, float value) noexcept
{
    const auto& p = pedalParams()[static_cast<std::size_t> (index)];
    const int pedal = p.pedal.index();
    if (p.kind == PedalParam::Kind::On)
    {
        const bool on = value >= 0.5f;
        if (pedals_->isOn (pedal) == on) return;
        pedals_->on (pedal).store (on, std::memory_order_relaxed);
        for (auto& b : boards_) b->switched (pedal, on);
        if (innerBoard_ != nullptr) innerBoard_->switched (pedal, on);
        return;
    }
    const float normalised = std::clamp (value / p.max(), 0.0f, 1.0f);
    if (pedals_->get (pedal, p.knob) == normalised) return;
    pedals_->at (pedal, p.knob).store (normalised, std::memory_order_relaxed);
    for (auto& b : boards_) b->valueChanged (pedal, p.knob, normalised);
    if (innerBoard_ != nullptr) innerBoard_->valueChanged (pedal, p.knob, normalised);
}

void Engine::applyParam (ParamId p) noexcept
{
    const float value = params_[static_cast<std::size_t> (p)];
    // Also to the models that do not run: they start with what the knobs say.
    const auto set = [value] (const Kinds& kinds, int index) { for (const auto& model : kinds.models) model->setParam (index, value); };
    const auto gate = [&] (int i) { everyChain ([&] (Chain& c, std::size_t, bool) { if (c.models.gate != nullptr) c.models.gate->setParam (i, value); }); };
    const auto amp = [&] (int i) { everyChain ([&] (Chain& c, std::size_t, bool) { set (c.models.amp, i); }); };
    const auto cabinet = [&] (int i) { everyChain ([&] (Chain& c, std::size_t, bool) { set (c.models.cabinet, i); }); };
    const auto rig = [&] (int i) { if (mode_ == Mode::Instrument) set (part (Part::Bass).chain.models.amp, i); };
    const auto machine = [&] (int i, float v)
    {
        everyGuitar ([&] (PartState& g, std::size_t) { if (auto* m = g.chain.models.machine.get()) m->setParam (i, v); });
    };

    // The numbers are the ones listed in Models.h.
    switch (p)
    {
        case ParamId::OutputGain:    outputGain_.aim (fromDb (value), rampSteps_); break;
        case ParamId::InputGain:     inputGain_.aim (fromDb (value), rampSteps_); break;
        case ParamId::PalmDepth:     hand().setPalmDepth (value); break;
        case ParamId::PickPosition:  hand().setPickPosition (value); break;
        case ParamId::GateThreshold: gate (0); break;
        case ParamId::GateRelease:   gate (1); break;
        case ParamId::AmpDrive:      amp (0); break;
        case ParamId::AmpLow:        amp (1); break;
        case ParamId::AmpMid:        amp (2); break;
        case ParamId::AmpHigh:       amp (3); break;
        case ParamId::AmpTight:      amp (4); break;
        case ParamId::AmpLevel:      amp (5); break;
        case ParamId::CabPosition:   cabinet (0); break;
        case ParamId::CabDistance:   cabinet (1); break;
        case ParamId::BassDrive:     rig (0); break;
        case ParamId::BassLow:       rig (1); break;
        case ParamId::BassHigh:      rig (2); break;
        case ParamId::BassTone:      rig (3); break;
        case ParamId::MasterAmount:  if (master_ != nullptr) master_->setParam (0, value); break;
        case ParamId::GuitarLevel:
        case ParamId::GuitarWidth:
        case ParamId::BassLevel:     applyLevels(); break;
        case ParamId::GuitarPickup:
        case ParamId::GuitarModel:   if (mode_ == Mode::Instrument) chooseGuitar(); break;
        case ParamId::BassHand:      if (mode_ == Mode::Instrument) part (Part::Bass).strings->setKind (choice (p)); break;
        case ParamId::AmpModel:
        case ParamId::CabModel:
        case ParamId::BassAmp:       chooseKinds (false); break;
        case ParamId::GuitarTakes:   setTakes (choice (p) == 2); break;
        case ParamId::GuitarKill:    setKill (KilledByKnob, choice (p) == 1); break;
        case ParamId::GuitarTouch:   everyGuitar ([&] (PartState& g, std::size_t) { g.strings->setTouch (value); }); break;
        case ParamId::StrumMode:     hand().setStrumMode (choice (p) == 1); break;
        case ParamId::KeysPlay:      takeUp (choice (p) == 1); break;
        case ParamId::BassLock:      if (choice (p) == 0) letBassGo (0); break;
        case ParamId::MachineLevel:  machine (0, value); break;
        case ParamId::MachineSine:   machine (1, value); break;
        case ParamId::MachineSaw:    machine (2, value); break;
        case ParamId::MachineNoise:  machine (3, value); break;
        case ParamId::MachineOctave: machine (4, value / 2.0f); break;
        case ParamId::MachineDecay:  machine (5, value); break;
        case ParamId::MachineTone:   machine (6, value); break;
        case ParamId::Macro1: case ParamId::Macro2: case ParamId::Macro3: case ParamId::Macro4: // whoever stands before
        case ParamId::Macro5: case ParamId::Macro6: case ParamId::Macro7: case ParamId::Macro8: // the engine adds them up
        case ParamId::Count:         break;
    }
}

void Engine::applyLevels() noexcept
{
    if (mode_ == Mode::Effect)
        return;
    // Equal power: a part in the middle is 3 dB down on each side. `share` is what one of several takes gets.
    const auto aim = [this] (Part p, float db, float pan, float share) // pan is -1 left to 1 right
    {
        const float angle = (pan + 1.0f) * std::numbers::pi_v<float> / 4.0f;
        const float level = fromDb (db);
        part (p).left.aim (pan >= 1.0f ? 0.0f : share * level * std::cos (angle), rampSteps_);
        part (p).right.aim (pan <= -1.0f ? 0.0f : share * level * std::sin (angle), rampSteps_);
        part (p).panLeft.aim (pan >= 1.0f ? 0.0f : share * std::cos (angle), rampSteps_);
        part (p).panRight.aim (pan <= -1.0f ? 0.0f : share * std::sin (angle), rampSteps_);
        if (p == Part::GuitarLeft || p == Part::Bass) rigLevel_[p == Part::Bass ? 1 : 0].aim (level, rampSteps_);
    };
    // Four performances together are as loud as two when each is 3 dB softer.
    const bool four = four_ && leaveAt_ == kNever;
    const float share = four ? 1.0f / std::numbers::sqrt2_v<float> : 1.0f, inner = four ? share : 0.0f;
    const float level = value (ParamId::GuitarLevel), width = value (ParamId::GuitarWidth);
    if (choice (ParamId::GuitarTakes) == 0) // one player in the middle, as loud as two. The second plays on unheard, ready to come back
    {
        aim (Part::GuitarLeft, level, 0.0f, std::numbers::sqrt2_v<float>);
        aim (Part::GuitarRight, level, width, 0.0f);
    }
    else
    {
        aim (Part::GuitarLeft, level, -width, share);
        aim (Part::GuitarRight, level, width, share);
    }
    aim (Part::GuitarInnerLeft, level, -kInnerWidth * width, inner);
    aim (Part::GuitarInnerRight, level, kInnerWidth * width, inner);
    aim (Part::Bass, value (ParamId::BassLevel), 0.0f, 1.0f);
}

//============================================================================== takes
void Engine::setTakes (bool four) noexcept
{
    if (innerBoard_ == nullptr)
        return applyLevels();
    if (four)
    {
        if (leaveAt_ == kNever)
            return applyLevels(); // they play, or they join with the next stroke
        leaveAt_ = kNever;
    }
    else
    {
        joinAt_ = kNever;
        if (! four_)
            for (const auto p : { Part::GuitarInnerLeft, Part::GuitarInnerRight }) part (p).queue.clear();
        else if (leaveAt_ == kNever)
            leaveAt_ = clock_ + rampSteps_;
    }
    applyLevels();
}

/** Two more players come in with the stroke at `time`. They have heard none of what was played without them. */
void Engine::join (std::int64_t time) noexcept
{
    if (joinAt_ == kNever)
    {
        ++joins_;
        for (std::size_t take = 2; take < kGuitars.size(); ++take)
            part (kGuitars[take]).take.reset (seedOfJoin (take));
    }
    joinAt_ = std::min (joinAt_, time);
}

/** They play from here on. What the others let ring stays theirs. */
void Engine::startInner() noexcept
{
    joinAt_ = kNever;
    four_ = true;
    for (std::size_t take = 2; take < kGuitars.size(); ++take)
    {
        auto& p = part (kGuitars[take]);
        silence (p, derive (seedOfJoin (take), 0));
        p.volume = part (Part::GuitarLeft).volume;
        p.live = part (Part::GuitarLeft).live;
        p.chain.amp->reset();
        p.chain.cabinet->reset();
        if (p.chain.models.gate != nullptr) p.chain.models.gate->reset();
        for (auto* ramp : { &p.left, &p.right, &p.panLeft, &p.panRight }) { ramp->aim (0.0f, 1); ramp->snap(); }
    }
    innerBoard_->reset();
    applyLevels();
}

std::uint64_t Engine::seedOfJoin (std::size_t take) const noexcept { return derive (seed_, 1000 + 2 * static_cast<std::uint64_t> (joins_) + take); }

/** What has come to its sample. */
void Engine::applyDue() noexcept
{
    while (changeCount_ > 0 && changes_[0].time <= clock_)
        nextChange();
    if (joinAt_ <= clock_)
        startInner();
    if (leaveAt_ <= clock_)
    {
        leaveAt_ = kNever;
        four_ = false;
        for (const auto which : { Part::GuitarInnerLeft, Part::GuitarInnerRight })
        {
            auto& p = part (which);
            p.queue.clear();
            for (std::size_t s = 0; s < p.rings.size(); ++s)
                if (std::exchange (p.rings[s], false) && observer_ != nullptr)
                    observer_->released (which, clock_, { 0, static_cast<std::uint8_t> (s) });
        }
    }
}

std::int64_t Engine::nextDue() const noexcept
{
    return std::min ({ joinAt_, leaveAt_, changeCount_ > 0 ? changes_[0].time : kNever });
}

//============================================================================== sound
/** One step of the vibrato: a finger that pushes the string up and lets it come back. */
void Engine::shake (PartState& p, float pressure, double hertz) noexcept
{
    auto& v = p.vibrato;
    v.on = true;
    v.depth += 0.12f * (50.0f * pressure - v.depth); // 30 ms, so that the finger does not jump
    if (pressure <= 0 && v.depth < 0.1f)
        v = {};
    else
    {
        v.turn += hertz * vibratoStep_ / sampleRate_;
        v.turn -= std::floor (v.turn);
        v.cents = v.depth * (0.5f - 0.5f * static_cast<float> (std::cos (2.0 * std::numbers::pi * v.turn)));
    }
    for (std::size_t s = 0; s < p.rings.size(); ++s)
        if (p.rings[s]) bendString (p, static_cast<int> (s));
}

void Engine::bendString (PartState& p, int string) noexcept
{
    const float cents = p.bent[static_cast<std::size_t> (string)] + p.vibrato.cents;
    p.strings->bend (string, cents);
    if (auto* machine = p.chain.models.machine.get()) machine->bend (string, cents);
}

/** `offset` is where this run begins in the buffers that partSignal() shows. */
void Engine::renderStrings (std::size_t index, int offset, int n) noexcept
{
    static constexpr std::array<double, kNumParts> vibratoHz { 5.4, 5.7, 5.2, 5.5, 5.3 }; // no two hands shake alike
    auto& p = parts_[index];
    auto* machine = p.chain.models.machine.get();
    const bool isBass = index == static_cast<std::size_t> (Part::Bass);
    const float pressure = isBass == playsBass_ || (isBass && isLocked()) ? pressure_ : 0.0f;
    const bool shakes = pressure > 0 || p.vibrato.on;
    int done = 0;
    while (done < n)
    {
        const auto now = clock_ + done;
        while (! p.queue.empty() && p.queue.front().time <= now)
        {
            auto e = p.queue.front();
            p.queue.popFront();
            e.stroke.sampleOffset = 0;
            e.release.sampleOffset = 0;
            if (e.isRelease)
            {
                p.rings[e.release.string] = false;
                p.strings->release (e.release);
                if (machine != nullptr) machine->release (e.release);
                if (observer_ != nullptr) observer_->released (static_cast<Part> (index), now, e.release);
            }
            else if (e.isBend)
            {
                p.bent[e.bend.string] = e.bend.cents;
                bendString (p, e.bend.string);
                if (observer_ != nullptr) observer_->bent (static_cast<Part> (index), now, e.bend);
            }
            else
            {
                p.rings[e.stroke.string] = true;
                p.bent[e.stroke.string] = e.stroke.bendCents;
                p.strings->stroke (e.stroke);
                if (machine != nullptr) machine->stroke (e.stroke);
                if (observer_ != nullptr) observer_->played (static_cast<Part> (index), now, e.stroke);
            }
        }

        int run = n - done;
        if (! p.queue.empty())
            run = static_cast<int> (std::min<std::int64_t> (run, p.queue.front().time - now));
        if (shakes)
        {
            const int since = static_cast<int> (now % vibratoStep_);
            if (since == 0) shake (p, pressure, vibratoHz[index]);
            run = std::min (run, vibratoStep_ - since);
        }

        p.strings->process (p.clean.data() + offset + done, run);
        if (machine != nullptr) machine->process (p.layer.data() + offset + done, run);
        done += run;
    }
}

void Engine::process (float* l, float* r, int n, const Transport& transport) noexcept
{
    const DenormalGuard guard;
    if (maxBlock_ == 0)
        return;

    Context context;
    context.sampleRate = sampleRate_;
    context.bpm = transport.bpm;
    context.playing = transport.playing;

    takeNews();
    const auto start = clock_;
    for (int done = 0, inPart = 0; done < n;)
    {
        if (inPart == maxBlock_) inPart = 0;
        int run = std::min (n - done, maxBlock_ - inPart);
        for (const auto& b : boards_) { b->begin(); run = b->longestRun (run); }
        if (four_) { innerBoard_->begin(); run = innerBoard_->longestRun (run); }
        if (mode_ == Mode::Instrument)
        {
            if (riffRuns_ || waitingCount_ > 0) playHands (clock_ + run, transport, start);
            applyDue();
            run = static_cast<int> (std::min<std::int64_t> (run, nextDue() - clock_));
        }
        context.beat = transport.beat + (transport.playing ? done * transport.bpm / (60.0 * sampleRate_) : 0.0);
        context.clean = clean_.data();

        if (mode_ == Mode::Instrument) processInstrument (l + done, r + done, inPart, run, context);
        else                           processEffect (l + done, r + done, run, context);

        for (int i = done; i < done + run; ++i)
        {
            const float g = outputGain_.next();
            l[i] *= g;
            r[i] *= g;
        }
        done += run;
        inPart += run;
        clock_ += run;
        hand_.advance (run);
        bassHand_.advance (run);
    }
    riffTo_ = clock_;
}

/** The parts that share a board, added to l and r. */
void Engine::processRig (BoardKind kind, float* l, float* r, int offset, int n, const Context& context) noexcept
{
    const bool isBass = kind == BoardKind::Bass;
    const std::size_t takes = isBass ? 1 : four_ ? 4 : 2;
    auto& board = boardOf (kind);
    const bool after = board.hasAfter();
    auto own = context;
    float *rigL = rigL_.data(), *rigR = rigR_.data(), *rigClean = rigClean_.data();
    if (after)
        for (auto* v : { rigL, rigR, rigClean }) std::fill_n (v, n, 0.0f);

    for (std::size_t take = 0; take < takes; ++take)
    {
        const auto which = isBass ? Part::Bass : kGuitars[take];
        auto& p = part (which);
        renderStrings (static_cast<std::size_t> (which), offset, n);
        float *partL = p.l.data() + offset, *partR = p.r.data() + offset;
        const float* clean = p.clean.data() + offset;
        std::copy_n (clean, n, partL);
        if (p.chain.models.machine != nullptr)
            for (int i = 0; i < n; ++i) partL[i] += p.layer[static_cast<std::size_t> (offset + i)];
        if (p.volume.left > 0 || p.volume.value != 1.0f)
            for (int i = 0; i < n; ++i) partL[i] *= p.volume.next();
        if (p.live.left > 0 || p.live.value != 1.0f)
            for (int i = 0; i < n; ++i) partL[i] *= p.live.next();
        std::copy_n (partL, n, partR);

        own.clean = clean;
        if (take < 2) board.before (static_cast<int> (take), partL, partR, n, own);
        else          innerBoard_->before (static_cast<int> (take) - 2, partL, partR, n, own);
        p.chain.process (partL, partR, n, own, spareL_.data(), spareR_.data());

        for (int i = 0; i < n; ++i)
        {
            float v = 0.5f * (partL[i] + partR[i]);
            if (! p.delay.empty())
            {
                std::swap (v, p.delay[p.delayAt]);
                if (++p.delayAt == p.delay.size()) p.delayAt = 0;
            }
            const float left = p.left.next(), right = p.right.next(), panLeft = p.panLeft.next(), panRight = p.panRight.next();
            partL[i] = v * left;
            partR[i] = v * right;
            if (after)
            {
                rigL[i] += v * panLeft;
                rigR[i] += v * panRight;
                if (take < 2) rigClean[i] += clean[i]; // the first two speak for all, so nothing jumps when two more come
            }
            else
            {
                l[i] += partL[i];
                r[i] += partR[i];
            }
            clean_[static_cast<std::size_t> (i)] += clean[i];
        }
    }

    // The level comes after the pedals, like a fader on a mixer: it does not change how hard they are driven,
    // and echoes go down with it.
    if (after)
    {
        const float share = isBass ? 1.0f : 0.5f;
        for (int i = 0; i < n; ++i) rigClean[i] *= share;
        own.clean = rigClean;
        board.after (rigL, rigR, n, own);
    }
    auto& level = rigLevel_[static_cast<std::size_t> (kind)];
    for (int i = 0; i < n; ++i)
    {
        const float g = level.next();
        if (! after) continue;
        l[i] += g * rigL[i];
        r[i] += g * rigR[i];
    }
    board.end (n);
    if (takes == 4) innerBoard_->end (n);
}

void Engine::processInstrument (float* l, float* r, int offset, int n, Context context) noexcept
{
    std::fill_n (l, n, 0.0f);
    std::fill_n (r, n, 0.0f);
    std::fill_n (clean_.data(), n, 0.0f);
    if (! four_)
        for (const auto which : { Part::GuitarInnerLeft, Part::GuitarInnerRight })
            for (auto* v : { &part (which).clean, &part (which).l, &part (which).r }) std::fill_n (v->data() + offset, n, 0.0f);

    processRig (BoardKind::Guitar, l, r, offset, n, context);
    processRig (BoardKind::Bass, l, r, offset, n, context);

    if (master_ != nullptr)
        master_->process (l, r, n, context);
}

void Engine::processEffect (float* l, float* r, int n, Context context) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        const float g = inputGain_.next();
        l[i] *= g;
        r[i] *= g;
        clean_[static_cast<std::size_t> (i)] = 0.5f * (l[i] + r[i]);
    }
    auto& board = boardOf (BoardKind::Guitar);
    board.before (0, l, r, n, context);
    effect_.process (l, r, n, context, spareL_.data(), spareR_.data());
    board.after (l, r, n, context);
    board.end (n);
}

Engine::PartSignal Engine::partSignal (Part which) const noexcept
{
    if (parts_.empty())
        return { clean_.data(), nullptr, nullptr };
    const auto& p = parts_[static_cast<std::size_t> (which)];
    return { p.clean.data(), p.l.data(), p.r.data() };
}

} // namespace tkt
