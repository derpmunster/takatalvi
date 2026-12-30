#include "RiffFiles.h"
#include <tkt/RiffMidi.h>

namespace ui::riffFiles {

juce::String nameOf (const tkt::Riff& r)
{
    const auto name = juce::File::createLegalFileName (juce::String::fromUTF8 (r.name.data(), static_cast<int> (r.name.size()))).trim();
    return (name.isEmpty() ? juce::String ("Riff") : name) + ".mid";
}

bool save (const tkt::Riff& r, const juce::File& f)
{
    const auto bytes = tkt::writeMidiFile (tkt::riffToMidi (r));
    return f.replaceWithData (bytes.data(), bytes.size());
}

juce::File folder() { return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tkt-riffs"); }

juce::File forDragging (const tkt::Riff& r)
{
    tidy();
    const auto file = folder().getChildFile (nameOf (r));
    return folder().createDirectory().wasOk() && save (r, file) ? file : juce::File();
}

void tidy()
{
    const auto old = juce::Time::getCurrentTime() - juce::RelativeTime::hours (1);
    for (const auto& f : folder().findChildFiles (juce::File::findFiles, false, "*.mid"))
        if (f.getLastModificationTime() < old) f.deleteFile();
}

} // namespace ui::riffFiles
