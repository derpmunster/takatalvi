#include "MixView.h"

namespace ui {

MixView::MixView (juce::AudioProcessor& p, const Parts&)
{
    setOpaque (true);
    setTitle ("Mix");
    const auto find = [&p] (const char* id) -> juce::RangedAudioParameter*
    {
        for (auto* each : p.getParameters())
            if (auto* own = dynamic_cast<juce::RangedAudioParameter*> (each); own != nullptr && own->paramID == id) return own;
        return nullptr;
    };
    using Row = std::vector<std::pair<const char*, const char*>>;
    for (const auto& [name, row] : std::vector<std::pair<const char*, Row>> {
             { "Hand", { { "palm_depth", "Palm mute" }, { "pick_position", "Pick place" } } },
             { "Gate", { { "gate_threshold", "Threshold" }, { "gate_release", "Release" } } },
             { "Amp", { { "amp_drive", "Drive" }, { "amp_tight", "Tight" }, { "amp_low", "Low" }, { "amp_mid", "Mid" }, { "amp_high", "High" }, { "amp_level", "Level" } } },
             { "Cabinet", { { "cab_position", "Position" }, { "cab_distance", "Distance" } } },
             { "Guitars", { { "guitar_level", "Level, dB" }, { "guitar_width", "Width" } } },
             { "Bass", { { "bass_level", "Level, dB" }, { "bass_drive", "Drive" }, { "bass_low", "Low part" }, { "bass_high", "High part" }, { "bass_tone", "Tone" } } },
             { "Master", { { "input_gain", "Input, dB" }, { "master_amount", "Amount" } } } })
    {
        Group group { name, {}, {} };
        for (const auto& [id, label] : row)
            if (auto* parameter = find (id))
            {
                group.knobs.push_back (std::make_unique<Knob> (*parameter, label, juce::String (name) + " " + label, 13.0f));
                addAndMakeVisible (*group.knobs.back());
            }
        if (! group.knobs.empty()) groups_.push_back (std::move (group));
    }
}

void MixView::resized()
{
    constexpr int cellW = 82, cellH = 74, pad = 16, title = 34, gap = 16;
    int x = 24, y = 24;
    for (auto& g : groups_)
    {
        const int w = static_cast<int> (g.knobs.size()) * cellW + 2 * pad;
        if (x + w > getWidth() - 24) { x = 24; y += cellH + title + pad + gap; }
        g.area = { x, y, w, cellH + title + pad };
        for (std::size_t i = 0; i < g.knobs.size(); ++i)
            g.knobs[i]->setBounds (x + pad + static_cast<int> (i) * cellW, y + title, cellW, cellH);
        x += w + gap;
    }
}

void MixView::paint (juce::Graphics& g)
{
    g.fillAll (colours::night);
    for (const auto& group : groups_)
    {
        const auto r = group.area.toFloat();
        g.setColour (colours::dusk);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (colours::line);
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
        write (g, group.name, r.withHeight (32.0f).withTrimmedLeft (16.0f), font (14.0f, true), colours::soft);
    }
}

} // namespace ui
