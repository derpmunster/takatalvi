#include <tkt/DenormalGuard.h>
#include <tkt/Engine.h>
#include <algorithm>
#include <cmath>

namespace tkt {

static float fromDb (float db) noexcept { return std::pow (10.0f, db / 20.0f); }

Engine::Engine (std::unique_ptr<StringInstrument> strings, std::vector<std::unique_ptr<Processor>> chain)
    : strings_ (std::move (strings)), chain_ (std::move (chain))
{
    for (const auto& info : paramTable())
        params_[static_cast<std::size_t> (info.param)] = info.def;
}

Engine::~Engine() = default;

void Engine::prepare (double sampleRate, int maxBlock)
{
    sampleRate_ = sampleRate;
    maxBlock_ = std::max (1, maxBlock);
    rampSteps_ = std::max (1, static_cast<int> (0.02 * sampleRate));
    clean_.assign (static_cast<std::size_t> (maxBlock_), 0.0f);

    hand_.prepare (sampleRate);
    if (strings_ != nullptr)
        strings_->prepare (sampleRate, maxBlock_);

    latency_ = 0;
    for (auto& p : chain_)
    {
        p->prepare (sampleRate, maxBlock_);
        latency_ += p->latencySamples();
    }

    for (const auto& info : paramTable())
        setParam (info.param, params_[static_cast<std::size_t> (info.param)]);
    reset (1);
}

void Engine::reset (std::uint64_t seed) noexcept
{
    clock_ = 0;
    dropped_ = 0;
    queue_.clear();
    hand_.reset();
    if (strings_ != nullptr)
        strings_->reset (seed);
    for (auto& p : chain_)
        p->reset();
    inputGain_.snap (inputGain_.target);
    outputGain_.snap (outputGain_.target);
}

void Engine::setTuning (const Tuning& t) noexcept
{
    hand_.setTuning (t);
    if (strings_ != nullptr)
        strings_->setTuning (t);
}

void Engine::setParam (ParamId p, float value) noexcept
{
    const auto& info = paramInfo (p);
    value = std::clamp (value, info.min, info.max);
    params_[static_cast<std::size_t> (p)] = value;

    switch (p)
    {
        case ParamId::OutputGain:   outputGain_.aim (fromDb (value), rampSteps_); break;
        case ParamId::InputGain:    inputGain_.aim (fromDb (value), rampSteps_); break;
        case ParamId::AmpDrive:     if (! chain_.empty()) chain_.back()->setParam (0, value); break;
        case ParamId::PalmDepth:    hand_.setPalmDepth (value); break;
        case ParamId::PickPosition: hand_.setPickPosition (value); break;
        case ParamId::Count:        break;
    }
}

void Engine::noteOn (int offset, int note, float velocity) noexcept { hand_.noteOn (offset, note, velocity, *this); }
void Engine::noteOff (int offset, int note) noexcept { hand_.noteOff (offset, note, *this); }
void Engine::allNotesOff (int offset) noexcept { hand_.allNotesOff (offset, *this); }
void Engine::perform (const Stroke& s) noexcept { hand_.perform (s, *this); }
void Engine::perform (const Release& r) noexcept { hand_.perform (r, *this); }

void Engine::strum (int offset, bool up, float speed, float velocity) noexcept
{
    hand_.strum (offset, up, speed, velocity, params_[static_cast<std::size_t> (ParamId::PickPosition)], *this);
}

void Engine::stroke (const Stroke& s) noexcept
{
    if (strings_ == nullptr)
        return;
    EventQueue::Event e;
    e.time = clock_ + std::max (0, s.sampleOffset);
    e.stroke = s;
    if (! queue_.push (e))
        ++dropped_;
}

void Engine::release (const Release& r) noexcept
{
    if (strings_ == nullptr)
        return;
    EventQueue::Event e;
    e.time = clock_ + std::max (0, r.sampleOffset);
    e.isRelease = true;
    e.release = r;
    queue_.cancelStrokesAfter (e.time, r.string);
    if (! queue_.push (e))
        ++dropped_;
}

void Engine::renderStrings (int n) noexcept
{
    int done = 0;
    while (done < n)
    {
        while (! queue_.empty() && queue_.front().time <= clock_ + done)
        {
            auto e = queue_.front();
            queue_.popFront();
            e.stroke.sampleOffset = 0;
            e.release.sampleOffset = 0;
            if (e.isRelease)
                strings_->release (e.release);
            else
                strings_->stroke (e.stroke);
        }

        int run = n - done;
        if (! queue_.empty())
            run = static_cast<int> (std::min<std::int64_t> (run, queue_.front().time - clock_ - done));

        strings_->process (clean_.data() + done, run);
        done += run;
    }
}

void Engine::process (float* l, float* r, int n, const Transport& transport) noexcept
{
    const DenormalGuard guard;
    if (maxBlock_ == 0)
        return;

    auto t = transport;
    for (int done = 0; done < n;)
    {
        const int run = std::min (n - done, maxBlock_);
        processChunk (l + done, r + done, run, t);
        done += run;
        t.beat = transport.beat + (transport.playing ? done * transport.bpm / (60.0 * sampleRate_) : 0.0);
    }
}

void Engine::processChunk (float* l, float* r, int n, const Transport& t) noexcept
{
    if (strings_ != nullptr)
    {
        renderStrings (n);
        std::copy_n (clean_.data(), n, l);
        std::copy_n (clean_.data(), n, r);
    }
    else
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = inputGain_.next();
            l[i] *= g;
            r[i] *= g;
            clean_[static_cast<std::size_t> (i)] = 0.5f * (l[i] + r[i]);
        }
    }

    Context context;
    context.sampleRate = sampleRate_;
    context.bpm = t.bpm;
    context.beat = t.beat;
    context.playing = t.playing;
    context.clean = clean_.data();
    for (auto& p : chain_)
        p->process (l, r, n, context);

    for (int i = 0; i < n; ++i)
    {
        const float g = outputGain_.next();
        l[i] *= g;
        r[i] *= g;
    }

    clock_ += n;
    hand_.advance (n);
}

} // namespace tkt
