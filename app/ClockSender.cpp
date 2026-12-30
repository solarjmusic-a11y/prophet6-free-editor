#include "ClockSender.h"
#include "Urgent.h"

using namespace std::chrono_literals;

namespace {
constexpr auto kLook = 2ms;      // how often to look for reports, and so the longest delay of a start
constexpr auto kTakeOver = 300ms; // without a report from the leader; longer than any usual audio block
constexpr auto kGone = 600ms;     // without any report: the host has stopped calling us
} // namespace

ClockSender::ClockSender(std::function<void(std::uint8_t)> s) : send(std::move(s)) {
    for (std::size_t i = 0; i < places.size(); ++i) places[i].stage = i;
    sender = std::thread([this] { run(); });
}

ClockSender::~ClockSender() {
    {
        const std::lock_guard lock(mutex);
        quit = true;
    }
    changed.notify_one();
    sender.join();
}

void ClockSender::turn(bool on) {
    {
        const std::lock_guard lock(mutex);
        if (isOn() != on) ++turns;
    }
    changed.notify_one();
}

void ClockSender::report(const void* instance, const HostTempo& host) {
    if (const unsigned now = turns; isOn(now)) push({instance, host, false, now, Clock::now()});
}

void ClockSender::leave(const void* instance) {
    if (const unsigned now = turns; isOn(now)) push({instance, {}, true, now, Clock::now()});
}

void ClockSender::push(const Report& report) {
    auto number = written.load(std::memory_order_relaxed);
    for (;;) {
        auto& place = places[number % places.size()];
        const auto stage = place.stage.load(std::memory_order_acquire);
        if (stage < number) return; // full
        if (stage > number) { // another thread was faster
            number = written.load(std::memory_order_relaxed);
        } else if (written.compare_exchange_weak(number, number + 1, std::memory_order_relaxed)) {
            place.report = report;
            place.stage.store(number + 1, std::memory_order_release);
            return;
        }
    }
}

const ClockSender::Report* ClockSender::front() {
    const auto& place = places[taken % places.size()];
    return place.stage.load(std::memory_order_acquire) == taken + 1 ? &place.report : nullptr;
}

void ClockSender::pop() {
    places[taken % places.size()].stage.store(taken + places.size(), std::memory_order_release);
    ++taken;
}

void ClockSender::run() {
    const Urgent urgent;
    ClockSource source;
    bool running = false; // the source has something to follow
    unsigned seen = 0;    // the value of `turns` we act on
    const void* leader = nullptr;
    HostTempo latest; // from the leader
    Clock::time_point latestAt{};
    const auto sendAll = [this](const std::vector<std::uint8_t>& messages) { for (const auto m : messages) send(m); };
    std::unique_lock lock(mutex);
    for (;;) {
        while (quit || seen != turns || !isOn(seen)) { // also after a quick switch off and on
            seen = turns;
            lock.unlock();
            sendAll(source.finish());
            running = false;
            leader = nullptr;
            latest = {};
            latestAt = {};
            lock.lock();
            if (quit) return;
            changed.wait(lock, [&] { return quit || seen != turns || isOn(seen); });
        }
        lock.unlock();

        bool fresh = false;
        bool begins = false; // `latest` is the first report since the host began to play
        for (const Report* next; (next = front()) != nullptr; pop()) {
            const auto r = *next;
            if (r.turns != seen) {
                if (static_cast<int>(r.turns - seen) > 0) break; // we have yet to switch
                continue;
            }
            if (r.leaves) {
                if (leader == r.instance) leader = nullptr;
                continue;
            }
            if (leader != nullptr && leader != r.instance && r.at - latestAt <= kTakeOver) continue;
            leader = r.instance;
            // Hosts may ask for several blocks at once. The one with which playing begins must not be missed.
            if (fresh && begins && r.host.playing) continue;
            begins = r.host.playing && (!latest.playing || r.at - latestAt > kGone);
            latest = r.host;
            latestAt = r.at;
            fresh = true;
        }

        const auto now = Clock::now();
        if (fresh && now - latestAt < kGone) {
            if (begins) source.follow({latest.tempo, false, {}}, latestAt); // we may have been too late to see the stop
            source.follow(latest, latestAt);
            running = true;
        } else if (running && now - latestAt > kGone) {
            sendAll(source.finish());
            running = false;
        }
        sendAll(source.due(now));
        auto until = now + kLook;
        if (const auto tick = source.next()) until = std::min(until, *tick);

        lock.lock();
        changed.wait_until(lock, until, [&] { return quit || seen != turns; });
    }
}
