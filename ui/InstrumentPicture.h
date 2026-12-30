#pragma once
#include "Instrument.h"
#include <memory>

namespace ui {

/** How an instrument looks: an engraving in frost. White lines on night, as on an old bank note. There is no grey, only
    lines that swell where the light falls and thin out where it does not, and each material has its own way of running.

    This is the whole look, without the strings. It is worked out once from the geometry, which takes some tens of
    milliseconds, and then drawn at any size. Another look replaces this file and its .cpp. */
class InstrumentPicture
{
public:
    explicit InstrumentPicture (const Instrument&);

    /** In the instrument's millimetres. */
    void draw (juce::Graphics&) const;
    juce::Rectangle<float> bounds() const;

    static inline const juce::Colour ink { 0xffdce8f6 }, night { 0xff080c17 };

    struct Mark
    {
        juce::Path path;
        juce::Colour colour;
        float width = 0;                        ///< a line of this width, or 0 for a filled shape
        std::shared_ptr<const juce::Path> within {}; ///< seen only in here, or everywhere
    };

private:
    std::vector<Mark> marks_;
};

} // namespace ui
