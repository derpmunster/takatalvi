#pragma once
/** Counts what may not happen on the audio thread: allocations and locks. Works on Linux, where a program
    can stand in for the C library, also inside the plugin that it loads. Elsewhere it counts nothing. */
class AudioThreadWatch
{
public:
    AudioThreadWatch() noexcept;
    ~AudioThreadWatch();
    static bool works() noexcept;
    static int allocations() noexcept; ///< in all, on every thread that had a watch
    static int locks() noexcept;
};
