#include "TabStaff.h"
#include <algorithm>
#include <cmath>

namespace ui {

using tkt::Articulation;

namespace {
constexpr float left = 40, lead = 14, beforeBeat = 10; // the names of the strings; the first beat; a bar line before its beat
constexpr float wordsHeight = 12, strokesHeight = 11, aboveLines = 7, belowLines = 8, palmHeight = 8, between = 6;
constexpr float least = 11, most = 17;                 // between two lines
constexpr float narrowest = 17;                        // between two strokes

bool isLegato (const tkt::RiffEvent& e) { return e.art == Articulation::HammerOn || e.art == Articulation::PullOff || e.art == Articulation::Slide; }

juce::String noteName (int midi)
{
    static const char* const names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[midi % 12] + juce::String (midi / 12 - 1);
}

juce::String word (const tkt::RiffEvent& e)
{
    switch (e.art)
    {
        case Articulation::HammerOn:        return "H";
        case Articulation::PullOff:         return "P";
        case Articulation::NaturalHarmonic: return "Harm.";
        case Articulation::PinchHarmonic:   return "P.H.";
        case Articulation::Scrape:          return "Scrape";
        default:                            return {};
    }
}
} // namespace

TabStaff::TabStaff()
{
    setOpaque (true);
    setInterceptsMouseClicks (false, false);
}

juce::String TabStaff::fretText (const tkt::RiffEvent& e)
{
    const juce::String fret (e.fret);
    switch (e.art)
    {
        case Articulation::Dead: case Articulation::Scrape: return "x";
        case Articulation::NaturalHarmonic:                 return "<" + fret + ">";
        case Articulation::PinchHarmonic:                   return "[" + fret + "]";
        default:                                            return fret;
    }
}

juce::String TabStaff::bendText (float cents)
{
    if (juce::exactlyEqual (cents, 200.0f)) return "full";
    const int quarters = juce::roundToInt (std::abs (cents) / 50.0f); // of a whole tone, which is what a guitarist counts in
    const juce::String whole = quarters >= 4 ? juce::String (quarters / 4) : juce::String();
    static const char* const parts[] { "", "\xc2\xbc", "\xc2\xbd", "\xc2\xbe" };
    const auto s = whole + juce::String::fromUTF8 (parts[quarters % 4]);
    return (cents < 0 ? "-" : "") + (s.isEmpty() ? juce::String ("0") : s);
}

void TabStaff::show (const tkt::Riff* r)
{
    riff_ = r;
    place_ = -1;
    setDescription (r == nullptr ? juce::String() : text (r->name) + ", " + juce::String (r->bars) + " bars of tab, " + juce::String (static_cast<int> (r->events.size())) + " notes");
    layOut();
    repaint();
}

//============================================================================== where things are
float TabStaff::numberWidth (const juce::String& s) const { return juce::GlyphArrangement::getStringWidth (font (numberSize(), true), s); }
float TabStaff::pixelsPerBeat (int bars) const { return (static_cast<float> (width_) - left - lead + beforeBeat - 2) / static_cast<float> (bars * riff_->beatsPerBar); }
float TabStaff::systemHeight() const { return wordsHeight + strokesHeight + aboveLines + spacing_ * static_cast<float> (riff_->tuning.strings - 1) + belowLines + palmHeight + between; }
int TabStaff::numSystems() const noexcept { return riff_ == nullptr ? 0 : (riff_->bars + bars_ - 1) / bars_; }
float TabStaff::lineY (int system, int string) const
{
    return static_cast<float> (system) * systemHeight() + wordsHeight + strokesHeight + aboveLines + spacing_ * static_cast<float> (riff_->tuning.strings - 1 - string);
}

/** Whether every stroke and every number has its room with so many bars beside each other. */
bool TabStaff::fits (int bars) const
{
    const double perBeat = static_cast<double> (pixelsPerBeat (bars));
    const auto& events = riff_->events;
    double before = -1;
    std::array<const tkt::RiffEvent*, tkt::kMaxStrings> last {};
    for (const auto& e : events)
    {
        if (before >= 0 && e.start > before + 1e-9 && (e.start - before) * perBeat < static_cast<double> (narrowest)) return false;
        before = e.start;
        auto*& mine = last[static_cast<std::size_t> (e.string)];
        if (mine != nullptr && (e.start - mine->start) * perBeat < static_cast<double> ((numberWidth (fretText (*mine)) + numberWidth (fretText (e))) * 0.5f + 5)) return false;
        mine = &e;
        // The last number in a line of bars, if it comes late there, has to stay inside the view.
        const double line = static_cast<double> (bars * riff_->beatsPerBar), rest = line - std::fmod (e.start + 1e-9, line);
        if (rest * perBeat < static_cast<double> (beforeBeat - 2 + numberWidth (fretText (e)) * 0.5f + 1.5f)) return false;
    }
    return true;
}

void TabStaff::fit (int width, int height)
{
    width_ = juce::jmax (300, width);
    if (riff_ != nullptr)
    {
        const auto rows = [this] (int bars) { return (riff_->bars + bars - 1) / bars; };
        spacing_ = least;
        const int widest = juce::jmin (riff_->bars, 8);
        bars_ = 1;
        for (const bool even : { true, false }) // the same number of bars in every line, if that is not one alone
            for (int n = widest; n > 1 && bars_ == 1; --n)
                if ((! even || riff_->bars % n == 0) && fits (n)) bars_ = n;
        const float room = static_cast<float> (height) / static_cast<float> (rows (bars_));
        spacing_ = juce::jlimit (least, most, std::floor ((room - systemHeight() + spacing_ * static_cast<float> (riff_->tuning.strings - 1)) / static_cast<float> (riff_->tuning.strings - 1) * 4.0f) * 0.25f);
        while (spacing_ > least && ! fits (bars_)) spacing_ -= 0.25f; // larger numbers need more room
    }
    layOut();
    setSize (width_, riff_ != nullptr ? juce::jmax (1, static_cast<int> (std::ceil (systemHeight() * static_cast<float> (numSystems())))) : height);
    repaint();
}

float TabStaff::xAt (double beats) const
{
    const double at = std::fmod (beats, beatsPerSystem());
    return left + lead + static_cast<float> (at) * pixelsPerBeat (bars_);
}

juce::Rectangle<int> TabStaff::systemAt (double beats) const
{
    if (riff_ == nullptr) return {};
    const int system = juce::jlimit (0, numSystems() - 1, static_cast<int> (inPart (beats) / beatsPerSystem()));
    return juce::Rectangle<float> (0, static_cast<float> (system) * systemHeight(), static_cast<float> (width_), systemHeight()).getSmallestIntegerContainer();
}

void TabStaff::layOut()
{
    notes_.clear();
    signs_.clear();
    if (riff_ == nullptr) return;
    const float perBeat = pixelsPerBeat (bars_), size = numberSize();
    std::array<int, tkt::kMaxStrings> last;
    last.fill (-1);
    double struck = -1;
    for (std::size_t i = 0; i < riff_->events.size(); ++i)
    {
        const auto& e = riff_->events[i];
        Note n;
        n.system = static_cast<int> ((e.start + 1e-9) / beatsPerSystem());
        n.text = fretText (e);
        const float x = xAt (e.start), w = numberWidth (n.text) + 3;
        n.number = juce::Rectangle<float> (w, size).withCentre ({ x, lineY (n.system, e.string) });
        const float whole = x + static_cast<float> (e.length) * perBeat, edge = xAt (0) + static_cast<float> (beatsPerSystem()) * perBeat - beforeBeat;
        n.end = juce::jmin (whole - 4, edge);
        const float start = left + lead - beforeBeat;
        const bool taken = std::any_of (riff_->events.begin() + static_cast<std::ptrdiff_t> (i) + 1, riff_->events.end(), [&] (const auto& o) { return o.string == e.string && o.start < e.start + e.length - 1e-9; });
        if (whole > edge + beforeBeat + 1 && n.system + 1 < numSystems() && ! taken)
            n.carried = { start, n.number.getCentreY() + systemHeight() - 1.25f, juce::jmin (whole - edge, edge - start) - 4, 2.5f };
        auto& mine = last[static_cast<std::size_t> (e.string)];
        if (mine >= 0)
        {
            auto& before = notes_[static_cast<std::size_t> (mine)];
            const auto& was = riff_->events[static_cast<std::size_t> (mine)];
            if (was.start + was.length > e.start - 1e-6 && before.system == n.system) before.end = juce::jmin (before.end, n.number.getX() - 2);
            if (isLegato (e) && was.start + was.length > e.start - 1e-6) n.from = mine;
            before.slidAway = n.from >= 0 && e.art == Articulation::Slide && before.system == n.system;
        }
        mine = static_cast<int> (i);
        notes_.push_back (std::move (n));

        if (e.start > struck + 1e-9 || signs_.empty())
        {
            Sign s;
            s.system = notes_.back().system;
            s.x = x;
            signs_.push_back (std::move (s));
            struck = e.start;
        }
        auto& s = signs_.back();
        if (! isLegato (e)) { s.stroke = true; s.up = e.up; }
        s.accent = juce::jmax (s.accent, e.accent >= stronger ? 2 : e.accent >= strong ? 1 : 0);
        if (s.word.isEmpty()) s.word = word (e);
    }

    for (std::size_t i = 0; i < notes_.size(); ++i) // when all their ends are known
        if (const float palm = riff_->events[i].palm; palm > 0)
        {
            auto& n = notes_[i];
            const float x = n.number.getCentreX() - 4, h = 1.5f + (palmHeight - 1.5f) * palm;
            n.palm = { x, lineY (n.system, 0) + belowLines + palmHeight - h, juce::jmax (6.0f, n.end + 2 - x), h };
        }

    // A word that would run into the one before it is left out where that says the same.
    const auto f = font (11.5f, true);
    const Sign* before = nullptr;
    for (auto& s : signs_)
    {
        if (s.word.isEmpty()) continue;
        const float w = juce::GlyphArrangement::getStringWidth (f, s.word) + 2, x = s.accent > 0 ? s.x + 6 : s.x - 4;
        s.wordArea = { juce::jmin (x, static_cast<float> (width_) - w), static_cast<float> (s.system) * systemHeight(), w, wordsHeight };
        if (before != nullptr && before->system == s.system && s.wordArea.getX() < before->wordArea.getRight() + 3)
        {
            if (before->word == s.word) { s.word = {}; continue; }
            s.wordArea.setX (before->wordArea.getRight() + 3);
        }
        before = &s;
    }
}

//============================================================================== the player's place
double TabStaff::inPart (double beats) const { return beats < 0 ? 0 : std::fmod (beats, static_cast<double> (riff_->bars * riff_->beatsPerBar)); }

bool TabStaff::sounds (int event) const
{
    if (riff_ == nullptr || place_ < 0) return false;
    const auto& e = riff_->events[static_cast<std::size_t> (event)];
    if (place_ < e.start || place_ >= e.start + e.length) return false;
    // The next one on its string takes it over.
    for (std::size_t i = static_cast<std::size_t> (event) + 1; i < riff_->events.size() && riff_->events[i].start <= place_; ++i)
        if (riff_->events[i].string == e.string) return false;
    return true;
}

juce::Rectangle<int> TabStaff::strip (double beats) const
{
    const auto area = systemAt (beats).toFloat();
    return juce::Rectangle<float> (xAt (beats) - 2, area.getY() + wordsHeight, 4, area.getHeight() - wordsHeight - between).getSmallestIntegerContainer();
}

void TabStaff::repaintNote (int event)
{
    const auto& n = notes_[static_cast<std::size_t> (event)];
    repaint (n.number.withRight (juce::jmax (n.number.getRight(), n.end + 1)).expanded (1.5f).getSmallestIntegerContainer());
    for (const auto& r : { n.carried, n.palm }) if (! r.isEmpty()) repaint (r.expanded (1).getSmallestIntegerContainer());

    // What paintNote() draws beside the number lights up with it: the slur or slide into the note, the arrow of a bend and its words.
    const auto& e = riff_->events[static_cast<std::size_t> (event)];
    if (isLegato (e))
    {
        const bool here = n.from >= 0 && notes_[static_cast<std::size_t> (n.from)].system == n.system;
        const float from = here ? notes_[static_cast<std::size_t> (n.from)].number.getX() : n.number.getX() - 14;
        repaint (juce::Rectangle<float>::leftTopRightBottom (from, n.number.getCentreY() - spacing_ * 0.5f - 7, n.number.getRight(), n.number.getCentreY() + 5).getSmallestIntegerContainer());
    }
    if (! juce::exactlyEqual (e.bendCents, 0.0f))
        repaint (n.number.withWidth (n.number.getWidth() + 16 + juce::GlyphArrangement::getStringWidth (font (11.5f, true), bendText (e.bendCents))).expanded (0, spacing_ * 1.3f + 2).getSmallestIntegerContainer());
}

void TabStaff::setPlace (double beats)
{
    const double next = riff_ == nullptr || beats < 0 ? -1 : inPart (beats);
    if (juce::exactlyEqual (next, place_)) return;
    std::vector<bool> before (notes_.size());
    for (std::size_t i = 0; i < notes_.size(); ++i) before[i] = sounds (static_cast<int> (i));
    if (place_ >= 0) repaint (strip (place_));
    place_ = next;
    if (place_ >= 0) repaint (strip (place_));
    for (std::size_t i = 0; i < notes_.size(); ++i)
        if (sounds (static_cast<int> (i)) != before[i]) repaintNote (static_cast<int> (i));
}

//============================================================================== the picture
void TabStaff::paint (juce::Graphics& g)
{
    g.fillAll (colours::dusk);
    if (riff_ == nullptr) return;
    const auto clip = g.getClipBounds().toFloat();
    for (int system = 0; system < numSystems(); ++system)
    {
        const float top = static_cast<float> (system) * systemHeight();
        if (top < clip.getBottom() && top + systemHeight() > clip.getY()) paintSystem (g, system, clip);
    }
}

void TabStaff::paintSystem (juce::Graphics& g, int system, juce::Rectangle<float> clip) const
{
    const auto& tuning = riff_->tuning;
    const float top = static_cast<float> (system) * systemHeight(), first = lineY (system, tuning.strings - 1), last = lineY (system, 0), perBeat = pixelsPerBeat (bars_);
    const int firstBar = system * bars_, bars = juce::jmin (bars_, riff_->bars - firstBar);
    const auto barX = [&] (int bar) { return left + lead - beforeBeat + static_cast<float> (bar * riff_->beatsPerBar) * perBeat; };
    const float right = barX (bars), palmTop = last + belowLines;

    // lines, bars and beats
    g.setColour (colours::line);
    for (int bar = 0; bar < bars; ++bar)
        for (int beat = 1; beat < riff_->beatsPerBar; ++beat)
            g.fillRect (barX (bar) + beforeBeat + static_cast<float> (beat) * perBeat - 0.5f, first, 1.0f, last - first);
    g.setColour (colours::edge);
    for (int s = 0; s < tuning.strings; ++s)
        g.fillRect (left + lead - beforeBeat, lineY (system, s) - 0.5f, right - (left + lead - beforeBeat), 1.0f);
    g.setColour (colours::faint);
    for (int bar = 0; bar <= bars; ++bar)
    {
        const bool end = firstBar + bar == riff_->bars;
        g.fillRect (barX (bar) - (end ? 2.5f : 0.75f), first, end ? 2.5f : 1.5f, last - first);
    }

    // words
    const auto small = font (11.5f);
    if (clip.getX() < left + lead)
    {
        for (int s = 0; s < tuning.strings; ++s)
            write (g, noteName (tuning.midi[static_cast<std::size_t> (s)]), { 0, lineY (system, s) - 7, left - 6, 14 }, small, colours::dim, juce::Justification::centredRight);
        write (g, "Palm", { 0, palmTop - 2, left - 6, 13 }, small, colours::dim, juce::Justification::centredRight);
    }
    for (int bar = 0; bar < bars; ++bar)
    {
        juce::Rectangle<float> area (barX (bar) - 20, top, 22, wordsHeight);
        if (std::any_of (signs_.begin(), signs_.end(), [&] (const Sign& s) { return s.system == system && s.wordArea.intersects (area); })) area.translate (0, wordsHeight);
        write (g, juce::String (firstBar + bar + 1), area, small, colours::dim, juce::Justification::centredRight);
    }

    for (const auto& s : signs_)
        if (s.system == system && s.x - 12 < clip.getRight() && juce::jmax (s.x + 12, s.wordArea.getRight()) > clip.getX()) paintSign (g, s);
    for (std::size_t i = 0; i < notes_.size(); ++i)
    {
        const auto& n = notes_[i];
        if (n.system + 1 == system && ! n.carried.isEmpty())
        {
            g.setColour (sounds (static_cast<int> (i)) ? colours::accent : colours::soft.withAlpha (0.55f));
            g.fillRect (n.carried);
        }
        const float from = n.from >= 0 && notes_[static_cast<std::size_t> (n.from)].system == system ? notes_[static_cast<std::size_t> (n.from)].number.getX() : n.number.getX() - 14;
        if (n.system == system && from < clip.getRight() && juce::jmax (n.end, n.number.getRight() + 34) > clip.getX()) paintNote (g, static_cast<int> (i));
    }

    for (std::size_t i = 0; i < notes_.size(); ++i)
        if (notes_[i].system == system && ! notes_[i].palm.isEmpty())
        {
            g.setColour (sounds (static_cast<int> (i)) ? colours::accent : colours::faint);
            g.fillRect (notes_[i].palm);
        }

    // Where the kill switch cuts the guitar off, its notes are gone but for a shadow.
    for (const auto& k : riff_->kills)
    {
        const double from = juce::jmax (0.0, k.start - firstBar * riff_->beatsPerBar), to = juce::jmin (static_cast<double> (bars * riff_->beatsPerBar), k.start + k.length - firstBar * riff_->beatsPerBar);
        if (to <= from) continue;
        const float x = left + lead - beforeBeat + static_cast<float> (from) * perBeat, w = juce::jmin (static_cast<float> (to - from) * perBeat, right - x); // as the bar lines, so that it covers whole numbers
        g.setColour (colours::dusk.withAlpha (0.75f));
        g.fillRect (x, first - 5, w, last - first + 10);
        g.setColour (colours::soft);
        g.fillRect (x, first - 5, w, 2.0f);
    }

    if (place_ >= 0 && static_cast<int> (place_ / beatsPerSystem()) == system)
    {
        g.setColour (colours::accent);
        g.fillRect (xAt (place_) - 1, top + wordsHeight, 2.0f, systemHeight() - wordsHeight - between);
    }
}

void TabStaff::paintSign (juce::Graphics& g, const Sign& s) const
{
    const float top = static_cast<float> (s.system) * systemHeight();
    if (s.accent > 0)
    {
        juce::Path p;
        if (s.accent == 1) { p.startNewSubPath (s.x - 4, top + 3); p.lineTo (s.x + 4, top + 6.5f); p.lineTo (s.x - 4, top + 10); }
        else               { p.startNewSubPath (s.x - 3.5f, top + 11); p.lineTo (s.x, top + 2.5f); p.lineTo (s.x + 3.5f, top + 11); }
        g.setColour (colours::frost);
        g.strokePath (p, juce::PathStrokeType (1.5f));
    }
    if (s.stroke)
    {
        const float y = top + wordsHeight + 1.5f, b = y + strokesHeight - 2.5f;
        juce::Path p;
        g.setColour (colours::soft);
        if (s.up) { p.startNewSubPath (s.x - 3.2f, y); p.lineTo (s.x, b); p.lineTo (s.x + 3.2f, y); }
        else
        {
            p.startNewSubPath (s.x - 3.6f, b); p.lineTo (s.x - 3.6f, y); p.lineTo (s.x + 3.6f, y); p.lineTo (s.x + 3.6f, b);
            g.fillRect (s.x - 4.2f, y - 0.6f, 8.4f, 2.8f);
        }
        g.strokePath (p, juce::PathStrokeType (1.2f));
    }
    if (s.word.isNotEmpty())
        write (g, s.word, s.wordArea, font (11.5f, true), colours::soft);
}

void TabStaff::paintNote (juce::Graphics& g, int event) const
{
    const auto& n = notes_[static_cast<std::size_t> (event)];
    const auto& e = riff_->events[static_cast<std::size_t> (event)];
    const float y = n.number.getCentreY();
    const bool on = sounds (event);
    const auto trail = on ? colours::accent : colours::soft.withAlpha (0.55f);

    if (n.end > n.number.getRight() + 1 && ! n.slidAway)
    {
        g.setColour (trail);
        if (e.art == Articulation::Vibrato || e.shakeCents > 0)
        {
            juce::Path wave;
            const float from = n.number.getRight() + 1;
            wave.startNewSubPath (from, y);
            for (float x = from; x < n.end; x += 1.0f) wave.lineTo (x, y - 2.6f * std::sin ((x - from) * 0.9f));
            g.setColour (colours::dusk);
            g.fillRect (from, y - 1.0f, n.end - from, 2.0f);
            g.setColour (trail);
            g.strokePath (wave, juce::PathStrokeType (1.4f));
        }
        else
            g.fillRect (n.number.getRight(), y - 1.25f, n.end - n.number.getRight(), 2.5f);
    }

    if (isLegato (e))
    {
        const auto* before = n.from >= 0 && notes_[static_cast<std::size_t> (n.from)].system == n.system ? &notes_[static_cast<std::size_t> (n.from)] : nullptr;
        const float from = before != nullptr ? before->number.getRight() + 1 : n.number.getX() - 12, to = n.number.getX() - 1;
        g.setColour (on ? colours::accent : colours::soft);
        if (e.art == Articulation::Slide)
        {
            const bool up = n.from < 0 || riff_->events[static_cast<std::size_t> (n.from)].fret <= e.fret;
            g.drawLine (from, up ? y + 4 : y - 4, to, up ? y - 4 : y + 4, 1.4f);
        }
        else
        {
            juce::Path slur;
            const float a = before != nullptr ? before->number.getCentreX() : from, b = n.number.getCentreX(), t = y - spacing_ * 0.5f;
            slur.startNewSubPath (a, t);
            slur.quadraticTo ((a + b) * 0.5f, t - 6, b, t);
            g.strokePath (slur, juce::PathStrokeType (1.3f));
        }
    }

    g.setColour (colours::dusk);
    g.fillRect (n.number);
    write (g, n.text, n.number.expanded (2, 1), font (numberSize(), true), on ? colours::accent : colours::frost, juce::Justification::centred);

    if (! juce::exactlyEqual (e.bendCents, 0.0f))
    {
        const float x = n.number.getRight() + 1, dy = e.bendCents > 0 ? -spacing_ * 1.3f : spacing_ * 1.3f, tip = y + dy, back = dy > 0 ? -4.0f : 4.0f;
        juce::Path arrow;
        arrow.startNewSubPath (x, y);
        arrow.quadraticTo (x + 8, y, x + 8, tip);
        arrow.startNewSubPath (x + 5, tip + back);
        arrow.lineTo (x + 8, tip);
        arrow.lineTo (x + 11, tip + back);
        g.setColour (on ? colours::accent : colours::soft);
        g.strokePath (arrow, juce::PathStrokeType (1.3f));
        const auto words = bendText (e.bendCents);
        const juce::Rectangle<float> area (x + 12, tip - 5, juce::GlyphArrangement::getStringWidth (font (11.5f, true), words) + 2, 12);
        g.setColour (colours::dusk);
        g.fillRect (area);
        write (g, words, area.expanded (1), font (11.5f, true), on ? colours::accent : colours::soft);
    }
}

} // namespace ui
