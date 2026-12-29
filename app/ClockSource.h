#pragma once
#include <chrono>
#include <cstdint>
#include <optional>

// Evens out the times at which the host calls us, which vary by some milliseconds
// although the audio itself runs steadily. Without this the synth's tempo would wobble.
class BlockTimer {
public:
    using Clock = std::chrono::steady_clock;
    Clock::time_point start(Clock::time_point now, double seconds); // of a block of this length

private:
    std::optional<Clock::time_point> expected;
};

// Turns the host's tempo and position into MIDI clock: 24 ticks per beat, also while
// the host is stopped, because the synth's arpeggiator does not run without them.
class ClockSource {
public:
    static constexpr std::uint8_t kTick = 0xF8, kStart = 0xFA, kStop = 0xFC;
    struct Host {
        double tempo = 0; // beats per minute; 0 if unknown
        bool playing = false;
        std::optional<double> beat; // position in the song
    };

    // Calls emit(seconds from the start of the block, status) for one block, in order of time.
    template <typename Emit>
    void advance(const Host& host, double seconds, Emit emit) {
        if (!(host.tempo > 0) || !(seconds > 0)) return;
        if (follow(host)) emit(0.0, kStop);
        const double beats = seconds * host.tempo / 60;
        double at = untilTick;
        for (; at < beats - 1e-9; at += kTickLength) {
            const double when = at / host.tempo * 60;
            if (startPending && isBeat(position + at)) { // so that the synth's patterns begin on a beat
                startPending = false;
                started = true;
                emit(when, kStart);
            }
            emit(when, kTick);
        }
        untilTick = at - beats;
        position += beats;
    }

    bool stop(); // forgets everything; true if the synth must be told to stop

private:
    static constexpr double kTickLength = 1.0 / 24;
    static bool isBeat(double beat);
    bool follow(const Host& host); // true if the host has just stopped

    double position = 0;  // of the next block, in beats
    double untilTick = 0; // from there to the next tick, in beats
    bool playing = false, startPending = false, started = false;
};
