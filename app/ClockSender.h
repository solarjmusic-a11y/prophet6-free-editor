#pragma once
#include "ClockSource.h"
#include <array>
#include <atomic>
#include <chrono>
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
    bool isOn() const { return isOn(turns); }

    // For audio threads: never waits, never allocates.
    void report(const void* instance, const HostTempo& host);
    void leave(const void* instance); // so that another instance can take over at once

private:
    using Clock = std::chrono::steady_clock;
    struct Report {
        const void* instance = nullptr;
        HostTempo host;
        bool leaves = false;
        unsigned turns = 0; // when it was made, as those from before switching off do not count
        Clock::time_point at;
    };
    static bool isOn(unsigned turns) { return turns % 2 == 1; }
    void push(const Report& report);
    const Report* front(); // null if there is none
    void pop();
    void run();

    const std::function<void(std::uint8_t)> send;

    // A queue from any number of audio threads to the sender. A place is free for the report with
    // number n when its stage is n, and holds that report when it is n + 1. If the queue is full,
    // because the sender was held up for long, new reports are lost.
    struct Place {
        std::atomic<std::size_t> stage;
        Report report;
    };
    std::array<Place, 1024> places;
    std::atomic<std::size_t> written{0};
    std::size_t taken = 0; // sender thread only

    std::atomic<unsigned> turns{0}; // times switched on or off
    std::mutex mutex; // for sleeping while off; never used by audio threads
    std::condition_variable changed;
    bool quit = false;

    std::thread sender; // last, so it starts when everything else exists
};
