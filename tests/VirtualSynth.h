#pragma once
// The simulated synth on real (virtual) MIDI ports, and helpers for tests that use it. macOS only.
#include "SynthTasks.h"
#include "p6/Parameters.h"
#include "p6/SimulatedSynth.h"
#include <algorithm>
#include <chrono>
#include <iostream>

using namespace std::chrono_literals;

struct VirtualSynth {
    VirtualSynth(const std::string& name, p6::ByteMap map) : synth(std::move(map)) { plugIn(name); }
    void plugIn(const std::string& name) {
        libremidi::input_configuration config;
        config.ignore_sysex = false;
        config.ignore_timing = false;
        config.on_message = [this](const libremidi::message& m) { receive(p6::Bytes(m.bytes.begin(), m.bytes.end())); };
        in = std::make_unique<libremidi::midi_in>(config);
        out = std::make_unique<libremidi::midi_out>();
        ok = !out->open_virtual_port(name).is_set() && !in->open_virtual_port(name).is_set();
    }
    void unplug() { // the ports disappear from the computer
        in.reset();
        const std::lock_guard lock(mutex);
        out.reset();
    }
    ~VirtualSynth() { in.reset(); }
    void receive(const p6::Bytes& m) {
        const std::lock_guard lock(mutex);
        if (m.size() == 1 && m[0] >= 0xF8) { clock.push_back(m[0]); return; }
        ++received;
        if (off) return;
        if (loseValue && m.size() == 3 && m[1] == 38) { loseValue = false; return; }
        if (!m.empty() && m[0] < 0xF0) played.push_back(m);
        if (m.size() == 3 && (m[0] & 0xF0) == 0xB0 && (synth.channel > 15 || (m[0] & 0x0F) == synth.channel)) synth.receive({m[1], m[2]});
        else if (m.size() == 2 && (m[0] & 0xF0) == 0xC0) {
            if (synth.channel <= 15 && (m[0] & 0x0F) != synth.channel) return;
            synth.programChange(m[1]);
            if (echoes) out->send_message(m[0], m[1]);
        }
        else for (const auto& r : synth.receiveSysEx(m)) deliver(r);
    }
    // With holdNext set, one reply is kept back and sent just before the following one.
    void deliver(const p6::Bytes& r) {
        if (holdNext) { holdNext = false; held = r; return; }
        if (!held.empty()) out->send_message(held.data(), held.size());
        held.clear();
        out->send_message(r.data(), r.size());
    }
    void turnKnob(p6::ParameterChange change) {
        const std::lock_guard lock(mutex);
        for (const auto cc : synth.turnKnob(change)) sendCc(synth.channel > 15 ? 0 : synth.channel, cc);
    }
    // Sends one change per channel with their messages interleaved, as if from another device.
    void sendInterleaved(int channelA, p6::ParameterChange a, int channelB, p6::ParameterChange b) {
        const std::lock_guard lock(mutex);
        const auto first = p6::encodeNrpn(a), second = p6::encodeNrpn(b);
        for (std::size_t i = 0; i < first.size(); ++i) { sendCc(channelA, first[i]); sendCc(channelB, second[i]); }
    }
    void sendCc(int channel, p6::ControlChange cc) { out->send_message(0xB0 | channel, cc.controller, cc.value); }
    void setChannel(int channel, bool tell) { // in the synth's Globals
        const std::lock_guard lock(mutex);
        if (tell) // on the old channel, the harder case: on the new one any message is a hint
            for (const auto cc : p6::encodeNrpn({p6::kMidiChannelNrpn, channel > 15 ? 0 : channel + 1}))
                sendCc(synth.channel > 15 ? 0 : synth.channel, cc);
        synth.channel = channel;
    }
    void choose(int program) {
        const std::lock_guard lock(mutex);
        synth.selected = {0, program};
        synth.editBuffer = synth.stored(synth.selected);
        out->send_message(0xC0, program);
    }
    int value(int nrpn) {
        const std::lock_guard lock(mutex);
        return synth.editBuffer.data[static_cast<std::size_t>(p6::findParameter(nrpn)->offset)];
    }
    std::mutex mutex;
    std::atomic<bool> off{false}; // as if switched off
    std::atomic<bool> holdNext{false};
    std::atomic<bool> loseValue{false}; // loses the last message of the next parameter change
    std::atomic<bool> echoes{false}; // reports a program chosen over MIDI as if chosen on the synth
    std::atomic<int> received{0};
    p6::Bytes held;
    std::vector<std::uint8_t> clock; // every tick, start and stop received
    std::vector<p6::Bytes> played; // every channel message received
    p6::SimulatedSynth synth; // touched by the MIDI thread only while a request is running
    bool ok = false;
    std::unique_ptr<libremidi::midi_out> out;
    std::unique_ptr<libremidi::midi_in> in;
};

inline int failures = 0;
inline void check(bool ok, const char* what) {
    std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl;
    if (!ok) ++failures;
}

// macOS stops delivering from a virtual source after a few seconds of heavy
// traffic (see docs/protocol.md), so every phase gets its own.
struct Session {
    explicit Session(const p6::ByteMap& layout)
        : port("p6 test " + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())),
          device(port, layout) {
        const auto has = [this](const std::vector<std::string>& v) { return std::find(v.begin(), v.end(), port) != v.end(); };
        for (int i = 0; i < 50 && !listed; ++i) { // new ports take a moment to be listed
            const auto ports = listPorts();
            listed = has(ports.inputs) && has(ports.outputs);
            if (!listed) std::this_thread::sleep_for(100ms);
        }
        if (!device.ok || !listed) check(false, "virtual ports available");
    }
    std::string port;
    VirtualSynth device;
    bool listed = false;
};

template <typename Condition>
bool soon(Condition condition, std::chrono::milliseconds limit = 3s) {
    const auto end = std::chrono::steady_clock::now() + limit;
    while (!condition()) {
        if (std::chrono::steady_clock::now() > end) return false;
        std::this_thread::sleep_for(5ms);
    }
    return true;
}

inline void wait(const SynthTasks& tasks) { while (tasks.state().busy) std::this_thread::sleep_for(10ms); }

inline p6::ByteMap realLayout() {
    p6::ByteMap layout;
    for (const auto& p : p6::programParameters())
        if (p.offset >= 0) layout[p.nrpn] = static_cast<std::size_t>(p.offset);
    return layout;
}
