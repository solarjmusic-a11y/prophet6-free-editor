#include "NotePlayer.h"
#include <utility>
#ifdef __APPLE__
#include <pthread/qos.h>
#elif defined(_WIN32)
#include <windows.h>
#endif

namespace {
constexpr std::uint8_t kNoteOff = 0x80, kNoteOn = 0x90, kControl = 0xB0, kPressure = 0xD0, kBend = 0xE0;
constexpr std::uint8_t kPedal = 64, kAllNotesOff = 123;

void becomeUrgent() {
#ifdef __APPLE__
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#elif defined(_WIN32)
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
#endif
}
} // namespace

NotePlayer::NotePlayer(std::function<void(const Message&)> s) : send(std::move(s)), sender([this] { run(); }) {}

NotePlayer::~NotePlayer() {
    quit = true;
    wake.release();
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

void NotePlayer::releaseAll() { push({{}, Clock::now()}); }

void NotePlayer::push(const Item& item) {
    const auto at = written.load(std::memory_order_relaxed);
    if (at - taken.load(std::memory_order_acquire) == items.size()) {
        overflow = true; // a lost note-off would hang, so all notes are released instead
    } else {
        items[at % items.size()] = item;
        written.store(at + 1, std::memory_order_release);
    }
    wake.release();
}

void NotePlayer::run() {
    becomeUrgent();
    for (;;) {
        wake.acquire();
        for (;;) {
            if (quit) return releaseHeld();
            const auto at = taken.load(std::memory_order_relaxed);
            if (at == written.load(std::memory_order_acquire)) break;
            const Item item = items[at % items.size()];
            std::this_thread::sleep_until(item.when);
            taken.store(at + 1, std::memory_order_release);
            pass(item.message);
        }
        if (overflow.exchange(false)) releaseHeld();
    }
}

void NotePlayer::pass(const Message& m) {
    const auto kind = m[0] & 0xF0;
    if (kind == 0 || (kind == kControl && m[1] == kAllNotesOff)) return releaseHeld();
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
