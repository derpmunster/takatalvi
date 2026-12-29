#include "HostWindow.h"
#include <malloc.h>

// Linux: FL Studio does not run here, so only the sound, the notes and the saving are tested.
namespace window {
bool available() { return false; }
void start() {}
void pump (double) {}
void turn (const std::function<void()>& f) { f(); }
void* openFrame (int, int) { return nullptr; }
void fitFrame (void*, Size) {}
void closeFrame (void*) {}
int childrenOf (void*) { return 0; }
bool isInside (void*, void*) { return false; }
Size sizeOf (void*) { return {}; }
void positionOf (void*, void*, int&, int&) {}
void mouse (void*, Mouse, int, int) {}
std::vector<std::uint32_t> picture (void*, int&) { return {}; }
void giveKeys (void*) {}
bool hasKeys (void*) { return true; }
int handles() { return 0; }
std::size_t memory() { return mallinfo2().uordblks; }
void explainMemory() {}
}
