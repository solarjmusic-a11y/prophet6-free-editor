#include "ClockSource.h"
#include <algorithm>
#include <cmath>
#include <utility>

BlockTimer::Clock::time_point BlockTimer::start(Clock::time_point now, double seconds) {
    using namespace std::chrono_literals;
    auto start = now;
    if (expected) {
        const auto late = now - *expected;
        if (late > -30ms && late < 30ms) start = *expected + late / 10; // else the host paused
    }
    expected = start + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
    return start;
}

bool ClockSource::isBeat(double beat) { return std::llround(beat * 24) % 24 == 0; }

bool ClockSource::stop() {
    const bool tell = started;
    *this = {};
    return tell;
}

bool ClockSource::follow(const Host& host) {
    if (!host.playing) {
        playing = startPending = false;
        return std::exchange(started, false);
    }
    const double now = host.beat.value_or(position);
    const double wanted = std::max(0.0, std::ceil(now * 24 - 1e-6) / 24 - now); // to the next tick
    // A small difference is rounding or a tempo change: shift the next tick, but never lose or double one.
    double shift = wanted - untilTick;
    shift -= std::round(shift / kTickLength) * kTickLength;
    const bool small = std::abs(shift) < kTickLength / 4;

    if (!playing) {
        playing = startPending = true;
        untilTick = wanted;
    } else {
        untilTick = small ? std::max(0.0, untilTick + shift) : wanted;
        const double jump = now - position;
        if (std::abs(jump - std::round(jump)) > kTickLength / 4) startPending = true; // not by whole beats, as a loop would
    }
    position = now;
    return false;
}
