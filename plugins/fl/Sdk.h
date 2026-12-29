#pragma once
// JUCE and Image-Line's SDK, in the one order that works. On a Mac the SDK defines BOOL, DWORD and HWND
// as macros, so it comes last. On Windows it needs the system's headers before it.
#if defined(_WIN32)
 #include <windows.h>
 #include <mmsystem.h>
 #include <mmreg.h>
 #undef small
#endif
#include <PluginProcessor.h>
#include <fp_plugclass.h>
