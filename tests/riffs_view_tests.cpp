#include "Test.h"
#include <PluginProcessor.h>
#include <Window.h>

// The Riffs and the Mix view without a screen: hands and keys as JUCE would send them, and what comes out of it.

using juce::KeyPress;
using juce::Point;

namespace {

constexpr bool isInstrument = tkt::Engine::Mode::TKT_ENGINE_MODE == tkt::Engine::Mode::Instrument;
const std::string kind = isInstrument ? "instrument" : "effect";

/** Into the folder named by TKT_UI_PICTURES, for a person to look at. */
void picture (juce::Component& c, const std::string& name, float scale)
{
    const auto folder = juce::SystemStats::getEnvironmentVariable ("TKT_UI_PICTURES", {});
    if (folder.isEmpty()) return;
    const auto image = c.createComponentSnapshot (c.getLocalBounds(), false, scale, juce::SoftwareImageType());
    const auto file = juce::File (folder).getChildFile (name + ".png");
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat().writeImageToStream (image, out);
}

} // namespace

TEST ("views", "pictures")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    PluginProcessor p;
    ui::Window window (p, p.boards(), p.parts());
    window.show (ui::Window::View::Mix);
    window.setSize (ui::Window::width, ui::Window::height);
    picture (window, kind + "-mix", 2);
    if (! isInstrument) return;
    window.show (ui::Window::View::Riffs);
    picture (window, "riffs-none", 2);
    for (int i = 0; i < 3; ++i)
    {
        p.riffs().choose (i);
        window.riffs()->showBass (i == 2);
        window.riffs()->staff().setPlace (9.6);
        picture (window, "riffs-" + std::to_string (i), 2);
    }
}
