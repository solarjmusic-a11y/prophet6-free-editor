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

    // For the audio thread only, in the order of time. They never wait and never allocate.
    void play(const Message& message, Clock::time_point when);
    void clock(std::uint8_t status, Clock::time_point when); // MIDI clock, start or stop, from ourselves only
    void release(Clock::time_point when); // all held notes

    // From any thread: forgets what is waiting, releases all held notes and stops the clock.
    void releaseNow();

    // Whether the synth uses it for playing. Everything else could change the sound behind the
    // editor's back: above all NRPNs, of which hosts are known to repeat parts with the value 0.
    static bool isForPlaying(const Message& message);

private:
    struct Item {
        Message message{}; // status 0: release all
        Clock::time_point when;
    };
    void push(const Item& item);
    void wakeSender();
    void run();
    void pass(const Message& message);
    void releaseHeld();
    void silence(); // also stops the synth's sequencer

    const std::function<void(const Message&)> send;
    std::array<Item, 1024> items; // a ring: written at `written`, read at `taken`
    std::atomic<std::size_t> written{0}, taken{0};
    std::atomic<bool> dropAll{false}, quit{false};
    std::atomic<bool> asleep{false}; // so that the audio thread wakes the sender only if needed
    std::counting_semaphore<1 << 20> wake{0};

    // Sender thread only.
    std::bitset<128> held;
    bool pedal = false;
    bool started = false; // clock start was sent, but no stop yet

    std::thread sender; // last, so it starts when everything else exists
};
