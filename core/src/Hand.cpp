#include <tkt/Hand.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace tkt {

void Hand::prepare (double sampleRate) noexcept { sampleRate_ = sampleRate; reset(); }

void Hand::reset() noexcept
{
    strings_.fill ({});
    clock_ = lastPick_ = 0;
    havePicked_ = lastUp_ = pedal_ = false;
    switch_ = switchId_ = strumId_ = root_ = -1;
    bend_ = palmWheel_ = 0.0f;
    anchor_ = 0;
}

void Hand::setTuning (const Tuning& t) noexcept
{
    tuning_ = t;
    foldRoot();
}

/** The last root, octaves away if this instrument has not got it. */
void Hand::foldRoot() noexcept
{
    if (root_ < 0)
        return;
    const auto [low, high] = std::minmax_element (tuning_.midi.begin(), tuning_.midi.begin() + tuning_.strings);
    while (root_ < *low) root_ += 12;
    while (root_ > *high + kMaxFret) root_ -= 12;
}

void Hand::let (int offset, int string, PerformanceSink& sink) noexcept
{
    strings_[static_cast<std::size_t> (string)] = {};
    sink.release ({ offset, static_cast<std::uint8_t> (string) });
}

/** The cheapest place for a note: a free string first, then near where the hand already is. */
int Hand::chooseString (int note, bool alone) const noexcept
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

        for (int other = 0; other < tuning_.strings && ! alone; ++other)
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

int Hand::heldNear (int note) const noexcept
{
    int best = -1, bestWay = 0;
    for (int s = 0; s < tuning_.strings; ++s)
    {
        const int held = strings_[static_cast<std::size_t> (s)].fret, fret = note - tuning_.midi[static_cast<std::size_t> (s)];
        if (held < 0 || fret < 0 || fret > kMaxFret)
            continue;
        if (const int way = std::abs (held - fret); best < 0 || way < bestWay)
        {
            best = s;
            bestWay = way;
        }
    }
    return best;
}

static bool isLegato (int technique) noexcept
{
    return technique == static_cast<int> (Articulation::HammerOn) || technique == static_cast<int> (Articulation::PullOff) || technique == static_cast<int> (Articulation::Slide);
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

/** A note's own palm and picking place, on top of what holds for all. */
static float withPalm (float palm, float press) noexcept
{
    press = std::clamp (press, -1.0f, 1.0f);
    return press > 0.0f ? palm + press * (1.0f - palm) : palm * (1.0f + press);
}
static float withPlace (float position, float along) noexcept
{
    along = std::clamp (along, -1.0f, 1.0f);
    return along > 0.0f ? position + along * (1.0f - position) : position * (1.0f + along);
}

/** Fast notes alternate, slow ones are all down strokes. Notes of one chord share a direction. */
bool Hand::nextUp (std::int64_t now) noexcept
{
    const auto since = now - lastPick_;
    bool up = false;
    if (havePicked_ && since <= static_cast<std::int64_t> (0.18 * sampleRate_))
        up = since < static_cast<std::int64_t> (0.02 * sampleRate_) ? lastUp_ : ! lastUp_;

    if (! havePicked_ || since >= static_cast<std::int64_t> (0.02 * sampleRate_))
        lastPick_ = now;
    lastUp_ = up;
    havePicked_ = true;
    return up;
}

void Hand::noteOn (int offset, int note, float velocity, PerformanceSink& sink, const NoteTouch& touch) noexcept
{
    const int id = touch.id >= 0 ? touch.id : note;
    if (note >= kFirstSwitch && note <= kLastSwitch)
    {
        if (note == kStrumDown || note == kStrumUp)
        {
            strum (offset, note == kStrumUp, velocity, velocity, position_, sink);
            strumId_ = ringsAlone() ? id : -1;
        }
        else if (note - kFirstSwitch <= static_cast<int> (Articulation::Scrape))
        {
            switch_ = note;
            switchId_ = id;
        }
        return;
    }

    if (chooseString (note, true) < 0)
        return; // outside the instrument
    endStrum (offset, sink); // the hand comes back from the chord that it struck by itself
    const int from = ! strumMode_ && isLegato (touch.technique) ? heldNear (note) : -1;
    const int string = from >= 0 ? from : chooseString (note);
    const int fret = note - tuning_.midi[static_cast<std::size_t> (string)];

    root_ = note;
    for (int s = 0; s < tuning_.strings; ++s)
        if (const auto& finger = strings_[static_cast<std::size_t> (s)]; finger.note >= 0)
            root_ = std::min (root_, tuning_.midi[static_cast<std::size_t> (s)] + finger.fret);

    if (strumMode_)
    {
        if (strings_[static_cast<std::size_t> (string)].fret >= 0)
            let (offset, string, sink);
        makeReach (offset, string, fret, sink);
        strings_[static_cast<std::size_t> (string)] = { fret, id, false, false, touch.palm, touch.position, touch.cents, touch.technique };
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
    s.palm = withPalm (s.palm, touch.palm);
    s.art = s.palm > 0.0f ? Articulation::PalmMute : Articulation::Open;
    if (const int technique = touch.technique >= 0 ? touch.technique : switch_ - kFirstSwitch; technique >= 0)
    {
        s.art = static_cast<Articulation> (std::min (technique, static_cast<int> (Articulation::Scrape)));
        s.palm = s.art == Articulation::PalmMute ? 1.0f : 0.0f;
    }
    s.bendCents = bend_;
    s.position = withPlace (position_, touch.position);
    s.up = nextUp (clock_ + offset);

    perform (s, sink);
    strings_[static_cast<std::size_t> (string)] = { fret, id, false, false, touch.palm, touch.position, touch.cents, touch.technique };
    if (touch.cents != 0.0f)
        sink.bend ({ offset, s.string, touch.cents });
}

void Hand::bend (int offset, int id, float cents, PerformanceSink& sink) noexcept
{
    for (int s = 0; s < tuning_.strings; ++s)
        if (auto& finger = strings_[static_cast<std::size_t> (s)]; finger.note == id)
        {
            finger.cents = cents;
            sink.bend ({ offset, static_cast<std::uint8_t> (s), cents });
        }
}

void Hand::noteOff (int offset, int id, PerformanceSink& sink) noexcept
{
    if (id == switchId_)
        switch_ = switchId_ = -1;
    if (id == strumId_)
        endStrum (offset, sink);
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
    switch_ = switchId_ = strumId_ = -1;
    for (int s = 0; s < kMaxStrings; ++s)
        let (offset, s, sink);
}

void Hand::leave (int offset, PerformanceSink& sink) noexcept
{
    pedal_ = false;
    switch_ = switchId_ = strumId_ = -1;
    for (int s = 0; s < kMaxStrings; ++s)
        if (const auto& f = strings_[static_cast<std::size_t> (s)]; f.note >= 0 || f.pedal || f.alone)
            let (offset, s, sink);
}

void Hand::takeOver (const Hand& other) noexcept
{
    palmDepth_ = other.palmDepth_;
    palmWheel_ = other.palmWheel_;
    position_ = other.position_;
    bend_ = other.bend_;
    pedal_ = other.pedal_;
    strumMode_ = other.strumMode_;
    root_ = other.root_;
    foldRoot();
}

/** The last root, its fifth and its octave, on strings that lie side by side as far as the tuning lets them: where
    all three fit, and there as low on the neck as they go. */
void Hand::fingerPowerChord() noexcept
{
    const int root = this->root(), notes = tuning_.strings > 6 || tuning_.midi[0] > 35 ? 3 : 2; // three low notes of a bass are a rumble
    std::array<int, kMaxStrings> best {};
    int most = 0, bestReach = 0, bestLow = 0;
    for (int from = 0; from < tuning_.strings; ++from)
    {
        std::array<int, kMaxStrings> frets {};
        frets.fill (-1);
        int string = from, low = 0, high = 0, count = 0;
        for (const int above : { 0, 7, 12 })
        {
            if (count == notes)
                break;
            for (int s = string; s < tuning_.strings; ++s)
            {
                const int fret = root + above - tuning_.midi[static_cast<std::size_t> (s)];
                if (fret < 0 || fret > kMaxFret)
                    continue;
                if (fret > 0 && low > 0 && (fret > low + kMaxStretch || fret < high - kMaxStretch))
                    continue;
                if (fret > 0)
                {
                    low = low > 0 ? std::min (low, fret) : fret;
                    high = std::max (high, fret);
                }
                frets[static_cast<std::size_t> (s)] = fret;
                string = s + 1;
                ++count;
                break;
            }
            if (count == 0)
                break; // no place for the root from here on
        }
        const int reach = *std::max_element (frets.begin(), frets.end());
        if (count > most || (count == most && count > 0 && reach < bestReach))
        {
            best = frets;
            most = count;
            bestReach = reach;
            bestLow = low;
        }
    }
    for (std::size_t s = 0; s < best.size() && most > 0; ++s)
        if (best[s] >= 0) strings_[s] = { best[s], -1, false, true };
    anchor_ = bestLow;
}

bool Hand::ringsAlone() const noexcept
{
    return std::any_of (strings_.begin(), strings_.end(), [] (const Fingered& f) { return f.alone; });
}

void Hand::strum (int offset, bool up, float speed, float velocity, float position, PerformanceSink& sink, float palm) noexcept
{
    const double gap = (0.022 - 0.019 * std::clamp (static_cast<double> (speed), 0.0, 1.0)) * sampleRate_;
    int struck = 0;

    if (std::all_of (strings_.begin(), strings_.end(), [] (const Fingered& f) { return f.fret < 0; }))
        fingerPowerChord();

    for (int i = 0; i < tuning_.strings; ++i)
    {
        const int string = up ? tuning_.strings - 1 - i : i;
        const auto& finger = strings_[static_cast<std::size_t> (string)];
        if (finger.fret < 0)
            continue;

        Stroke s;
        s.sampleOffset = offset + static_cast<int> (struck++ * gap);
        s.string = static_cast<std::uint8_t> (string);
        s.fret = static_cast<std::uint8_t> (finger.fret);
        s.velocity = std::clamp (velocity, 0.0f, 1.0f);
        s.up = up;
        s.position = withPlace (position, finger.position);
        s.bendCents = bend_;
        s.palm = withPalm (palm >= 0.0f ? std::min (palm, 1.0f) : palmWheel_, finger.palm);
        s.art = s.palm > 0.0f ? Articulation::PalmMute : Articulation::Open;
        if (finger.technique >= 0 && ! isLegato (finger.technique)) // a strum picks every string
        {
            s.art = static_cast<Articulation> (std::min (finger.technique, static_cast<int> (Articulation::Scrape)));
            s.palm = s.art == Articulation::PalmMute ? 1.0f : 0.0f;
        }
        sink.stroke (s);
        if (finger.cents != 0.0f)
            sink.bend ({ s.sampleOffset, s.string, finger.cents });
    }
}

void Hand::endStrum (int offset, PerformanceSink& sink) noexcept
{
    strumId_ = -1;
    for (int s = 0; s < tuning_.strings; ++s)
    {
        auto& finger = strings_[static_cast<std::size_t> (s)];
        if (! finger.alone)
            continue;
        finger.alone = false;
        if (pedal_) finger.pedal = true;
        else let (offset, s, sink);
    }
}

int Hand::follow (const Stroke& how, int note, PerformanceSink& sink) noexcept
{
    int low = 127, high = 0;
    for (int s = 0; s < tuning_.strings; ++s)
    {
        low = std::min (low, tuning_.midi[static_cast<std::size_t> (s)]);
        high = std::max (high, tuning_.midi[static_cast<std::size_t> (s)] + kMaxFret);
    }
    while (note < low) note += 12;
    while (note > high) note -= 12;

    // A finger that lands, pulls off or slides stays on its string. Everything else goes where it is easiest.
    int string = -1;
    if (how.art == Articulation::HammerOn || how.art == Articulation::PullOff || how.art == Articulation::Slide)
        for (int s = 0; s < tuning_.strings; ++s)
            if (const int fret = note - tuning_.midi[static_cast<std::size_t> (s)]; strings_[static_cast<std::size_t> (s)].fret >= 0 && fret >= 0 && fret <= kMaxFret)
                string = s;
    if (string < 0) string = chooseString (note, true);
    if (string < 0) return -1;

    for (int s = 0; s < tuning_.strings; ++s)
        if (s != string && strings_[static_cast<std::size_t> (s)].fret >= 0)
            let (how.sampleOffset, s, sink);

    auto s = how;
    s.string = static_cast<std::uint8_t> (string);
    s.fret = static_cast<std::uint8_t> (note - tuning_.midi[static_cast<std::size_t> (string)]);
    s.up = nextUp (clock_ + how.sampleOffset);
    perform (s, sink);
    return string;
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
