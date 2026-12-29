// Runs the MIDI connection against the simulated synth over real (virtual) MIDI ports.
#include "VirtualSynth.h"
#include "p6/Backup.h"
#include "p6/ByteMapper.h"
#include <functional>

struct ConnectedSession : Session {
    explicit ConnectedSession(const p6::ByteMap& layout) : Session(layout) {
        if (const auto e = link.open(port, port); !e.empty()) check(false, e.c_str());
    }
    SynthConnection link;
};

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
    // One already on its way when the program was chosen can still arrive. The others must not.
    const auto changed = std::count_if(queued.begin(), queued.end(), [&](int nrpn) { return s.device.value(nrpn) != 0; });
    std::this_thread::sleep_for(700ms); // long enough for a repeat
    const auto later = std::count_if(queued.begin(), queued.end(), [&](int nrpn) { return s.device.value(nrpn) != 0; });
    check(s.device.value(45) == 0 && later == changed && changed < 4 && std::all_of(queued.begin(), queued.end(), [&](int nrpn) { return shown(nrpn) == s.device.value(nrpn); }),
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
    std::size_t seen = 0;
    s.connect();
    const auto setDumps = [&](bool on) {
        const std::lock_guard lock(s.device.mutex);
        s.device.synth.sendsDumps = on;
    };
    tasks.logSince(seen);
    setDumps(false);
    s.device.choose(8);
    std::vector<std::string> log;
    bool stayed = true;
    const auto watch = [&] {
        for (auto& line : tasks.logSince(seen)) log.push_back(line);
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
    std::size_t seen = 0;
    s.connect();
    tasks.logSince(seen);
    s.device.choose(9);
    std::this_thread::sleep_for(30ms); // so that it is switched off while the sound is about to be read
    s.device.off = true;
    check(soon([&] { return !tasks.state().connected; }, 6s) && !tasks.sound(), "switching off during a read is noticed within 6 s");
    check(!tasks.edit({45, 1}), "no edits while disconnected");
    bool wrongHint = false;
    for (const auto& line : tasks.logSince(seen)) wrongHint = wrongHint || line.find("MIDI SysEx") != std::string::npos;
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

    const auto last = [&] { const std::lock_guard lock(s.device.mutex); return s.device.played.empty() ? p6::Bytes{} : s.device.played.back(); };
    std::this_thread::sleep_for(1s); // until the edit is settled
    tasks.play({0x90, 60, 100});
    check(soon([&] { return last() == p6::Bytes{0x90, 60, 100}; }), "a note is played");
    s.device.unplug();
    check(soon([&] { return !tasks.state().connected; }), "the port disappears during the note");
    tasks.play({0x80, 60, 0}); // goes nowhere
    s.device.plugIn(s.port);
    check(soon([&] { return last() == p6::Bytes{0x80, 60, 0}; }, 10s), "  the note is released once it is back");
    tasks.play({0x90, 62, 100});
    soon([&] { return last() == p6::Bytes{0x90, 62, 100}; }, 5s);
    tasks.connect(s.port, s.port);
    check(soon([&] { return last() == p6::Bytes{0x80, 62, 0}; }), "connecting again releases held notes");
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
    std::size_t seen = 0;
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
    tasks.logSince(seen);
    tasks.mapParameters();
    wait(tasks);
    const auto log = tasks.logSince(seen);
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

// Someone changes the MIDI channel on the synth while we are connected.
static void newChannel() {
    LiveSession s;
    auto& tasks = s.tasks;
    s.device.synth.channel = 1;
    s.connect();
    std::size_t seen = 0;
    int told = 0;
    const auto toldAgain = [&] { // the log line comes after the sound has been dropped
        const int before = told;
        for (const auto& line : tasks.logSince(seen)) told += line.find("MIDI channel is now") != std::string::npos ? 1 : 0;
        return told > before;
    };
    const auto last = [&] { const std::lock_guard lock(s.device.mutex); return s.device.played.empty() ? p6::Bytes{} : s.device.played.back(); };
    const auto works = [&](int channel, int value, const char* what) {
        const bool edited = soon([&] { return tasks.edit({45, value}); }) && soon([&] { return s.device.value(45) == value; });
        tasks.play({0x90, 60, static_cast<std::uint8_t>(value)});
        check(edited && soon([&] { return last() == p6::Bytes{static_cast<std::uint8_t>(0x90 | channel), 60, static_cast<std::uint8_t>(value)}; }), what);
    };
    works(1, 70, "edits and notes on the first channel");

    s.device.setChannel(4, true);
    check(soon(toldAgain), "a reported new channel is followed");
    works(4, 71, "  edits and notes reach it");

    s.device.setChannel(8, false);
    s.device.turnKnob({46, 30});
    check(soon(toldAgain) && soon([&] { return s.shown(46) == 30; }), "one not reported is found with the next knob, which counts");
    works(8, 72, "  edits and notes reach it");

    s.device.setChannel(127, true);
    check(soon(toldAgain), "all channels");
    works(0, 73, "  edits and notes reach it");
    s.device.setChannel(4, false);
    s.device.turnKnob({46, 31});
    check(soon(toldAgain) && soon([&] { return s.shown(46) == 31; }), "from all channels to one, not reported");
    works(4, 74, "  edits and notes reach it");

    const auto questions = [&](const std::vector<int>& strangers) {
        std::this_thread::sleep_for(1500ms); // until nothing is left to send or to ask
        const int before = s.device.received;
        for (int i = 0; i < 30; ++i) { // other devices behind the synth
            for (const int c : strangers)
                for (const auto cc : p6::encodeNrpn({45, i})) s.device.sendCc(c, cc);
            std::this_thread::sleep_for(50ms);
        }
        std::this_thread::sleep_for(500ms);
        return s.device.received - before;
    };
    check(questions({2}) == 1, "a stranger is asked about once");
    check(questions({2}) == 0, "  and not again");
    const int more = questions({2, 3, 5});
    check(more >= 1 && more <= 2 && s.shown(45) == 74, "more strangers are asked about once, and ignored");
    check(!toldAgain() && told == 4, "each change is explained once");
}

static void audition() {
    LiveSession s;
    auto& tasks = s.tasks;
    p6::Program other;
    other.data.fill(3);
    other.setName("Other");
    check(!tasks.audition(other), "no audition before connecting");
    s.connect();
    std::vector<p6::Program> stored;
    const auto allStored = [&] {
        const std::lock_guard lock(s.device.mutex);
        std::vector<p6::Program> all;
        for (int i = 0; i < 1000; ++i) all.push_back(s.device.synth.stored({i / 100, i % 100}));
        return all;
    };
    const auto playing = [&] { const std::lock_guard lock(s.device.mutex); return s.device.synth.editBuffer; };
    stored = allStored();

    s.device.turnKnob({47, 1});
    check(soon([&] { return s.shown(47) == 1; }), "an unsaved change on the synth");
    { const std::lock_guard lock(s.device.mutex); s.device.synth.editBuffer.data[600] = 77; } // a sequencer step, not reported
    tasks.edit({46, 44});
    auto mine = tasks.sound(); // the edit has not been sent yet
    if (mine) mine->data[600] = 77;
    const auto sounds = [&] { const std::lock_guard lock(s.device.mutex); return s.device.synth.soundsReceived; };
    const auto selected = [&] { const std::lock_guard lock(s.device.mutex); return s.device.synth.selected; };
    const auto trying = [&] { return tasks.trial().has_value(); };
    std::size_t seen = 0;
    const auto warned = [&] {
        bool found = false;
        for (const auto& line : tasks.logSince(seen)) found = found || line.find("has changed since this backup") != std::string::npos;
        return found;
    };
    check(tasks.state().canAudition && tasks.audition(stored[311], p6::Slot{3, 11}), "a stored program as the first one");
    wait(tasks);
    check(selected() == p6::Slot({3, 11}) && playing() == stored[311] && sounds() == 0 && !warned(), "is selected, and no sound is sent");
    check(tasks.goBack(p6::Slot{0, 0}), "back to a number that was guessed");
    wait(tasks);
    check(mine && playing() == *mine && !trying(), "every unsaved change is back");
    check(selected() == p6::Slot({0, 0}) && tasks.state().slot == p6::Slot({0, 0}), "and so is the number");
    check(soon([&] { return tasks.sound() == mine; }), "and shows here");
    check(tasks.state().canAudition && tasks.audition(other), "audition");
    wait(tasks);
    check(soon([&] { return playing() == other && s.name() == "Other"; }) && trying(), "the program plays, and shows here");
    check(tasks.edit({45, 9}) && soon([&] { return s.device.value(45) == 9; }), "and can be edited");
    auto third = other;
    third.setName("Third");
    check(soon([&] { const auto t = tasks.trial(); return t && t->edited && !t->asking; }), "which is noticed");
    tasks.audition(third);
    wait(tasks);
    auto t = tasks.trial();
    check(t && t->asking && t->trying.program == other && s.device.value(45) == 9, "so it is not simply replaced");
    check(soon([&] { return tasks.edit({45, 10}); }) && soon([&] { return s.device.value(45) == 10; }) && !tasks.trial()->asking,
          "another edit takes the question back");
    tasks.audition(third);
    wait(tasks);
    check(tasks.trial()->asking && playing().name() == "Other", "and it is asked again");
    check(mine && t && t->original.program == *mine, "and the original is still the first sound");
    check(tasks.audition(third), "asked again");
    wait(tasks);
    t = tasks.trial();
    check(t && !t->asking && !t->edited && t->trying.program == third, "it is");
    check(soon([&] { return playing() == third; }), "plays too");
    int before = sounds();
    check(tasks.audition(stored[312], p6::Slot{3, 12}), "one that is stored on the synth");
    wait(tasks);
    check(selected() == p6::Slot({3, 12}) && playing() == stored[312] && sounds() == before && !warned(), "is selected there");
    check(tasks.audition(other, p6::Slot{3, 13}), "one that has changed there since");
    wait(tasks);
    check(playing() == other && sounds() == before + 1 && warned(), "plays as in the backup, and the log says so");
    { const std::lock_guard lock(s.device.mutex); s.device.synth.followsProgramChanges = false; }
    tasks.logSince(seen);
    check(tasks.audition(stored[405], p6::Slot{4, 5}), "a synth that does not switch");
    wait(tasks);
    bool told = false;
    for (const auto& line : tasks.logSince(seen)) told = told || line.find("did not switch to program 405") != std::string::npos;
    check(playing() == stored[405] && told, "plays the sound all the same, and the log says so");
    { const std::lock_guard lock(s.device.mutex); s.device.synth.followsProgramChanges = true; }
    check(tasks.goBack(), "back");
    wait(tasks);
    check(mine && playing() == *mine && !trying(), "the first sound is back, with every unsaved change");
    check(!tasks.goBack(), "which happens once");
    check(allStored() == stored, "no stored program was changed");

    check(soon([&] { return s.name() == "Program 0"; }), "in step again");
    s.device.echoes = true;
    tasks.audition(stored[312], p6::Slot{3, 12});
    wait(tasks);
    std::this_thread::sleep_for(100ms);
    check(trying() && tasks.state().slot == p6::Slot({3, 12}), "a synth that reports our choice does not end the trial");
    before = sounds();
    check(tasks.goBack(p6::Slot{9, 99}), "back to a number that is known");
    wait(tasks);
    check(mine && playing() == *mine && selected() == p6::Slot({0, 0}) && tasks.state().slot == p6::Slot({0, 0}) && !trying(),
          "restores the number, and the unsaved changes");
    check(soon([&] { return s.name() == "Program 0"; }), "in step");
    tasks.audition(stored[405], p6::Slot{4, 5});
    wait(tasks);
    check(tasks.keepTrial() && !trying() && !tasks.goBack(), "the program tried is kept");
    check(soon([&] { return s.name() == stored[405].name(); }), "in step");
    before = sounds();
    tasks.audition(stored[312], p6::Slot{3, 12});
    wait(tasks);
    tasks.goBack(p6::Slot{9, 99});
    wait(tasks);
    check(playing() == stored[405] && selected() == p6::Slot({4, 5}) && sounds() == before, "a known number needs no guess and no sound");
    s.device.setChannel(4, true);
    check(soon([&] { return s.name() == stored[405].name(); }), "on another channel");
    std::this_thread::sleep_for(1500ms);
    tasks.audition(stored[312], p6::Slot{3, 12});
    wait(tasks);
    check(selected() == p6::Slot({3, 12}) && playing() == stored[312], "programs are selected as well");
    s.device.echoes = false;
    s.device.setChannel(0, true);
    std::this_thread::sleep_for(1500ms);
    tasks.audition(other);
    wait(tasks);
    s.device.choose(7);
    check(soon([&] { return !trying(); }), "choosing a program on the synth ends the audition");
    check(!tasks.state().canAudition && !tasks.audition(other), "and there is nothing to keep until that one is read");
    check(soon([&] { return s.name() == "Program 7"; }), "it is read");

    const auto setDumps = [&](bool on) { const std::lock_guard lock(s.device.mutex); s.device.synth.sendsDumps = on; };
    setDumps(false);
    before = sounds();
    const auto still = selected();
    tasks.audition(other, p6::Slot{3, 14});
    wait(tasks);
    check(!trying() && playing().name() == "Program 7" && sounds() == before && selected() == still,
          "a sound that cannot be read is not replaced");
    setDumps(true);
    check(soon([&] { return s.name() == "Program 7"; }, 15s), "it is read again");
    tasks.audition(other);
    wait(tasks);
    check(soon([&] { return s.name() == "Other"; }), "now it can be");
    setDumps(false);
    tasks.logSince(seen);
    tasks.audition(stored[312], p6::Slot{3, 12});
    wait(tasks);
    check(!warned() && playing() == other, "without a reply nothing is claimed about the program");
    tasks.goBack();
    wait(tasks);
    check(trying(), "an unconfirmed return can be tried again");
    setDumps(true);
    { const std::lock_guard lock(s.device.mutex); s.device.synth.editBuffer = other; } // as if the first try got lost
    tasks.goBack();
    wait(tasks);
    check(!trying() && playing().name() == "Program 7", "and then works");
    check(selected() == p6::Slot({0, 7}) && tasks.state().slot != p6::Slot({3, 7}), "without mixing up the banks");
    check(soon([&] { return s.name() == "Program 7"; }), "in step");
    tasks.audition(stored[312], p6::Slot{3, 12});
    wait(tasks);
    tasks.goBack(p6::Slot{0, 7});
    wait(tasks);
    check(selected() == p6::Slot({0, 7}) && playing().name() == "Program 7", "a program chosen on the synth without its bank is found again");
    check(soon([&] { return s.name() == "Program 7"; }), "in step");
    tasks.audition(stored[312], p6::Slot{3, 12});
    s.device.choose(8); // right after the click
    wait(tasks);
    check(soon([&] { return s.name() == "Program 8"; }) && !trying() && playing().name() == "Program 8", "one chosen on the synth meanwhile wins");
}

// Runs the named parts, or all of them. They are independent, so they can run at the same time.
int main(int argc, char** argv) {
    const std::vector<std::pair<std::string, std::function<void()>>> parts = {
        {"live", liveSync}, {"dumps", missingDumps}, {"lost", lostConnection}, {"channels", [] { channels(5); channels(127); }}, {"newchannel", newChannel},
        {"jobs", jobs}, {"audition", audition}, {"mapping", mapping}, {"replies", lostReplies}};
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
