// Runs the MIDI connection against the simulated synth over real (virtual) MIDI ports.
#include "SynthTasks.h"
#include "p6/Backup.h"
#include "p6/ByteMapper.h"
#include "p6/SimulatedSynth.h"
#include <algorithm>
#include <chrono>
#include <functional>
#include <iostream>

using namespace std::chrono_literals;

struct VirtualSynth {
    VirtualSynth(const std::string& name, p6::ByteMap map) : synth(std::move(map)) { plugIn(name); }
    void plugIn(const std::string& name) {
        libremidi::input_configuration config;
        config.ignore_sysex = false;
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
        ++received;
        if (off) return;
        if (loseValue && m.size() == 3 && m[1] == 38) { loseValue = false; return; }
        if (m.size() == 3 && (m[0] & 0xF0) == 0xB0 && (synth.channel > 15 || (m[0] & 0x0F) == synth.channel)) synth.receive({m[1], m[2]});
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
    void choose(int program) {
        const std::lock_guard lock(mutex);
        synth.editBuffer = synth.stored({0, program});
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
    std::atomic<int> received{0};
    p6::Bytes held;
    p6::SimulatedSynth synth; // touched by the MIDI thread only while a request is running
    bool ok = false;
    std::unique_ptr<libremidi::midi_out> out;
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

struct ConnectedSession : Session {
    explicit ConnectedSession(const p6::ByteMap& layout) : Session(layout) {
        if (const auto e = link.open(port, port); !e.empty()) check(false, e.c_str());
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

static p6::ByteMap realLayout() {
    p6::ByteMap layout;
    for (const auto& p : p6::programParameters())
        if (p.offset >= 0) layout[p.nrpn] = static_cast<std::size_t>(p.offset);
    return layout;
}

struct LiveSession : Session {
    LiveSession() : Session(realLayout()) {}
    int shown(int nrpn) const {
        const auto p = tasks.sound();
        return p ? p->data[static_cast<std::size_t>(p6::findParameter(nrpn)->offset)] : -1;
    }
    std::string name() const { const auto p = tasks.sound(); return p ? p->name() : ""; }
    void connect() {
        tasks.connect(port, port);
        wait(tasks);
        check(soon([&] { return name() == "Program 0"; }), "sound read after connecting");
    }
    SynthTasks tasks{"unused"};
};

static void liveSync() {
    LiveSession s;
    auto& tasks = s.tasks;
    const auto shown = [&](int nrpn) { return s.shown(nrpn); };
    const auto name = [&] { return s.name(); };

    check(!tasks.edit({45, 1}), "no edits before connecting");
    s.connect();
    s.device.turnKnob({45, 99});
    check(soon([&] { return shown(45) == 99; }), "knob on the synth shows here");

    for (int v = 0; v <= 160; ++v) {
        tasks.edit({45, v});
        std::this_thread::sleep_for(1ms);
    }
    check(shown(45) == 160 && soon([&] { return s.device.value(45) == 160; }), "a fast move ends on the right value");

    const std::vector<int> queued = {46, 47, 48, 78, 79, 80, 81};
    for (const int nrpn : queued) tasks.edit({nrpn, 1}); // most of these are still waiting to be sent
    s.device.choose(7);
    check(soon([&] { return !tasks.sound(); }) && !tasks.edit({45, 160}), "no edits until the new sound is read");
    check(soon([&] { return name() == "Program 7"; }), "program change on the synth is followed");
    std::this_thread::sleep_for(700ms); // long enough for a repeat
    check(s.device.value(45) == 0 && std::all_of(queued.begin(), queued.end(), [&](int nrpn) { return s.device.value(nrpn) == 0; }),
          "edits of the old program did not reach the new one");

    tasks.edit({48, 1});
    tasks.connect(s.port, s.port); // a job starts before the edit is confirmed
    check(!tasks.edit({48, 1}), "no edits while a job runs");
    wait(tasks);
    check(soon([&] { return shown(48) == s.device.value(48); }), "in step again after a job");

    std::this_thread::sleep_for(1s); // until everything has been sent and read
    int before = s.device.received;
    std::this_thread::sleep_for(5s);
    check(s.device.received == before, "nothing is sent while nobody changes anything");
    s.device.turnKnob({47, 1});
    check(soon([&] { return shown(47) == 1; }), "a knob is still followed");
    std::this_thread::sleep_for(1s);
    check(s.device.received == before, "and following it sends nothing");
    tasks.edit({46, 44});
    std::this_thread::sleep_for(2s);
    check(s.device.received == before + 8 && s.device.value(46) == 44, "an edit is sent, repeated once, and nothing else");
    s.device.loseValue = true;
    tasks.edit({45, 131});
    check(soon([&] { return !s.device.loseValue && s.device.value(45) == 131; }), "a half lost edit is repaired");

}

static void missingDumps() {
    LiveSession s;
    auto& tasks = s.tasks;
    s.connect();
    const auto setDumps = [&](bool on) {
        const std::lock_guard lock(s.device.mutex);
        s.device.synth.sendsDumps = on;
    };
    tasks.takeLog();
    setDumps(false);
    s.device.choose(8);
    std::vector<std::string> log;
    bool stayed = true;
    const auto watch = [&] {
        for (auto& line : tasks.takeLog()) log.push_back(line);
        stayed = stayed && tasks.state().connected;
    };
    soon([&] { watch(); return false; }, 16s); // long enough for a second attempt
    check(log.size() == 1 && log[0].find("MIDI SysEx") != std::string::npos, "a synth that sends no sound is explained once");
    check(stayed, "and is not taken for a lost connection");
    check(!tasks.sound() && !tasks.edit({45, 1}), "nothing can be edited meanwhile");
    setDumps(true);
    check(soon([&] { return s.name() == "Program 8"; }, 15s), "and goes on once the synth sends it");

}

static void lostConnection() {
    LiveSession s;
    auto& tasks = s.tasks;
    s.connect();
    tasks.takeLog();
    s.device.choose(9);
    std::this_thread::sleep_for(30ms); // so that it is switched off while the sound is about to be read
    s.device.off = true;
    check(soon([&] { return !tasks.state().connected; }, 6s) && !tasks.sound(), "switching off during a read is noticed within 6 s");
    check(!tasks.edit({45, 1}), "no edits while disconnected");
    bool wrongHint = false;
    for (const auto& line : tasks.takeLog()) wrongHint = wrongHint || line.find("MIDI SysEx") != std::string::npos;
    check(!wrongHint, "and not explained as a wrong setting");
    s.device.off = false;
    check(soon([&] { return s.name() == "Program 9"; }, 10s), "reconnects and reads the sound again");

    s.device.unplug();
    check(soon([&] { return !tasks.state().connected; }, 5s) && !tasks.sound(), "a port that disappears is noticed");
    s.device.plugIn(s.port);
    check(soon([&] { return s.name() == "Program 9"; }, 15s) && tasks.state().connected, "and so is its return");
    s.device.unplug();
    std::this_thread::sleep_for(600ms);
    s.device.plugIn(s.port);
    check(soon([&] { return !tasks.state().connected; }, 1s) && soon([&] { return s.name() == "Program 9"; }, 10s),
          "a short interruption is not overlooked");
    check(tasks.edit({45, 12}) && soon([&] { return s.device.value(45) == 12; }), "edits work again");
}

static void channels(int channel) {
    LiveSession s;
    auto& tasks = s.tasks;
    const auto shown = [&](int nrpn) { return s.shown(nrpn); };
    s.device.synth.channel = channel;
    tasks.connect(s.port, s.port);
    check(soon([&] { return shown(45) == 0; }), channel > 15 ? "synth on all channels" : "synth on channel 6");
    s.device.sendInterleaved(5, {45, 80}, 3, {46, 90});
    s.device.turnKnob({47, 1});
    check(soon([&] { return shown(47) == 1; }) && shown(45) == 80, "  its messages are followed");
    check(shown(46) == (channel > 15 ? 90 : 0), "  other channels count only if the synth uses all");
    tasks.edit({48, 1});
    check(soon([&] { return s.device.value(48) == 1; }), "  edits reach it");
}

static p6::ByteMap simpleLayout() {
    p6::ByteMap layout;
    std::size_t offset = 0;
    for (const auto& p : p6::programParameters()) layout[p.nrpn] = offset++;
    return layout;
}

static void jobs() {
    const auto folder = std::filesystem::temp_directory_path() / "p6miditest";
    std::filesystem::remove_all(folder);
    Session s(simpleLayout());
    SynthTasks tasks(folder);
    check(!tasks.backUp() && !tasks.mapParameters(), "nothing runs before connecting");
    tasks.connect(s.port, s.port);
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

static void mapping() {
    const auto layout = simpleLayout();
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
            if (e.status == p6::MapStatus::Mapped && e.offsets[0] == layout.at(e.nrpn)) continue;
            allFound = false;
            std::cout << "      nrpn " << e.nrpn << ": status " << static_cast<int>(e.status) << std::endl;
        }
        allRestored = allRestored && report.restored && s.device.synth.editBuffer == before;
    }
    check(allFound && tried == all.size(), "every parameter mapped");
    check(allRestored, "original sound restored");
}

static void lostReplies() {
    ConnectedSession s(simpleLayout());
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
}

// Runs the named parts, or all of them. They are independent, so they can run at the same time.
int main(int argc, char** argv) {
    const std::vector<std::pair<std::string, std::function<void()>>> parts = {
        {"live", liveSync}, {"dumps", missingDumps}, {"lost", lostConnection}, {"channels", [] { channels(5); channels(127); }},
        {"jobs", jobs}, {"mapping", mapping}, {"replies", lostReplies}};
    const std::vector<std::string> wanted(argv + 1, argv + argc);
    std::size_t ran = 0;
    for (const auto& [name, run] : parts) {
        if (!wanted.empty() && std::find(wanted.begin(), wanted.end(), name) == wanted.end()) continue;
        run();
        ++ran;
    }
    check(ran == (wanted.empty() ? parts.size() : wanted.size()), "every requested part ran");
    return failures ? 1 : 0;
}
