#pragma once
#include "Look.h"
#include <tkt/RiffText.h>
#include <array>
#include <vector>

namespace ui {

/** A riff as tab. A line for every string, the lowest at the bottom, and time goes evenly to the right, so that the
    place of the player moves evenly too. A note is its fret, with a trail for as long as it is held. Above the lines
    stand accents, techniques and the strokes of the pick, and below them how hard the palm presses.

    It draws only what lies in the part of it that has to be drawn again. */
class TabStaff final : public juce::Component
{
public:
    TabStaff();

    /** Nothing, or a riff that lives as long as it is shown. */
    void show (const tkt::Riff*);
    const tkt::Riff* riff() const noexcept { return riff_; }
    /** Lays it out for this width, as large as it can be read without scrolling, or as small as it can be read at all,
        and takes the size that it needs. */
    void fit (int width, int height);

    /** Where the player is, in beats of the metre, or negative. A part that is shorter goes round. */
    void setPlace (double beats);
    double place() const noexcept { return place_; }
    /** Of the line of bars in which this place is. */
    juce::Rectangle<int> systemAt (double beats) const;
    float xAt (double beats) const;

    void paint (juce::Graphics&) override;

    /** What stands on the lines for one event of the riff, in its order. */
    struct Note
    {
        juce::Rectangle<float> number;
        juce::String text;
        float end = 0;             ///< of the trail
        juce::Rectangle<float> carried; ///< the rest of it at the start of the next line of bars, if it is that long
        juce::Rectangle<float> palm;    ///< below the lines, the higher the tighter; empty for none
        int system = 0, from = -1; ///< from: the note before it on its string, if this one is slid or hammered out of it
        bool slidAway = false;     ///< the next one on its string slides out of it
    };
    /** A sign above the lines: one for all notes that are struck together. */
    struct Sign
    {
        int system = 0;
        float x = 0;
        bool stroke = false, up = false;
        int accent = 0;            ///< 1 strong, 2 stronger
        juce::String word;         ///< a technique
        juce::Rectangle<float> wordArea;
    };
    const std::vector<Note>& notes() const noexcept { return notes_; }
    const std::vector<Sign>& signs() const noexcept { return signs_; }
    bool sounds (int event) const;
    int barsPerSystem() const noexcept { return bars_; }
    int numSystems() const noexcept;
    float lineY (int system, int string) const;
    float spacing() const noexcept { return spacing_; }

    static juce::String fretText (const tkt::RiffEvent&);
    /** Half a tone is "½", two are "full". */
    static juce::String bendText (float cents);
    static constexpr float strong = 0.65f, stronger = 0.75f; ///< the accents that get a sign

private:
    void layOut();
    bool fits (int bars) const;
    float numberSize() const { return juce::jmin (16.0f, spacing_ * 1.1f); }
    float numberWidth (const juce::String&) const;
    double beatsPerSystem() const { return static_cast<double> (bars_ * riff_->beatsPerBar); }
    float pixelsPerBeat (int bars) const;
    float systemHeight() const;
    double inPart (double beats) const;
    juce::Rectangle<int> strip (double beats) const;
    void repaintNote (int event);
    void paintSystem (juce::Graphics&, int system, juce::Rectangle<float> clip) const;
    void paintNote (juce::Graphics&, int event) const;
    void paintSign (juce::Graphics&, const Sign&) const;

    const tkt::Riff* riff_ = nullptr;
    std::vector<Note> notes_;
    std::vector<Sign> signs_;
    int bars_ = 1, width_ = 800;
    float spacing_ = 12;
    double place_ = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TabStaff)
};

} // namespace ui
