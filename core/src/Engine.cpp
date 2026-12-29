#include "Board.h"
#include <tkt/DenormalGuard.h>
#include <tkt/Engine.h>
#include <algorithm>
#include <cmath>
#include <numbers>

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

static std::vector<Processor*> present (std::initializer_list<Processor*> all)
{
    std::vector<Processor*> out;
    for (auto* p : all)
        if (p != nullptr) out.push_back (p);
    return out;
}

Engine::Engine (Models m) : mode_ (Mode::Instrument), models_ (std::move (m)), pedals_ (std::make_unique<PedalValues>()),
                             boards_ { std::make_unique<Board> (2, *pedals_), std::make_unique<Board> (1, *pedals_) }, parts_ (kNumParts)
{
    part (Part::GuitarLeft).strings = std::move (models_.guitarLeft);
    part (Part::GuitarRight).strings = std::move (models_.guitarRight);
    part (Part::Bass).strings = std::move (models_.bass);
    const auto& l = models_.left;
    const auto& r = models_.right;
    part (Part::GuitarLeft).chain = present ({ l.gate.get(), l.amp.get(), l.cabinet.get() });
    part (Part::GuitarRight).chain = present ({ r.gate.get(), r.amp.get(), r.cabinet.get() });
    part (Part::Bass).chain = present ({ models_.bassRig.get() });

    for (const auto& info : paramTable())
        params_[static_cast<std::size_t> (info.param)] = info.def;
    setTuning (Tuning::guitarStandard());
    setBassTuning (Tuning::bassStandard());
}

Engine::Engine (GuitarChain chain) : mode_ (Mode::Effect), pedals_ (std::make_unique<PedalValues>()),
                                     boards_ { std::make_unique<Board> (1, *pedals_), std::make_unique<Board> (1, *pedals_) }
{
    models_.left = std::move (chain);
    for (const auto& info : paramTable())
        params_[static_cast<std::size_t> (info.param)] = info.def;
}

Engine::~Engine() = default;

std::vector<Processor*> Engine::processors() const
{
    const auto& m = models_;
    return present ({ m.left.gate.get(), m.left.amp.get(), m.left.cabinet.get(),
                      m.right.gate.get(), m.right.amp.get(), m.right.cabinet.get(), m.bassRig.get(), m.master.get() });
}

void Engine::prepare (double sampleRate, int maxBlock)
{
    sampleRate_ = sampleRate;
    maxBlock_ = std::max (1, maxBlock);
    rampSteps_ = std::max (1, static_cast<int> (0.02 * sampleRate));
    const auto size = static_cast<std::size_t> (maxBlock_);
    for (auto* v : { &clean_, &rigL_, &rigR_, &rigClean_ }) v->assign (size, 0.0f);

    hand_.prepare (sampleRate);
    bassHand_.prepare (sampleRate);
    for (auto* p : processors())
        p->prepare (sampleRate, maxBlock_);

    const auto latencyOf = [] (const std::vector<Processor*>& chain)
    {
        int sum = 0;
        for (const auto* p : chain) sum += p->latencySamples();
        return sum;
    };

    if (mode_ == Mode::Effect)
    {
        const auto& c = models_.left;
        partLatency_ = latency_ = latencyOf (present ({ c.gate.get(), c.amp.get(), c.cabinet.get() }));
    }
    else
    {
        partLatency_ = 0;
        for (const auto& p : parts_)
            partLatency_ = std::max (partLatency_, latencyOf (p.chain));
        latency_ = partLatency_ + (models_.master != nullptr ? models_.master->latencySamples() : 0);

        for (auto& p : parts_)
        {
            p.strings->prepare (sampleRate, maxBlock_);
            p.take.prepare (sampleRate);
            p.clean.assign (size, 0.0f);
            p.l.assign (size, 0.0f);
            p.r.assign (size, 0.0f);
            p.delay.assign (static_cast<std::size_t> (partLatency_ - latencyOf (p.chain)), 0.0f);
        }
    }

    for (auto& b : boards_) b->prepare (sampleRate, maxBlock_);
    for (const auto& info : paramTable())
        applyParam (info.param);
    reset (1);
}

void Engine::setBoard (BoardKind kind, const BoardOrder& order) { boardOf (kind).setOrder (order); }
BoardOrder Engine::board (BoardKind kind) const { return boardOf (kind).order(); }
void Engine::collect() { for (auto& b : boards_) b->collect(); }
bool Engine::isChanging() const noexcept { return boards_[0]->isChanging() || boards_[1]->isChanging(); }
void Engine::setPedalFactory (PedalFactory f) { for (auto& b : boards_) b->setFactory (f); }

void Engine::reset (std::uint64_t seed) noexcept
{
    clock_ = 0;
    dropped_ = 0;
    hand_.reset();
    bassHand_.reset();

    std::uint64_t index = 0;
    for (auto& p : parts_)
    {
        p.queue.clear();
        p.strings->reset (derive (seed, index++));
        p.take.reset (derive (seed, index++));
        std::fill (p.delay.begin(), p.delay.end(), 0.0f);
        p.delayAt = 0;
        for (auto* ramp : { &p.left, &p.right, &p.panLeft, &p.panRight }) ramp->snap();
    }
    for (auto& ramp : rigLevel_) ramp.snap();
    for (auto& b : boards_) b->reset();

    const auto& m = models_;
    for (auto* p : { m.left.gate.get(), m.left.amp.get(), m.left.cabinet.get(), m.right.gate.get(), m.right.amp.get(),
                     m.right.cabinet.get(), m.bassRig.get(), m.master.get() })
        if (p != nullptr) p->reset();
    inputGain_.snap();
    outputGain_.snap();
}

void Engine::setTuning (const Tuning& t) noexcept
{
    hand_.setTuning (t);
    if (mode_ == Mode::Instrument)
    {
        part (Part::GuitarLeft).strings->setTuning (t);
        part (Part::GuitarRight).strings->setTuning (t);
    }
}

void Engine::setBassTuning (const Tuning& t) noexcept
{
    bassHand_.setTuning (t);
    if (mode_ == Mode::Instrument)
        part (Part::Bass).strings->setTuning (t);
}

//==============================================================================
void Engine::setParam (ParamId p, float value) noexcept
{
    const auto& info = paramInfo (p);
    value = std::clamp (value, info.min, info.max);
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
        return;
    }
    const float normalised = std::clamp (value / p.max(), 0.0f, 1.0f);
    if (pedals_->get (pedal, p.knob) == normalised) return;
    pedals_->at (pedal, p.knob).store (normalised, std::memory_order_relaxed);
    for (auto& b : boards_) b->valueChanged (pedal, p.knob, normalised);
}

void Engine::applyParam (ParamId p) noexcept
{
    const float value = params_[static_cast<std::size_t> (p)];
    const auto set = [value] (const std::unique_ptr<Processor>& model, int index)
    {
        if (model != nullptr) model->setParam (index, value);
    };
    const auto& m = models_;
    const auto gate = [&] (int i) { set (m.left.gate, i); set (m.right.gate, i); };
    const auto amp = [&] (int i) { set (m.left.amp, i); set (m.right.amp, i); };
    const auto cabinet = [&] (int i) { set (m.left.cabinet, i); set (m.right.cabinet, i); };

    // The numbers are the ones listed in Models.h.
    switch (p)
    {
        case ParamId::OutputGain:    outputGain_.aim (fromDb (value), rampSteps_); break;
        case ParamId::InputGain:     inputGain_.aim (fromDb (value), rampSteps_); break;
        case ParamId::PalmDepth:     hand_.setPalmDepth (value); break;
        case ParamId::PickPosition:  hand_.setPickPosition (value); break;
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
        case ParamId::BassDrive:     set (m.bassRig, 0); break;
        case ParamId::BassLow:       set (m.bassRig, 1); break;
        case ParamId::BassHigh:      set (m.bassRig, 2); break;
        case ParamId::BassTone:      set (m.bassRig, 3); break;
        case ParamId::MasterAmount:  set (m.master, 0); break;
        case ParamId::GuitarLevel:
        case ParamId::GuitarWidth:
        case ParamId::BassLevel:     applyLevels(); break;
        case ParamId::Count:         break;
    }
}

void Engine::applyLevels() noexcept
{
    if (mode_ == Mode::Effect)
        return;
    // Equal power: a part in the middle is 3 dB down on each side.
    const auto aim = [this] (Part p, float db, float pan) // pan is -1 left to 1 right
    {
        const float angle = (pan + 1.0f) * std::numbers::pi_v<float> / 4.0f;
        const float level = fromDb (db);
        part (p).left.aim (pan >= 1.0f ? 0.0f : level * std::cos (angle), rampSteps_);
        part (p).right.aim (pan <= -1.0f ? 0.0f : level * std::sin (angle), rampSteps_);
        part (p).panLeft.aim (pan >= 1.0f ? 0.0f : std::cos (angle), rampSteps_);
        part (p).panRight.aim (pan <= -1.0f ? 0.0f : std::sin (angle), rampSteps_);
        rigLevel_[p == Part::Bass ? 1 : 0].aim (level, rampSteps_);
    };
    const auto value = [this] (ParamId p) { return params_[static_cast<std::size_t> (p)]; };
    aim (Part::GuitarLeft, value (ParamId::GuitarLevel), -value (ParamId::GuitarWidth));
    aim (Part::GuitarRight, value (ParamId::GuitarLevel), value (ParamId::GuitarWidth));
    aim (Part::Bass, value (ParamId::BassLevel), 0.0f);
}

//==============================================================================
void Engine::noteOn (int offset, int note, float velocity, const NoteTouch& touch) noexcept { hand_.noteOn (offset, note, velocity, guitars_, touch); }
void Engine::noteOff (int offset, int id) noexcept { hand_.noteOff (offset, id, guitars_); }
void Engine::bend (int offset, int id, float cents) noexcept { hand_.bend (offset, id, cents, guitars_); }
void Engine::sustain (int offset, bool down) noexcept { hand_.sustain (offset, down, guitars_); }
void Engine::perform (const Stroke& s) noexcept { hand_.perform (s, guitars_); }
void Engine::perform (const Release& r) noexcept { hand_.perform (r, guitars_); }
void Engine::performBass (const Stroke& s) noexcept { bassHand_.perform (s, bass_); }
void Engine::performBass (const Release& r) noexcept { bassHand_.perform (r, bass_); }

void Engine::allNotesOff (int offset) noexcept
{
    hand_.allNotesOff (offset, guitars_);
    bassHand_.allNotesOff (offset, bass_);
}

void Engine::strum (int offset, bool up, float speed, float velocity) noexcept
{
    hand_.strum (offset, up, speed, velocity, params_[static_cast<std::size_t> (ParamId::PickPosition)], guitars_);
}

void Engine::Fan::stroke (const Stroke& s) noexcept
{
    for (int i = first; i < last && i < static_cast<int> (engine.parts_.size()); ++i)
    {
        auto& p = engine.parts_[static_cast<std::size_t> (i)];
        EventQueue::Event e;
        e.time = engine.clock_ + std::max (0, s.sampleOffset);
        e.stroke = p.take.stroke (e.time, s);
        p.queue.cancelReleasesAfter (e.time, s.string);
        if (! p.queue.push (e))
            ++engine.dropped_;
    }
}

void Engine::Fan::release (const Release& r) noexcept
{
    for (int i = first; i < last && i < static_cast<int> (engine.parts_.size()); ++i)
    {
        auto& p = engine.parts_[static_cast<std::size_t> (i)];
        EventQueue::Event e;
        e.time = p.take.release (engine.clock_ + std::max (0, r.sampleOffset), r.string);
        e.isRelease = true;
        e.release = r;
        p.queue.cancelStrokesAfter (e.time, r.string);
        if (! p.queue.push (e))
            ++engine.dropped_;
    }
}

void Engine::Fan::bend (const Bend& b) noexcept
{
    for (int i = first; i < last && i < static_cast<int> (engine.parts_.size()); ++i)
    {
        auto& p = engine.parts_[static_cast<std::size_t> (i)];
        EventQueue::Event e;
        e.time = p.take.release (engine.clock_ + std::max (0, b.sampleOffset), b.string); // as late as its note
        e.isBend = true;
        e.bend = b;
        if (! p.queue.push (e))
            ++engine.dropped_;
    }
}

//==============================================================================
/** `offset` is where this run begins in the buffers that partSignal() shows. */
void Engine::renderStrings (std::size_t index, int offset, int n) noexcept
{
    auto& p = parts_[index];
    int done = 0;
    while (done < n)
    {
        while (! p.queue.empty() && p.queue.front().time <= clock_ + done)
        {
            auto e = p.queue.front();
            p.queue.popFront();
            e.stroke.sampleOffset = 0;
            e.release.sampleOffset = 0;
            if (e.isRelease)
            {
                p.strings->release (e.release);
                if (observer_ != nullptr) observer_->released (static_cast<Part> (index), clock_ + done, e.release);
            }
            else if (e.isBend)
                p.strings->bend (e.bend.string, e.bend.cents);
            else
            {
                p.strings->stroke (e.stroke);
                if (observer_ != nullptr) observer_->played (static_cast<Part> (index), clock_ + done, e.stroke);
            }
        }

        int run = n - done;
        if (! p.queue.empty())
            run = static_cast<int> (std::min<std::int64_t> (run, p.queue.front().time - clock_ - done));

        p.strings->process (p.clean.data() + offset + done, run);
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

    for (int done = 0, inPart = 0; done < n;)
    {
        if (inPart == maxBlock_) inPart = 0;
        int run = std::min (n - done, maxBlock_ - inPart);
        for (const auto& b : boards_) run = b->longestRun (run);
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
}

/** The parts that share a board, added to l and r. */
void Engine::processRig (BoardKind kind, std::size_t first, std::size_t last, float* l, float* r, int offset, int n, const Context& context) noexcept
{
    auto& board = boardOf (kind);
    board.begin();
    const bool after = board.hasAfter();
    auto own = context;
    float *rigL = rigL_.data(), *rigR = rigR_.data(), *rigClean = rigClean_.data();
    if (after)
        for (auto* v : { rigL, rigR, rigClean }) std::fill_n (v, n, 0.0f);

    for (auto index = first; index < last; ++index)
    {
        auto& p = parts_[index];
        renderStrings (index, offset, n);
        float *partL = p.l.data() + offset, *partR = p.r.data() + offset;
        const float* clean = p.clean.data() + offset;
        std::copy_n (clean, n, partL);
        std::copy_n (clean, n, partR);

        own.clean = clean;
        board.before (static_cast<int> (index - first), partL, partR, n, own);
        for (auto* model : p.chain)
            model->process (partL, partR, n, own);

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
                rigClean[i] += clean[i];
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
        const float share = 1.0f / static_cast<float> (last - first);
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
}

void Engine::processInstrument (float* l, float* r, int offset, int n, Context context) noexcept
{
    std::fill_n (l, n, 0.0f);
    std::fill_n (r, n, 0.0f);
    std::fill_n (clean_.data(), n, 0.0f);

    processRig (BoardKind::Guitar, 0, 2, l, r, offset, n, context);
    processRig (BoardKind::Bass, 2, 3, l, r, offset, n, context);

    if (models_.master != nullptr)
        models_.master->process (l, r, n, context);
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
    board.begin();
    board.before (0, l, r, n, context);
    const auto& c = models_.left;
    for (auto* p : { c.gate.get(), c.amp.get(), c.cabinet.get() })
        if (p != nullptr) p->process (l, r, n, context);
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
