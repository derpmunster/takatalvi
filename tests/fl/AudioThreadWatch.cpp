#include "AudioThreadWatch.h"
#include <atomic>

static std::atomic<int> allocationCount { 0 }, lockCount { 0 };
int AudioThreadWatch::allocations() noexcept { return allocationCount; }
int AudioThreadWatch::locks() noexcept { return lockCount; }

#if defined(__GLIBC__) && ! defined(__SANITIZE_THREAD__) && ! defined(__SANITIZE_ADDRESS__) // which bring a malloc of their own
 #include <cstddef>
 #include <dlfcn.h>
 #include <pthread.h>

static thread_local bool armed = false;

AudioThreadWatch::AudioThreadWatch() noexcept { armed = true; }
AudioThreadWatch::~AudioThreadWatch() { armed = false; }
bool AudioThreadWatch::works() noexcept { return true; }

using Lock = int (*) (pthread_mutex_t*);
static std::atomic<Lock> realLock { nullptr };

extern "C"
{
    void* __libc_malloc (std::size_t);
    void* __libc_calloc (std::size_t, std::size_t);
    void* __libc_realloc (void*, std::size_t);
    void __libc_free (void*);

    void* malloc (std::size_t n) noexcept { if (armed) ++allocationCount; return __libc_malloc (n); }
    void* calloc (std::size_t a, std::size_t b) noexcept { if (armed) ++allocationCount; return __libc_calloc (a, b); }
    void* realloc (void* p, std::size_t n) noexcept { if (armed) ++allocationCount; return __libc_realloc (p, n); }
    void free (void* p) noexcept { if (armed && p != nullptr) ++allocationCount; __libc_free (p); }

    int pthread_mutex_lock (pthread_mutex_t* m) noexcept
    {
        if (armed) ++lockCount;
        auto real = realLock.load (std::memory_order_relaxed);
        if (real == nullptr)
            realLock = real = reinterpret_cast<Lock> (dlsym (RTLD_NEXT, "pthread_mutex_lock"));
        return real (m);
    }
}
#else
AudioThreadWatch::AudioThreadWatch() noexcept {}
AudioThreadWatch::~AudioThreadWatch() {}
bool AudioThreadWatch::works() noexcept { return false; }
#endif
