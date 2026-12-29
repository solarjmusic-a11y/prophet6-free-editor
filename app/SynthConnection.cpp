#include "SynthConnection.h"
#include <algorithm>
#include <chrono>
#include <thread>

using namespace std::chrono_literals;

namespace {
constexpr auto kReplyTimeout = 1500ms; // a dump takes about 0.4 s over a DIN cable
constexpr unsigned kReported = 1u << 16; // a channel hint: the synth says so itself
constexpr auto kSettle = 20ms;         // after a parameter change
constexpr auto kDumpSettle = 500ms;    // after sending a whole program

libremidi::observer makeObserver() {
    libremidi::observer_configuration c;
    c.track_hardware = true;
    c.track_virtual = true;
    c.notify_in_constructor = false;
    return libremidi::observer{c};
}

std::string nameOf(const libremidi::port_information& p) {
    return p.display_name.empty() ? p.port_name : p.display_name;
}

template <typename Ports>
auto findPort(const Ports& ports, const std::string& name) -> std::optional<typename Ports::value_type> {
    for (const auto& p : ports)
        if (nameOf(p) == name) return p;
    return std::nullopt;
}
} // namespace

PortNames listPorts() {
    const auto observer = makeObserver();
    PortNames names;
    for (const auto& p : observer.get_input_ports()) names.inputs.push_back(nameOf(p));
    for (const auto& p : observer.get_output_ports()) names.outputs.push_back(nameOf(p));
    return names;
}

std::string SynthConnection::open(const std::string& input, const std::string& output) {
    inputName = input;
    outputName = output;
    close(); // releases held notes on the old port and channel
    {
        const std::lock_guard lock(outMutex);
        known = false;
        held.reset();
        pedal = false;
        channel = 0;
    }
    listenTo = 0;
    needsSync = false;
    reopened = 0;
    return openPorts();
}

// Looks the ports up by name each time, because a synth that was unplugged and
// plugged in again comes back as a new device.
std::string SynthConnection::openPorts() {
    close();
    const auto observer = makeObserver();
    const auto inPort = findPort(observer.get_input_ports(), inputName);
    const auto outPort = findPort(observer.get_output_ports(), outputName);
    if (!inPort || !outPort) return "The MIDI port is no longer there. Is the synth switched on and plugged in?";

    decoders = {};
    strangers = 0;
    libremidi::input_configuration config;
    config.on_message = [this](const libremidi::message& m) { received(m); };
    config.ignore_sysex = false;
    in = std::make_unique<libremidi::midi_in>(config);
    auto newOut = std::make_unique<libremidi::midi_out>();
    const bool failed = in->open_port(*inPort).is_set() || newOut->open_port(*outPort).is_set();
    if (failed) {
        in.reset();
        return "Could not open the MIDI ports. Another program may be using them.";
    }
    const std::lock_guard lock(outMutex);
    out = std::move(newOut);
    releaseHeld(); // again, since the port may have been dead when it was closed
    held.reset();
    pedal = false;
    return {};
}

bool SynthConnection::portsPresent() const {
    const auto observer = makeObserver();
    return findPort(observer.get_input_ports(), inputName) && findPort(observer.get_output_ports(), outputName);
}

void SynthConnection::close() {
    bank = -1;
    in.reset(); // first, so no message arrives while the rest goes away
    const std::lock_guard lock(outMutex);
    releaseHeld();
    out.reset();
}

std::optional<p6::Message> SynthConnection::identify() {
    auto m = request(p6::makeDeviceInquiry(),
                     [](const p6::Message& r) { return r.type == p6::MessageType::InquiryReply; });
    if (m) {
        const bool one = m->channel >= 0 && m->channel < 16;
        listenTo = one ? m->channel : -1;
        const std::lock_guard lock(outMutex);
        if (known && channel != (one ? m->channel : 0)) {
            releaseHeld(); // on the old channel
            held.reset();
            pedal = false;
        }
        channel = one ? m->channel : 0;
        known = true;
    }
    return m;
}

bool SynthConnection::channelChanged(unsigned hints) {
    const int before = listenTo;
    if (!identify()) return false;
    const bool changed = listenTo != before;
    if (changed) strangers = 0;
    else strangers |= hints;
    return changed;
}

std::optional<p6::Bytes> SynthConnection::requestGlobals() {
    const auto m = request(p6::makeGlobalsRequest(),
                           [](const p6::Message& r) { return r.type == p6::MessageType::GlobalsDump; });
    if (m) return m->globals;
    return std::nullopt;
}

void SynthConnection::play(const std::array<std::uint8_t, 3>& m) {
    const std::lock_guard lock(outMutex);
    if (!known || out == nullptr) return;
    const int kind = m[0] & 0xF0;
    if (kind == 0xF0) return sendNow({m[0]}); // clock has no channel
    if (kind == 0x90 && m[2] > 0) held.set(m[1] & 0x7F);
    else if (kind == 0x90 || kind == 0x80) held.reset(m[1] & 0x7F);
    else if (kind == 0xB0 && m[1] == 64) pedal = m[2] >= 64;
    p6::Bytes bytes{static_cast<std::uint8_t>(kind | channel), m[1], m[2]};
    if (kind == 0xD0) bytes.pop_back(); // channel pressure has one value
    sendNow(bytes);
}

void SynthConnection::releaseHeld() {
    for (std::size_t key = 0; key < held.size(); ++key)
        if (held.test(key)) sendNow({static_cast<std::uint8_t>(0x80 | channel), static_cast<std::uint8_t>(key), 0});
    if (pedal) sendNow({static_cast<std::uint8_t>(0xB0 | channel), 64, 0});
}

void SynthConnection::sendParameter(p6::ParameterChange change) {
    for (const auto cc : p6::encodeNrpn(change))
        send({static_cast<std::uint8_t>(0xB0 | channel), cc.controller, cc.value});
}

void SynthConnection::setParameter(p6::ParameterChange change) {
    sendParameter(change);
    std::this_thread::sleep_for(kSettle);
}

std::optional<p6::Program> SynthConnection::requestEditBuffer() {
    const auto m = request(p6::makeEditBufferRequest(),
                           [](const p6::Message& r) { return r.type == p6::MessageType::EditBufferDump; });
    if (m) return m->program;
    return std::nullopt;
}

std::optional<p6::Program> SynthConnection::requestProgram(p6::Slot slot) {
    const auto m = request(p6::makeProgramRequest(slot), [slot](const p6::Message& r) {
        return r.type == p6::MessageType::ProgramDump && r.slot == slot;
    });
    if (m) return m->program;
    return std::nullopt;
}

void SynthConnection::selectProgram(p6::Slot slot) {
    if (!slot.valid()) return;
    const int ch = channel;
    bank = -1; // until the synth names one, as it may not have followed
    send({static_cast<std::uint8_t>(0xB0 | ch), p6::kBankSelect, static_cast<std::uint8_t>(slot.bank)});
    send({static_cast<std::uint8_t>(0xC0 | ch), static_cast<std::uint8_t>(slot.program)});
}

void SynthConnection::sendEditBuffer(const p6::Program& program) {
    send(p6::makeEditBufferDump(program));
    std::this_thread::sleep_for(kDumpSettle);
}

std::optional<p6::Message> SynthConnection::request(const p6::Bytes& message, Filter wanted) {
    if ((needsSync || !isOpen()) && !resync()) return std::nullopt;
    auto result = exchange(message, std::move(wanted));
    needsSync = !result;
    return result;
}

// Dumps carry no request number, so a late answer looks just like the answer to
// the next request. Replies arrive in order: once the synth answers an inquiry,
// everything older has arrived too and has been ignored. If even that fails,
// reopen the ports once, in case the synth was unplugged and plugged in again.
bool SynthConnection::resync() {
    const auto ask = [this] {
        return exchange(p6::makeDeviceInquiry(), [](const p6::Message& r) {
            return r.type == p6::MessageType::InquiryReply; }).has_value();
    };
    if (!ask()) {
        ++reopened;
        if (!openPorts().empty() || !ask()) return false;
    }
    needsSync = false;
    return true;
}

std::optional<p6::Message> SynthConnection::exchange(const p6::Bytes& message, Filter wanted) {
    if (!isOpen()) return std::nullopt;
    std::unique_lock lock(mutex);
    reply.reset();
    filter = std::move(wanted);
    lock.unlock();
    send(message);
    lock.lock();
    arrived.wait_for(lock, kReplyTimeout, [this] { return reply.has_value(); });
    filter = nullptr;
    return std::exchange(reply, std::nullopt);
}

void SynthConnection::send(const p6::Bytes& message) {
    const std::lock_guard lock(outMutex);
    sendNow(message);
}

void SynthConnection::sendNow(const p6::Bytes& message) {
    if (out != nullptr && !message.empty()) out->send_message(message.data(), message.size());
}

void SynthConnection::received(const libremidi::message& m) {
    if (m.bytes.empty()) return;
    const int kind = m.bytes[0] & 0xF0, from = m.bytes[0] & 0x0F;
    if (kind != 0xF0) {
        const int listening = listenTo;
        const unsigned bit = 1u << from;
        // A synth set to all channels sends on the first one.
        if (from != std::max(listening, 0) && (strangers & bit) == 0 && notify) notify({.channelHints = bit});
        if (listening >= 0 && listening != from) return;
    }
    if (kind == 0xB0 || kind == 0xC0) {
        auto& decoder = decoders[static_cast<std::size_t>(from)];
        SynthEvent event;
        if (kind == 0xC0) {
            event.programChanged = true;
            event.program = m.bytes.size() > 1 ? m.bytes[1] : -1;
            const p6::Slot slot{bank, event.program};
            if (slot.valid()) event.slot = slot;
        } else {
            if (m.bytes.size() != 3) return;
            if (m.bytes[1] == p6::kBankSelect) bank = m.bytes[2];
            const auto change = decoder.process({m.bytes[1], m.bytes[2]});
            if (!change) return;
            event.change = *change;
            if (change->nrpn == p6::kMidiChannelNrpn) event.channelHints = kReported;
        }
        if (notify) notify(event);
        return;
    }
    if (m.bytes[0] != 0xF0) return;
    auto parsed = p6::parse(p6::Bytes(m.bytes.begin(), m.bytes.end()));
    {
        const std::lock_guard lock(mutex);
        if (!filter || reply || !filter(parsed)) return;
        reply = std::move(parsed);
    }
    arrived.notify_one();
}
