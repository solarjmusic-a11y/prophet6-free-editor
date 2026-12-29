#pragma once
#include <array>
#include <atomic>
#include <bitset>
#include <chrono>
#include <cstdint>
#include <functional>
#include <semaphore>
#include <thread>

// Passes notes and playing controllers from the host's audio thread to the synth.
// It has its own thread, so notes never wait for the editor, which may be waiting
// for an answer from the synth. It also knows which notes are held, so that they
// can be released when the host stops.
class NotePlayer {
public:
    using Clock = std::chrono::steady_clock;
    using Message = std::array<std::uint8_t, 3>; // the channel is ignored: the synth has only one

    explicit NotePlayer(std::function<void(const Message&)> send);
    ~NotePlayer(); // releases held notes

    // For one thread at a time, normally the audio thread. They neither lock nor allocate.
    void play(const Message& message, Clock::time_point when); // in the order of time
    void releaseAll();

    // Whether the synth uses it for playing. Everything else could change the sound behind the
    // editor's back: above all NRPNs, of which hosts are known to repeat parts with the value 0.
    static bool isForPlaying(const Message& message);

private:
    struct Item {
        Message message{}; // status 0: release all
        Clock::time_point when;
    };
    void push(const Item& item);
    void run();
    void pass(const Message& message);
    void releaseHeld();

    const std::function<void(const Message&)> send;
    std::array<Item, 1024> items; // a ring: written at `written`, read at `taken`
    std::atomic<std::size_t> written{0}, taken{0};
    std::atomic<bool> overflow{false}, quit{false};
    std::counting_semaphore<1 << 30> wake{0};

    // Sender thread only.
    std::bitset<128> held;
    bool pedal = false;

    std::thread sender; // last, so it starts when everything else exists
};
