#pragma once
#include <juce_core/juce_core.h>
#include <tkt/RiffText.h>

/** Riffs as MIDI files, for a drag out of the window and for the disk. */
namespace ui::riffFiles {

/** "Murtuma.mid" */
juce::String nameOf (const tkt::Riff&);
/** False if it cannot be written there. */
bool save (const tkt::Riff&, const juce::File&);

/** Where files lie that are dragged out. Whoever takes one copies it, some only a while after the drop, so nothing is
    deleted right away: forDragging() and tidy() remove what is older than an hour. */
juce::File folder();
/** The riff's file there, or no file if it cannot be written. */
juce::File forDragging (const tkt::Riff&);
void tidy();

} // namespace ui::riffFiles
