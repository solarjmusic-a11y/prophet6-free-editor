#include "ClockSource.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace {
constexpr double kOnBeat = 0.02;  // a host starting this little after a beat, in beats, means the beat
constexpr double kDrift = 0.25;   // a larger difference to the host's position, in beats, is a jump
constexpr double kGuiding = 0.5;  // seconds in which most of a smaller difference is made up for

double seconds(ClockSource::Time::duration d) { return std::chrono::duration<double>(d).count(); }
} // namespace

double ClockSource::beatAt(Time time) const { return beat + seconds(time - since) * tempo / 60; }

void ClockSource::moveTo(double newBeat, Time now) {
    if (const double past = newBeat - std::round(newBeat); past > 0 && past < kOnBeat) newBeat = std::round(newBeat);
    beat = newBeat;
    since = now;
    tick = std::llround(std::ceil(newBeat * 24 - 1e-6));
}

void ClockSource::follow(const HostTempo& host, Time now) {
    const double elapsed = std::min(seconds(now - since), 0.05); // so that a gap does not end in many ticks at once
    beat = beatAt(now); // the old tempo held until now
    since = now;
    if (host.tempo > 0) tempo = host.tempo;

    if (!host.playing) {
        playing = startPending = false;
        if (std::exchange(started, false)) stopPending = true;
        return;
    }
    if (!std::exchange(playing, true)) {
        moveTo(host.beat.value_or(0), now);
        startPending = true;
        return;
    }
    if (!host.beat) return;
    const double difference = *host.beat - beat, whole = std::round(difference), rest = difference - whole;
    if (std::abs(rest) > kDrift) {
        moveTo(*host.beat, now);
        startPending = true;
        return;
    }
    // By whole beats, as in a loop, the pattern goes on. The rest is made up for slowly, by
    // waiting a little more or less for the next tick, so no tick is ever lost or doubled.
    tick += std::llround(whole) * 24;
    beat += whole + rest * (1 - std::exp(-elapsed / kGuiding));
}

std::vector<std::uint8_t> ClockSource::due(Time now) {
    std::vector<std::uint8_t> messages;
    if (std::exchange(stopPending, false)) messages.push_back(kStop);
    if (tempo <= 0) return messages;
    for (const double at = beatAt(now) * 24 + 1e-6; static_cast<double>(tick) <= at; ++tick) {
        if (tick % 24 == 0 && std::exchange(startPending, false)) {
            started = true;
            messages.push_back(kStart);
        }
        messages.push_back(kTick);
    }
    return messages;
}

std::optional<ClockSource::Time> ClockSource::next() const {
    if (tempo <= 0) return std::nullopt;
    const double wait = (static_cast<double>(tick) / 24 - beat) * 60 / tempo;
    return since + std::chrono::duration_cast<Time::duration>(std::chrono::duration<double>(wait));
}

std::vector<std::uint8_t> ClockSource::finish() {
    const bool stop = started || stopPending;
    *this = {};
    return stop ? std::vector<std::uint8_t>{kStop} : std::vector<std::uint8_t>{};
}
