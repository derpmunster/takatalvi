#include <tkt/Hand.h>
#include <algorithm>
#include <cstdlib>

namespace tkt {

void Hand::prepare (double sampleRate) noexcept { sampleRate_ = sampleRate; reset(); }

void Hand::reset() noexcept
{
    strings_.fill ({});
    clock_ = lastPick_ = 0;
    havePicked_ = lastUp_ = pedal_ = false;
    switch_ = switchId_ = -1;
    bend_ = palmWheel_ = 0.0f;
    anchor_ = 0;
}

void Hand::setTuning (const Tuning& t) noexcept { tuning_ = t; }

void Hand::let (int offset, int string, PerformanceSink& sink) noexcept
{
    strings_[static_cast<std::size_t> (string)] = {};
    sink.release ({ offset, static_cast<std::uint8_t> (string) });
}

/** The cheapest place for a note: a free string first, then near where the hand already is. */
int Hand::chooseString (int note) const noexcept
{
    int best = -1, bestCost = 0;

    for (int s = 0; s < tuning_.strings; ++s)
    {
        const int fret = note - tuning_.midi[static_cast<std::size_t> (s)];
        if (fret < 0 || fret > kMaxFret)
            continue;

        int cost = fret; // low positions are where the heavy sound is
        if (fret > 0)
            cost += 2 * std::max ({ 0, anchor_ - fret, fret - (anchor_ + kMaxStretch) });

        for (int other = 0; other < tuning_.strings; ++other)
        {
            const auto& finger = strings_[static_cast<std::size_t> (other)];
            const int held = finger.fret;
            if (held < 0)
                continue;
            if (other == s && finger.pedal)
                cost += held == fret ? -50 : 30; // a note played again stays on its string
            else if (other == s)
                cost += 200; // would cut a held note off
            else if (held > 0 && fret > 0 && std::abs (held - fret) > kMaxStretch)
                cost += finger.pedal ? 10 : 100; // would have to let one go
        }

        if (best < 0 || cost < bestCost)
        {
            best = s;
            bestCost = cost;
        }
    }

    return best;
}

/** Lets go of every fretted note that cannot be held together with this one. */
void Hand::makeReach (int offset, int string, int fret, PerformanceSink& sink) noexcept
{
    if (fret <= 0)
        return;

    int low = fret;
    for (int s = 0; s < tuning_.strings; ++s)
    {
        const int held = strings_[static_cast<std::size_t> (s)].fret;
        if (s == string || held <= 0)
            continue;
        if (std::abs (held - fret) > kMaxStretch)
            let (offset, s, sink);
    }

    // Each remaining note is in reach of the new one, but two of them may still be on either side of it.
    for (int s = 0; s < tuning_.strings; ++s)
    {
        const int held = strings_[static_cast<std::size_t> (s)].fret;
        if (s != string && held > 0)
            low = std::min (low, held);
    }
    for (int s = 0; s < tuning_.strings; ++s)
        if (s != string && strings_[static_cast<std::size_t> (s)].fret > low + kMaxStretch)
            let (offset, s, sink);

    anchor_ = low;
}

void Hand::noteOn (int offset, int note, float velocity, PerformanceSink& sink, const NoteTouch& touch) noexcept
{
    const int id = touch.id >= 0 ? touch.id : note;
    if (note >= kFirstSwitch && note <= kLastSwitch)
    {
        if (note == kStrumDown || note == kStrumUp)
            strum (offset, note == kStrumUp, velocity, velocity, position_, sink);
        else if (note - kFirstSwitch <= static_cast<int> (Articulation::Scrape))
        {
            switch_ = note;
            switchId_ = id;
        }
        return;
    }

    const int string = chooseString (note);
    if (string < 0)
        return; // outside the instrument

    const int fret = note - tuning_.midi[static_cast<std::size_t> (string)];

    if (strumMode_)
    {
        if (strings_[static_cast<std::size_t> (string)].fret >= 0)
            let (offset, string, sink);
        makeReach (offset, string, fret, sink);
        strings_[static_cast<std::size_t> (string)] = { fret, id, false };
        return;
    }

    Stroke s;
    s.sampleOffset = offset;
    s.string = static_cast<std::uint8_t> (string);
    s.fret = static_cast<std::uint8_t> (fret);
    const float key = std::clamp (velocity, 0.0f, 1.0f);
    // Velocity goes from a tight mute to an open accent. Up to 0.4 it is all tight and from 0.85 all
    // open. A soft key is still a firm stroke, on the same scale as the accents of a riff.
    s.velocity = 0.5f + 0.5f * key;
    s.palm = std::clamp ((0.85f - key) / 0.45f, 0.0f, 1.0f) * palmDepth_;
    s.palm += palmWheel_ * (1.0f - s.palm);
    const float press = std::clamp (touch.palm, -1.0f, 1.0f);
    s.palm = press > 0.0f ? s.palm + press * (1.0f - s.palm) : s.palm * (1.0f + press);
    s.art = s.palm > 0.0f ? Articulation::PalmMute : Articulation::Open;
    if (switch_ >= 0)
    {
        s.art = static_cast<Articulation> (switch_ - kFirstSwitch);
        s.palm = s.art == Articulation::PalmMute ? 1.0f : 0.0f;
    }
    s.bendCents = bend_;
    const float along = std::clamp (touch.position, -1.0f, 1.0f);
    s.position = along > 0.0f ? position_ + along * (1.0f - position_) : position_ * (1.0f + along);

    // Fast notes alternate, slow ones are all down strokes. Notes of one chord share a direction.
    const auto now = clock_ + offset;
    const auto since = now - lastPick_;
    if (! havePicked_ || since > static_cast<std::int64_t> (0.18 * sampleRate_))
        s.up = false;
    else
        s.up = since < static_cast<std::int64_t> (0.02 * sampleRate_) ? lastUp_ : ! lastUp_;

    if (! havePicked_ || since >= static_cast<std::int64_t> (0.02 * sampleRate_))
        lastPick_ = now;
    lastUp_ = s.up;
    havePicked_ = true;

    perform (s, sink);
    strings_[static_cast<std::size_t> (string)].note = id;
    if (touch.cents != 0.0f)
        sink.bend ({ offset, s.string, touch.cents });
}

void Hand::bend (int offset, int id, float cents, PerformanceSink& sink) noexcept
{
    for (int s = 0; s < tuning_.strings; ++s)
        if (strings_[static_cast<std::size_t> (s)].note == id)
            sink.bend ({ offset, static_cast<std::uint8_t> (s), cents });
}

void Hand::noteOff (int offset, int id, PerformanceSink& sink) noexcept
{
    if (id == switchId_)
        switch_ = switchId_ = -1;
    for (int s = 0; s < tuning_.strings; ++s)
    {
        auto& finger = strings_[static_cast<std::size_t> (s)];
        if (finger.note != id)
            continue;
        if (pedal_) { finger.note = -1; finger.pedal = true; }
        else let (offset, s, sink);
    }
}

void Hand::sustain (int offset, bool down, PerformanceSink& sink) noexcept
{
    pedal_ = down;
    if (! down)
        for (int s = 0; s < kMaxStrings; ++s)
            if (strings_[static_cast<std::size_t> (s)].pedal)
                let (offset, s, sink);
}

void Hand::allNotesOff (int offset, PerformanceSink& sink) noexcept
{
    pedal_ = false;
    switch_ = switchId_ = -1;
    for (int s = 0; s < kMaxStrings; ++s)
        let (offset, s, sink);
}

void Hand::strum (int offset, bool up, float speed, float velocity, float position, PerformanceSink& sink) noexcept
{
    const double gap = (0.022 - 0.019 * std::clamp (static_cast<double> (speed), 0.0, 1.0)) * sampleRate_;
    int struck = 0;

    for (int i = 0; i < tuning_.strings; ++i)
    {
        const int string = up ? tuning_.strings - 1 - i : i;
        const int fret = strings_[static_cast<std::size_t> (string)].fret;
        if (fret < 0)
            continue;

        Stroke s;
        s.sampleOffset = offset + static_cast<int> (struck++ * gap);
        s.string = static_cast<std::uint8_t> (string);
        s.fret = static_cast<std::uint8_t> (fret);
        s.velocity = std::clamp (velocity, 0.0f, 1.0f);
        s.up = up;
        s.position = position;
        s.bendCents = bend_;
        s.palm = palmWheel_;
        s.art = s.palm > 0.0f ? Articulation::PalmMute : Articulation::Open;
        sink.stroke (s);
    }
}

void Hand::perform (const Stroke& s, PerformanceSink& sink) noexcept
{
    if (s.string >= tuning_.strings || s.fret > kMaxFret)
        return;

    makeReach (s.sampleOffset, s.string, s.fret, sink);
    strings_[s.string] = { s.fret, -1, false };
    sink.stroke (s);
}

void Hand::perform (const Release& r, PerformanceSink& sink) noexcept
{
    if (r.string < tuning_.strings)
        let (r.sampleOffset, r.string, sink);
}

} // namespace tkt
