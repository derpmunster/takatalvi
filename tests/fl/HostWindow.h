#pragma once
#include <cstdint>
#include <cstddef>
#include <functional>
#include <vector>

/** The part of the stand-in FL Studio that differs between systems: its window, and what lies in it. */
namespace window {

struct Size { int width = 0, height = 0; };
enum class Mouse { Down, Drag, Up, RightDown, RightUp };

/** False on a system without windows here; then no test opens one. */
bool available();
void start();
void pump (double seconds);
/** Does it as FL does, in one turn of its event loop: on a Mac, what the system lent out is given back after it. */
void turn (const std::function<void()>&);

/** The frame that FL gives a plugin to put its window in. */
void* openFrame (int width, int height);
/** FL fits its own window to the plugin's. */
void fitFrame (void* frame, Size);
void closeFrame (void* frame);
int childrenOf (void* frame);
bool isInside (void* child, void* frame);
/** In the plugin's own units: pixels on Windows, points on a Mac. */
Size sizeOf (void* child);
/** From the frame's top left corner. */
void positionOf (void* child, void* frame, int& x, int& y);
void mouse (void* child, Mouse, int x, int y);
/** The keyboard belongs to FL: its space bar plays the song. These give it the keys and say if it still has them. */
void giveKeys (void* frame);
bool hasKeys (void* frame);
/** What stands on the screen, one number a pixel. */
std::vector<std::uint32_t> picture (void* child, int& width);

/** Windows' own count of handles in use, or 0 where there is none. */
int handles();
/** Bytes of memory that belong to this program. */
std::size_t memory();
/** Prints what the memory holds, where the system can tell. */
void explainMemory();

} // namespace window
