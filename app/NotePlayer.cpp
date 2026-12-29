#include "NotePlayer.h"
#include "ClockSource.h"
#include <utility>
#ifdef __APPLE__
#include <pthread/qos.h>
#elif defined(_WIN32)
#include <windows.h>
#include <timeapi.h>
#endif

namespace {
constexpr std::uint8_t kNoteOff = 0x80, kNoteOn = 0x90, kControl = 0xB0, kPressure = 0xD0, kBend = 0xE0;
constexpr std::uint8_t kPedal = 64, kAllNotesOff = 123;

// Makes the current thread wake up on time.
struct Urgent {
#ifdef __APPLE__
    Urgent() { pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0); }
#elif defined(_WIN32)
    Urgent() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        timeBeginPeriod(1); // else Windows rounds waits up to about 16 ms
    }
    ~Urgent() { timeEndPeriod(1); }
#endif
};
} // namespace

NotePlayer::NotePlayer(std::function<void(const Message&)> s) : send(std::move(s)), sender([this] { run(); }) {}

NotePlayer::~NotePlayer() {
    quit = true;
    wakeSender();
    sender.join();
}

bool NotePlayer::isForPlaying(const Message& m) {
    switch (m[0] & 0xF0) {
        case kNoteOff: case kNoteOn: case kPressure: case kBend: return true;
        case kControl: // mod wheel, foot controller, damper pedal, brightness
            return m[1] == 1 || m[1] == 4 || m[1] == kPedal || m[1] == 74 || m[1] == kAllNotesOff;
        default: return false;
    }
}

void NotePlayer::play(const Message& message, Clock::time_point when) {
    if (isForPlaying(message)) push({message, when});
}

void NotePlayer::clock(std::uint8_t status, Clock::time_point when) { push({{status, 0, 0}, when}); }

void NotePlayer::release(Clock::time_point when) { push({{}, when}); }

void NotePlayer::releaseNow() {
    dropAll = true;
    wakeSender();
}

void NotePlayer::push(const Item& item) {
    const auto at = written.load(std::memory_order_relaxed);
    if (at - taken.load(std::memory_order_acquire) == items.size()) {
        dropAll = true; // a lost note-off would hang, so start again with no notes at all
    } else {
        items[at % items.size()] = item;
        written.store(at + 1);
    }
    wakeSender();
}

void NotePlayer::wakeSender() {
    if (asleep.exchange(false)) wake.release();
}

void NotePlayer::run() {
    [[maybe_unused]] const Urgent urgent;
    for (;;) {
        if (quit) return silence();
        if (dropAll.exchange(false)) {
            taken = written.load();
            silence();
        }
        const auto at = taken.load();
        if (at == written.load()) {
            asleep = true; // announced before looking once more, so nothing is missed
            if (at == written.load() && !quit && !dropAll) wake.acquire();
            asleep = false;
            continue;
        }
        const Item item = items[at % items.size()];
        std::this_thread::sleep_until(item.when);
        if (quit || dropAll) continue;
        taken = at + 1;
        pass(item.message);
    }
}

void NotePlayer::pass(const Message& m) {
    const auto kind = m[0] & 0xF0;
    if (kind == 0 || (kind == kControl && m[1] == kAllNotesOff)) return releaseHeld();
    if (kind == 0xF0) {
        if (m[0] == ClockSource::kStart) started = true;
        if (m[0] == ClockSource::kStop) started = false;
        return send(m);
    }
    const std::size_t key = m[1] & 0x7F;
    if (kind == kNoteOn && m[2] > 0) held.set(key);
    else if (kind == kNoteOn || kind == kNoteOff) held.reset(key);
    else if (kind == kControl && m[1] == kPedal) pedal = m[2] >= 64;
    send(m);
}

void NotePlayer::releaseHeld() {
    for (std::size_t key = 0; key < held.size(); ++key)
        if (held.test(key)) send({kNoteOff, static_cast<std::uint8_t>(key), 0});
    held.reset();
    if (std::exchange(pedal, false)) send({kControl, kPedal, 0});
}

void NotePlayer::silence() {
    releaseHeld();
    if (std::exchange(started, false)) send({ClockSource::kStop, 0, 0});
}
