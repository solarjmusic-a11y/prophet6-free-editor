#pragma once
#ifdef __APPLE__
#include <pthread/qos.h>
#elif defined(_WIN32)
#include <windows.h>
#include <timeapi.h>
#endif

// While it exists, the current thread wakes up on time. For threads that send notes or clock.
struct Urgent {
#ifdef __APPLE__
    Urgent() { pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0); }
#elif defined(_WIN32)
    Urgent() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        timeBeginPeriod(1); // else Windows rounds waits up to about 16 ms
    }
    ~Urgent() { timeEndPeriod(1); }
#endif
};
