#include "ClockSender.h"
#include "Urgent.h"

using namespace std::chrono_literals;

namespace {
constexpr auto kLook = 2ms;      // how often to look for reports, and so the longest delay of a start
constexpr auto kTakeOver = 300ms; // without a report from the leader; longer than any usual audio block
constexpr auto kGone = 600ms;     // without any report: the host has stopped calling us
} // namespace

ClockSender::ClockSender(std::function<void(std::uint8_t)> s) : send(std::move(s)), sender([this] { run(); }) {}

ClockSender::~ClockSender() {
    {
        const std::lock_guard lock(mutex);
        quit = true;
    }
    changed.notify_one();
    sender.join();
}

void ClockSender::turn(bool newOn) {
    {
        const std::lock_guard lock(mutex);
        if (newOn && !on) { // nothing from before counts
            while (!tryLock()) std::this_thread::yield();
            leader = nullptr;
            latest = {};
            latestAt = {};
            fresh = begins = false;
            unlock();
        }
        if (!newOn && on) ++timesOff;
        on = newOn;
    }
    changed.notify_one();
}

void ClockSender::report(const void* instance, const HostTempo& host) {
    if (!tryLock()) return;
    if (!on) return unlock(); // asked only now, so that turn() can clear what came before
    const auto now = Clock::now();
    if (leader == nullptr || leader == instance || now - latestAt > kTakeOver) {
        leader = instance;
        // Hosts may ask for several blocks at once. The one with which playing begins must not be missed.
        if (!(fresh && begins && host.playing)) {
            begins = host.playing && (!latest.playing || now - latestAt > kGone);
            latest = host;
            latestAt = now;
            fresh = true;
        }
    }
    unlock();
}

void ClockSender::leave(const void* instance) {
    if (!tryLock()) return; // then the others take over a little later
    if (leader == instance) leader = nullptr;
    unlock();
}

void ClockSender::run() {
    const Urgent urgent;
    ClockSource source;
    bool running = false; // the source has something to follow
    unsigned seenOff = 0;
    const auto sendAll = [this](const std::vector<std::uint8_t>& messages) { for (const auto m : messages) send(m); };
    std::unique_lock lock(mutex);
    for (;;) {
        while (quit || !on || seenOff != timesOff) {
            seenOff = timesOff;
            lock.unlock();
            sendAll(source.finish());
            running = false;
            lock.lock();
            if (quit) return;
            changed.wait(lock, [this] { return quit || on; });
        }
        lock.unlock();

        std::optional<HostTempo> report;
        Clock::time_point at;
        bool restarts = false;
        while (!tryLock()) std::this_thread::yield();
        if (std::exchange(fresh, false)) report = latest;
        at = latestAt;
        restarts = begins;
        unlock();

        const auto now = Clock::now();
        if (report && now - at < kGone) {
            if (restarts) source.follow({report->tempo, false, {}}, at); // we may have been too late to see the stop
            source.follow(*report, at);
            running = true;
        } else if (running && now - at > kGone) {
            sendAll(source.finish());
            running = false;
        }
        sendAll(source.due(now));
        auto until = now + kLook;
        if (const auto tick = source.next()) until = std::min(until, *tick);

        lock.lock();
        changed.wait_until(lock, until, [&] { return quit || !on || seenOff != timesOff; });
    }
}
