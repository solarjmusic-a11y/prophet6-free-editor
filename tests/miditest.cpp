// Runs the MIDI connection against the simulated synth over real (virtual) MIDI ports.
#include "SynthTasks.h"
#include "p6/Backup.h"
#include "p6/ByteMapper.h"
#include "p6/SimulatedSynth.h"
#include <algorithm>
#include <chrono>
#include <iostream>

using namespace std::chrono_literals;

struct VirtualSynth {
    VirtualSynth(const std::string& name, p6::ByteMap map) : synth(std::move(map)) {
        libremidi::input_configuration config;
        config.ignore_sysex = false;
        config.on_message = [this](const libremidi::message& m) { receive(p6::Bytes(m.bytes.begin(), m.bytes.end())); };
        in = std::make_unique<libremidi::midi_in>(config);
        ok = !out.open_virtual_port(name).is_set() && !in->open_virtual_port(name).is_set();
    }
    ~VirtualSynth() { in.reset(); }
    void receive(const p6::Bytes& m) {
        const std::lock_guard lock(mutex);
        if (off) return;
        if (m.size() == 3 && (m[0] & 0xF0) == 0xB0) synth.receive({m[1], m[2]});
        else for (const auto& r : synth.receiveSysEx(m)) deliver(r);
    }
    // With holdNext set, one reply is kept back and sent just before the following one.
    void deliver(const p6::Bytes& r) {
        if (holdNext) { holdNext = false; held = r; return; }
        if (!held.empty()) out.send_message(held.data(), held.size());
        held.clear();
        out.send_message(r.data(), r.size());
    }
    void turnKnob(p6::ParameterChange change) {
        const std::lock_guard lock(mutex);
        for (const auto cc : synth.turnKnob(change)) out.send_message(0xB0, cc.controller, cc.value);
    }
    void choose(int program) {
        const std::lock_guard lock(mutex);
        synth.editBuffer = synth.stored({0, program});
        out.send_message(0xC0, program);
    }
    int value(int nrpn) {
        const std::lock_guard lock(mutex);
        return synth.editBuffer.data[static_cast<std::size_t>(p6::findParameter(nrpn)->offset)];
    }
    std::mutex mutex;
    std::atomic<bool> off{false}; // as if switched off
    std::atomic<bool> holdNext{false};
    p6::Bytes held;
    p6::SimulatedSynth synth; // touched by the MIDI thread only while a request is running
    bool ok = false;
    libremidi::midi_out out;
    std::unique_ptr<libremidi::midi_in> in;
};

static int failures = 0;
static void check(bool ok, const char* what) {
    std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl;
    if (!ok) ++failures;
}

// macOS stops delivering from a virtual source after a few seconds of heavy
// traffic (see docs/protocol.md), so every phase gets its own.
struct Session {
    explicit Session(const p6::ByteMap& layout)
        : name("p6 test " + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())),
          device(name, layout) {
        const auto has = [this](const std::vector<std::string>& v) { return std::find(v.begin(), v.end(), name) != v.end(); };
        for (int i = 0; i < 50 && !listed; ++i) { // new ports take a moment to be listed
            const auto ports = listPorts();
            listed = has(ports.inputs) && has(ports.outputs);
            if (!listed) std::this_thread::sleep_for(100ms);
        }
        if (!device.ok || !listed) check(false, "virtual ports available");
    }
    std::string name;
    VirtualSynth device;
    bool listed = false;
};

struct ConnectedSession : Session {
    explicit ConnectedSession(const p6::ByteMap& layout) : Session(layout) {
        if (const auto e = link.open(name, name); !e.empty()) check(false, e.c_str());
    }
    SynthConnection link;
};

template <typename Condition>
static bool soon(Condition condition, std::chrono::milliseconds limit = 3s) {
    const auto end = std::chrono::steady_clock::now() + limit;
    while (!condition()) {
        if (std::chrono::steady_clock::now() > end) return false;
        std::this_thread::sleep_for(5ms);
    }
    return true;
}

static void wait(const SynthTasks& tasks) { while (tasks.state().busy) std::this_thread::sleep_for(10ms); }

static void liveSync() {
    p6::ByteMap layout;
    for (const auto& p : p6::programParameters())
        if (p.offset >= 0) layout[p.nrpn] = static_cast<std::size_t>(p.offset);
    Session s(layout);
    SynthTasks tasks(std::filesystem::temp_directory_path() / "p6miditest live");
    const auto shown = [&](int nrpn) {
        const auto p = tasks.sound();
        return p ? p->data[static_cast<std::size_t>(p6::findParameter(nrpn)->offset)] : -1;
    };
    const auto name = [&] { const auto p = tasks.sound(); return p ? p->name() : ""; };

    check(!tasks.edit({45, 1}), "no edits before connecting");
    tasks.connect(s.name, s.name);
    wait(tasks);
    check(soon([&] { return name() == "Program 0"; }), "sound read after connecting");
    s.device.turnKnob({45, 99});
    check(soon([&] { return shown(45) == 99; }), "knob on the synth shows here");

    for (int v = 0; v <= 160; ++v) {
        tasks.edit({45, v});
        std::this_thread::sleep_for(1ms);
    }
    check(shown(45) == 160 && soon([&] { return s.device.value(45) == 160; }), "a fast move ends on the right value");

    s.device.choose(7);
    check(soon([&] { return name() == "Program 7"; }), "program change on the synth is followed");

    const auto setReceive = [&](int mode) {
        const std::lock_guard lock(s.device.mutex);
        s.device.synth.globals[p6::kGlobalParamReceive] = static_cast<std::uint8_t>(mode);
    };
    tasks.takeLog();
    setReceive(p6::kParamReceiveCc);
    tasks.edit({46, 33});
    check(soon([&] { return shown(46) == 0; }), "an ignored edit is not shown as done");
    check(soon([&] { return !tasks.takeLog().empty(); }), "an ignored edit is explained");
    setReceive(p6::kParamReceiveNrpn);

    s.device.off = true;
    check(soon([&] { return !tasks.state().connected; }, 10s) && !tasks.sound(), "a silent synth is noticed");
    check(!tasks.edit({45, 1}), "no edits while disconnected");
    {
        const std::lock_guard lock(s.device.mutex);
        s.device.synth.editBuffer = s.device.synth.stored({0, 9});
    }
    s.device.off = false;
    check(soon([&] { return name() == "Program 9"; }, 10s) && tasks.state().connected, "reconnects and reads the sound again");
}

int main(int argc, char**) {
    liveSync();
    if (argc > 1) return failures ? 1 : 0; // any argument: only the live test
    p6::ByteMap layout;
    std::size_t offset = 0;
    for (const auto& p : p6::programParameters()) layout[p.nrpn] = offset++;

    {
        const auto folder = std::filesystem::temp_directory_path() / "p6miditest";
        std::filesystem::remove_all(folder);
        Session s(layout);
        SynthTasks tasks(folder);
        check(!tasks.backUp() && !tasks.mapParameters(), "nothing runs before connecting");
        tasks.connect(s.name, s.name);
        wait(tasks);
        check(tasks.state().connected, "synth identified");
        check(!tasks.mapParameters(), "mapping needs a backup first");
        tasks.backUp();
        check(!tasks.backUp(), "only one job at a time");
        wait(tasks);
        check(tasks.state().backedUp, "all 1000 programs backed up");
        std::size_t size = 0;
        for (const auto& f : std::filesystem::directory_iterator(folder)) size += f.file_size();
        check(size == 1178000, "backup file written");
        s.device.synth.globals[p6::kGlobalParamReceive] = p6::kParamReceiveCc;
        tasks.takeLog();
        tasks.mapParameters();
        wait(tasks);
        const auto log = tasks.takeLog();
        check(log.size() == 1 && log[0].find("Param Rcv is not set to NR") == 0, "wrong Param Rcv setting explained");
        tasks.connect("no such port", "no such port");
        wait(tasks);
        check(!tasks.state().connected, "missing port reported");
        std::filesystem::remove_all(folder);
    }

    const auto& all = p6::programParameters();
    bool allFound = true, allRestored = true;
    std::size_t tried = 0;
    for (std::size_t start = 0; start < all.size(); start += 30) {
        const std::vector<p6::Parameter> part(all.begin() + static_cast<std::ptrdiff_t>(start),
            all.begin() + static_cast<std::ptrdiff_t>(std::min(start + 30, all.size())));
        ConnectedSession s(layout);
        for (std::size_t i = 0; i < p6::kProgramSize; ++i)
            s.device.synth.editBuffer.data[i] = static_cast<std::uint8_t>(i * 37);
        const auto before = s.device.synth.editBuffer;
        const auto report = p6::mapParameters(s.link, part);
        tried += report.entries.size();
        for (const auto& e : report.entries) {
            if (e.status == p6::MapStatus::Mapped && e.offsets[0] == layout[e.nrpn]) continue;
            allFound = false;
            std::cout << "      nrpn " << e.nrpn << ": status " << static_cast<int>(e.status) << std::endl;
        }
        allRestored = allRestored && report.restored && s.device.synth.editBuffer == before;
    }
    check(allFound && tried == all.size(), "every parameter mapped");
    check(allRestored, "original sound restored");

    ConnectedSession s(layout);
    s.device.synth.dropReplies = 1;
    check(!s.link.requestEditBuffer(), "lost reply reported");
    check(s.link.requestEditBuffer().has_value(), "next request recovers");

    s.device.holdNext = true;
    check(!s.link.requestEditBuffer(), "late reply times out");
    s.device.synth.editBuffer.data[0] ^= 1;
    const auto fresh = s.link.requestEditBuffer();
    check(fresh && *fresh == s.device.synth.editBuffer, "late reply is not mistaken for the next one");

    s.device.synth.dropReplies = 2; // the request and the first inquiry
    check(!s.link.requestEditBuffer(), "silent synth times out");
    check(s.link.requestEditBuffer().has_value() && s.link.timesReopened() == 1, "recovers by reopening the ports");
    return failures ? 1 : 0;
}
