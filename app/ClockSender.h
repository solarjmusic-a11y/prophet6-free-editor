#pragma once
#include "ClockSource.h"
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

// Sends MIDI clock from its own thread. There is one for all plugin instances, because two
// clocks would double the synth's tempo. One instance at a time leads it. If that one falls
// silent, for example because its track was frozen, the next to report takes over.
class ClockSender {
public:
    explicit ClockSender(std::function<void(std::uint8_t)> send);
    ~ClockSender();

    void turn(bool on);
    bool isOn() const { return on; }

    // For audio threads: never waits, never allocates. If another thread is at it, a report is skipped.
    void report(const void* instance, const HostTempo& host);
    void leave(const void* instance); // so that another instance can take over at once

private:
    using Clock = std::chrono::steady_clock;
    void run();
    bool tryLock() { return !busy.test_and_set(std::memory_order_acquire); }
    void unlock() { busy.clear(std::memory_order_release); }

    const std::function<void(std::uint8_t)> send;

    std::atomic_flag busy = ATOMIC_FLAG_INIT; // guards this group, for a few instructions at a time
    const void* leader = nullptr;
    HostTempo latest;
    Clock::time_point latestAt{};
    bool fresh = false;
    bool begins = false; // `latest` is the first report since the host began to play

    std::mutex mutex; // for sleeping while off; never used by audio threads
    std::condition_variable changed;
    std::atomic<bool> on{false};
    bool quit = false;
    unsigned timesOff = 0; // so that a quick switch off and on is not overlooked

    std::thread sender; // last, so it starts when everything else exists
};
