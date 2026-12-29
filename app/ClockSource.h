#pragma once
#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

// What a host says about its tempo and position.
struct HostTempo {
    double tempo = 0; // beats per minute; 0 if unknown
    bool playing = false;
    std::optional<double> beat; // position in the song
};

// Works out when to send which MIDI clock message: 24 ticks per beat, also while the host
// is stopped, because the synth's arpeggiator does not run without them. It keeps its own
// even time and lets the host's reports, which come at uneven times, only guide it.
// Holds the rules only: no threads, and the caller supplies the time.
class ClockSource {
public:
    using Time = std::chrono::steady_clock::time_point;
    static constexpr std::uint8_t kTick = 0xF8, kStart = 0xFA, kStop = 0xFC;

    void follow(const HostTempo& host, Time now);
    std::vector<std::uint8_t> due(Time now); // to be sent now
    std::optional<Time> next() const;        // when the next tick is due
    std::vector<std::uint8_t> finish();      // forgets everything; what must still be sent

private:
    double beatAt(Time time) const;
    void moveTo(double beat, Time now);

    double tempo = 0;
    Time since{};         // when the position was `beat`
    double beat = 0;
    long long tick = 0;   // the next one, counted from beat 0
    bool playing = false;
    bool startPending = false; // start is sent with the next tick on a beat, so that patterns begin on one
    bool started = false, stopPending = false;
};
