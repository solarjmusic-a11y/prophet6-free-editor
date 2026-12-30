#pragma once
#ifdef __APPLE__
#include <dispatch/dispatch.h>
#else
#include <semaphore>
#endif

// Lets the audio thread wake another one, without waiting or allocating.
class Wake {
public:
#ifdef __APPLE__
    // Not std::counting_semaphore: Apple's looks for the signal at growing intervals,
    // so a note after 100 ms of silence came up to 60 ms late.
    Wake() = default;
    ~Wake() { dispatch_release(semaphore); }
    Wake(const Wake&) = delete;
    Wake& operator=(const Wake&) = delete;
    void signal() { dispatch_semaphore_signal(semaphore); }
    void wait() { dispatch_semaphore_wait(semaphore, DISPATCH_TIME_FOREVER); }

private:
    const dispatch_semaphore_t semaphore = dispatch_semaphore_create(0);
#else
    void signal() { semaphore.release(); }
    void wait() { semaphore.acquire(); }

private:
    std::counting_semaphore<1 << 20> semaphore{0};
#endif
};
