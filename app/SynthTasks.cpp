#include "SynthTasks.h"
#include "Paths.h"
#include "p6/Backup.h"
#include "p6/ByteMapper.h"
#include "p6/Library.h"
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#endif

using namespace std::chrono_literals;

namespace {
constexpr auto kSendSpacing = 20ms;    // between parameter changes: the pace that worked when mapping a real synth
constexpr auto kQuiet = 300ms;         // without changes, before a sound is read or edits count as done
constexpr auto kPortCheck = 250ms;     // between looks whether the ports still exist: less than replugging the synth takes
constexpr auto kReconnect = 3s;        // between attempts to reconnect
constexpr auto kChannelCheck = 1s;     // between questions about the MIDI channel, asked only if something hints at a new one
constexpr auto kEcho = 1s;             // in which a synth might report a program we have just chosen
constexpr auto kReadRetry = 10s;       // between attempts to read the sound if the synth does not send it

const char* describe(p6::MapStatus s) {
    switch (s) {
        case p6::MapStatus::Mapped: return "mapped";
        case p6::MapStatus::Ambiguous: return "ambiguous";
        case p6::MapStatus::Encoded: return "encoded";
        case p6::MapStatus::NoChange: return "no change";
        case p6::MapStatus::NoResponse: return "no response";
    }
    return "";
}
} // namespace

std::filesystem::path defaultBackupFolder() {
    std::filesystem::path documents;
#ifdef _WIN32
    PWSTR path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &path))) documents = path;
    CoTaskMemFree(path);
#else
    if (const char* home = std::getenv("HOME")) documents = std::filesystem::path(home) / "Documents";
#endif
    return documents / "Prophet-6 Editor" / "Backups";
}

SynthTasks::SynthTasks(std::filesystem::path outputFolder)
    : folder(std::move(outputFolder)), link([this](const SynthEvent& e) { synthChanged(e); }), worker([this] { run(); }) {}

SynthTasks::~SynthTasks() {
    {
        const std::lock_guard lock(mutex);
        quit = true;
        cancelled = true;
    }
    wake.notify_one();
    worker.join();
}

SynthTasks::State SynthTasks::state() const {
    const std::lock_guard lock(mutex);
    auto s = current;
    s.canAudition = auditionPossible();
    return s;
}

void SynthTasks::say(const std::string& line) {
    const std::lock_guard lock(mutex);
    log.push_back(line);
}

std::vector<std::string> SynthTasks::logSince(std::size_t& seen) const {
    const std::lock_guard lock(mutex);
    const auto from = log.begin() + static_cast<std::ptrdiff_t>(std::min(seen, log.size()));
    seen = log.size();
    return {from, log.end()};
}

void SynthTasks::setClock(bool on) {
    if (clockSender.isOn() == on) return;
    clockSender.turn(on);
    say(on ? "MIDI clock is on. On the synth, open Globals and set MIDI Clock to In and Clock Port to USB."
           : "MIDI clock is off. The synth's arpeggiator does not run without it while MIDI Clock is set to In.");
}

std::pair<std::string, std::string> SynthTasks::ports() const {
    const std::lock_guard lock(mutex);
    return chosenPorts;
}

bool SynthTasks::connect(const std::string& input, const std::string& output) {
    if (!start([](const State&) { return true; }, [=, this] { connectJob(input, output); })) return false;
    const std::lock_guard lock(mutex); // now rather than in the job, as a project may be saved right away
    chosenPorts = {input, output};
    return true;
}
bool SynthTasks::backUp() {
    return start([](const State& s) { return s.connected; }, [this] { backUpJob(); });
}
bool SynthTasks::mapParameters() {
    return start([](const State& s) { return s.connected && s.backedUp; }, [this] { mapJob(); });
}

bool SynthTasks::audition(const p6::Program& program, std::optional<p6::Slot> slot) {
    return start([this](const State&) { return auditionPossible(); }, [=, this] { auditionJob(program, slot); });
}
bool SynthTasks::goBack(std::optional<p6::Slot> slot) {
    return start([this](const State& s) { return s.connected && original; }, [=, this] { goBackJob(slot); });
}
bool SynthTasks::keepTrial() {
    const std::lock_guard lock(mutex);
    if (current.busy) return false;
    endTrial();
    return true;
}

std::optional<SynthTasks::Trial> SynthTasks::trial() const {
    const std::lock_guard lock(mutex);
    if (!original || !trying) return {};
    return Trial{*original, *trying, sync.sound() && *sync.sound() != heard, askedAbout.has_value()};
}

// Call with the mutex locked.
void SynthTasks::endTrial() {
    original.reset();
    trying.reset();
    askedAbout.reset();
}

// Call with the mutex locked. Not before a program chosen on the synth has been read.
bool SynthTasks::auditionPossible() const { return current.connected && !current.busy && (trying || sync.sound()); }

bool SynthTasks::start(const std::function<bool(const State&)>& allowed, std::function<void()> job) {
    {
        const std::lock_guard lock(mutex);
        if (current.busy || !allowed(current)) return false;
        current.busy = true;
        current.progress = 0;
        chosenBefore = current.timesChosen;
        cancelled = false;
        pending = std::move(job);
    }
    wake.notify_one();
    return true;
}

bool SynthTasks::edit(p6::ParameterChange change) {
    {
        const std::lock_guard lock(mutex);
        if (current.busy || !current.connected || !sync.edit(change)) return false;
        askedAbout.reset(); // a different sound now, so ask again
        woken = true;
    }
    wake.notify_one();
    return true;
}

std::optional<p6::Program> SynthTasks::sound() const {
    const std::lock_guard lock(mutex);
    return sync.sound();
}

// Applied right away, so that this change and those made on screen count in the order they happened.
void SynthTasks::synthChanged(const SynthEvent& event) {
    {
        const std::lock_guard lock(mutex);
        if (event.channelHints != 0) channelHints |= event.channelHints;
        else if (event.programChanged) {
            const bool same = switchedTo && event.program == switchedTo->program && (!event.slot || event.slot == switchedTo);
            if (same && Clock::now() - switchedAt < kEcho) return; // not a new choice
            sync.programChanged();
            endTrial(); // like any unsaved sound on the synth, the original is gone now
            current.slot = event.slot;
            ++current.timesChosen;
        }
        else {
            sync.receive(event.change);
            askedAbout.reset();
        }
        ++changesSeen;
        lastChange = Clock::now();
        woken = true;
    }
    wake.notify_one();
}

void SynthTasks::run() {
    for (;;) {
        std::function<void()> job;
        {
            std::unique_lock lock(mutex);
            const auto ready = [this] { return woken || quit || pending; };
            if (live == Live::Off) wake.wait(lock, ready);
            else wake.wait_until(lock, nextStep, ready);
            woken = false;
            if (quit) return;
            job = std::exchange(pending, nullptr);
        }
        try {
            if (job) runJob(job);
            else if (live != Live::Off) followSynth();
        } catch (const std::exception& e) {
            say(std::string("Something went wrong: ") + e.what());
            nextStep = Clock::now() + kReconnect;
        }
    }
}

void SynthTasks::runJob(const std::function<void()>& work) {
    try {
        work();
    } catch (const std::exception& e) {
        say(std::string("Something went wrong: ") + e.what());
    }
    nextStep = nextRead = quietAfter = Clock::now();
    const std::lock_guard lock(mutex);
    sync.programChanged(); // the sound may be a different one now: start from what the synth has
    current.busy = false;
    current.progress = 0;
}

void SynthTasks::followSynth() {
    if (live == Live::Lost) {
        const bool back = link.portsPresent() && link.identify();
        nextStep = Clock::now() + kReconnect; // counted from now, as asking takes a while
        if (!back) return;
        say("The synth is back.");
        setConnected(true);
    }
    if (Clock::now() >= nextPortCheck) {
        if (!link.portsPresent()) return connectionLost();
        nextPortCheck = Clock::now() + kPortCheck;
    }
    checkChannel();

    std::optional<p6::ParameterChange> change;
    if (Clock::now() >= nextSend) {
        const std::lock_guard lock(mutex);
        change = sync.takeNext();
    }
    if (change) {
        link.sendParameter(*change);
        nextSend = Clock::now() + kSendSpacing;
        quietAfter = Clock::now() + kQuiet;
    }

    bool read = false;
    int seen = 0;
    {
        const std::lock_guard lock(mutex);
        if (Clock::now() >= quietSince()) {
            read = sync.needsRead() && Clock::now() >= nextRead;
            if (!read && !sync.hasNext()) sync.settle();
        }
        seen = changesSeen;
    }
    if (read) readSound(seen);
    if (live == Live::Lost) return;

    const std::lock_guard lock(mutex);
    nextStep = nextPortCheck;
    if (channelHints != 0) nextStep = std::min(nextStep, nextChannelCheck);
    if (sync.needsRead()) nextStep = std::min(nextStep, std::max(quietSince(), nextRead));
    if (sync.hasNext()) nextStep = std::min(nextStep, nextSend);
    else if (!sync.settled()) nextStep = std::min(nextStep, quietSince());
}

// Someone may have changed the MIDI channel on the synth.
void SynthTasks::checkChannel() {
    unsigned hints = 0;
    {
        const std::lock_guard lock(mutex);
        if (channelHints == 0 || Clock::now() < nextChannelCheck) return;
        hints = channelHints;
    }
    const bool changed = link.channelChanged(hints);
    nextChannelCheck = Clock::now() + kChannelCheck;
    const std::lock_guard lock(mutex);
    channelHints &= ~hints; // only now, as more of them arrived while we were asking
    if (!changed) return;
    sync.programChanged(); // we have missed what it sent there, so read the sound again
    log.push_back("The synth's MIDI channel is now " + link.channelName() + ".");
}

// When both sides have been quiet for a moment. Call with the mutex locked.
SynthTasks::Clock::time_point SynthTasks::quietSince() const { return std::max(quietAfter, lastChange + kQuiet); }

// Only at the start and after a program change, never because of an edit.
// seen: the value of changesSeen when we decided to read.
void SynthTasks::readSound(int seen) {
    const int reopened = link.timesReopened();
    auto program = link.requestEditBuffer();
    if (!program) {
        if (!link.identify()) return connectionLost(); // this also reopens the ports if needed
        if (!dumpsMissing) program = link.requestEditBuffer();
    }
    if (!program) {
        // Not a lost connection: reconnecting would only repeat this forever.
        if (!std::exchange(dumpsMissing, true))
            say("The synth answers but does not send its sound. This happens when another program, such as Ableton, "
                "sends it clock or its own messages back. Turn off Track for the Prophet input and Sync for both "
                "Prophet ports there. MIDI SysEx in the synth's Globals must be set to USB.");
        nextRead = Clock::now() + kReadRetry;
        return;
    }
    if (std::exchange(dumpsMissing, false)) say("The synth sends its sound again.");

    const std::lock_guard lock(mutex);
    if (link.timesReopened() != reopened) return sync.programChanged(); // we may have missed that it did
    if (changesSeen == seen) sync.load(*program); // else the answer may be older than the change: read again
}

void SynthTasks::connectionLost() {
    say("The synth stopped answering. Trying to reconnect...");
    link.close(); // the ports may come back as new ones
    setConnected(false);
    live = Live::Lost;
    nextStep = Clock::now() + kReconnect;
}

// Starts without a sound in either case: after a gap, the old one may be wrong.
void SynthTasks::setConnected(bool connected) {
    live = connected ? Live::On : Live::Off;
    dumpsMissing = false;
    nextSend = nextRead = nextChannelCheck = quietAfter = Clock::now();
    nextPortCheck = Clock::now() + kPortCheck;
    const std::lock_guard lock(mutex);
    current.connected = connected;
    current.slot.reset();
    channelHints = 0;
    sync.reset();
    if (connected) sync.requestRead();
}

p6::Progress SynthTasks::progress() {
    return [this](int done, int total) {
        const std::lock_guard lock(mutex);
        current.progress = static_cast<double>(done) / total;
        return !cancelled;
    };
}

void SynthTasks::connectJob(const std::string& input, const std::string& output) {
    setConnected(false);
    {
        const std::lock_guard lock(mutex);
        current.backedUp = false;
    }
    if (const auto error = link.open(input, output); !error.empty()) return say(error);
    auto id = link.identify();
    if (!id) id = link.identify(); // one lost message should not look like a missing synth
    if (!id) return say("No answer from a Prophet-6. Check the ports, the cable and the Globals settings above.");
    say("Connected. The synth reports OS " + std::to_string(id->versionMajor) + "." + std::to_string(id->versionMinor)
        + "." + std::to_string(id->versionPatch) + ". Next, make a backup.");
    const auto globals = link.requestGlobals();
    if (globals && globals->size() > p6::kGlobalParamReceive) {
        if ((*globals)[p6::kGlobalParamTransmit] != p6::kParamReceiveNrpn)
            say("Param Xmit does not seem to be set to NR, so knobs turned on the synth will not show here.");
        if ((*globals)[p6::kGlobalParamReceive] != p6::kParamReceiveNrpn)
            say("Param Rcv is not set to NR, so the synth will ignore changes made here.");
    }
    setConnected(true);
}

void SynthTasks::backUpJob() {
    say("Reading all 1000 programs. The synth steps through them, then gets the current sound back. "
        "Stored programs are not changed.");
    const auto r = p6::backupPrograms(link, 3, progress());
    if (!r.started) return say("The synth did not send its current sound, so the backup was not started. "
                               "If Ableton or another program is playing, stop it and try again.");
    say(r.restored ? "The current sound is back, although the synth may show another program number."
                   : "Could not confirm that the current sound is back. Reselect the program on the synth.");
    if (r.saved == 0) return say("No programs were read, so no file was saved.");

    const auto file = newFile(r.complete() ? "Prophet-6 backup" : "Prophet-6 INCOMPLETE backup", ".syx");
    if (!save(file, r.syx)) return;
    say("Saved " + std::to_string(r.saved) + " programs to " + pathText(file));
    if (!r.complete()) return say("This backup is incomplete. Run it again before going on.");
    const std::lock_guard lock(mutex);
    current.backedUp = true;
}

void SynthTasks::auditionJob(const p6::Program& program, std::optional<p6::Slot> slot) {
    const auto before = readBeforeTrial();
    if (!before) return;
    const auto switched = slot ? switchTo(*slot, program, before) : Switched::No;
    if (chosenSince()) return; // the synth has the last word
    auto now = program;
    if (switched != Switched::Yes) {
        link.sendEditBuffer(program);
        now = link.requestEditBuffer().value_or(program);
    }
    if (slot && switched == Switched::No)
        say("The synth did not switch to program " + p6::slotText(*slot) + ". You hear its sound, but the display keeps the old number.");
    if (switched == Switched::OtherContent)
        say("Program " + p6::slotText(*slot) + " on the synth has changed since this backup. You hear the one from the backup.");
    const std::lock_guard lock(mutex);
    if (current.timesChosen != chosenBefore) return;
    trying = Sound{program, slot};
    heard = now;
    if (switched != Switched::No) current.slot = switched == Switched::Unknown ? std::nullopt : slot;
}

// Whether a program was chosen on the synth since the job was asked for.
bool SynthTasks::chosenSince() const {
    const std::lock_guard lock(mutex);
    return current.timesChosen != chosenBefore;
}

// Reads the sound from the synth, because our copy lacks what the synth does not
// tell us, such as new sequencer steps. Empty if it must not be replaced now.
std::optional<p6::Program> SynthTasks::readBeforeTrial() {
    for (int round = 0; round < 2; ++round) { // the second one repeats the edits, as followSynth() would
        const auto next = [this] { const std::lock_guard lock(mutex); return sync.takeNext(); };
        while (const auto change = next()) link.setParameter(*change);
        const std::lock_guard lock(mutex);
        sync.settle();
    }
    std::optional<p6::Program> sound;
    for (int attempt = 0; attempt < 3 && !sound; ++attempt) sound = link.requestEditBuffer();
    if (!sound) {
        say("The synth did not send its current sound, so it was not replaced.");
        return {};
    }
    const std::lock_guard lock(mutex);
    if (current.timesChosen != chosenBefore) return {};
    if (!trying) original = Sound{*sound, current.slot};
    else if (*sound != heard && *sound != original->program && askedAbout != sound) {
        askedAbout = sound;
        log.push_back("You have edited " + sound->name() + " while trying it. Press Keep this one to go on with it, "
                      "or choose the other program again to drop your edits.");
        return {};
    }
    askedAbout.reset();
    return sound;
}

// Switches the synth to a stored program and reads back what it then plays.
SynthTasks::Switched SynthTasks::switchTo(p6::Slot slot, const p6::Program& expected, const std::optional<p6::Program>& before) {
    {
        const std::lock_guard lock(mutex);
        switchedTo = slot;
        switchedAt = Clock::now();
    }
    link.selectProgram(slot);
    std::optional<p6::Program> now;
    for (const auto wait : {150ms, 350ms}) { // the synth needs a moment to load it
        std::this_thread::sleep_for(wait);
        now = link.requestEditBuffer();
        if (now == expected) return Switched::Yes;
    }
    if (!now || !before) return Switched::Unknown;
    return now == before ? Switched::No : Switched::OtherContent;
}

void SynthTasks::goBackJob(std::optional<p6::Slot> slot) {
    p6::Program sound;
    bool alreadyThere = false; // such as after trying the stored version of an edited program
    {
        const std::lock_guard lock(mutex);
        if (!original) return;
        sound = original->program;
        if (original->slot) slot = original->slot;
        alreadyThere = current.slot == slot;
    }
    auto switched = Switched::No;
    if (slot) switched = switchTo(*slot, sound, link.requestEditBuffer());
    bool back = switched == Switched::Yes;
    for (int attempt = 0; attempt < 3 && !back; ++attempt) { // it has unsaved changes, or no number
        if (chosenSince()) return;
        link.sendEditBuffer(sound);
        back = link.requestEditBuffer() == sound;
    }
    if (!back) return say("Could not confirm that your sound is back. Try again.");
    if (slot && switched == Switched::No && !alreadyThere) say("Your sound is back, but the synth did not switch to program " + p6::slotText(*slot) + ".");
    const std::lock_guard lock(mutex);
    if (current.timesChosen != chosenBefore) return;
    endTrial();
    if (switched != Switched::No) current.slot = switched == Switched::Unknown ? std::nullopt : slot;
}

void SynthTasks::mapJob() {
    const auto globals = link.requestGlobals();
    if (globals && globals->size() > p6::kGlobalParamReceive
        && (*globals)[p6::kGlobalParamReceive] != p6::kParamReceiveNrpn)
        return say("Param Rcv is not set to NR, so the synth would ignore us. Change it in Globals and try again.");

    say("Finding where each parameter is stored. The current sound will change, then be put back. "
        "Do not touch the synth.");
    const auto r = p6::mapParameters(link, p6::programParameters(), 3, progress());
    if (r.entries.empty()) return say("Nothing was mapped. The current sound was not changed.");

    int mapped = 0;
    std::ostringstream csv;
    csv << "nrpn,id,status,offsets\n";
    for (const auto& e : r.entries) {
        mapped += e.status == p6::MapStatus::Mapped;
        csv << e.nrpn << "," << p6::findParameter(e.nrpn)->id << "," << describe(e.status) << ",";
        for (std::size_t i = 0; i < e.offsets.size(); ++i) csv << (i ? " " : "") << e.offsets[i];
        csv << "\n";
    }
    const auto content = csv.str();
    const auto file = newFile("Prophet-6 byte map", ".csv");
    if (save(file, p6::Bytes(content.begin(), content.end())))
        say("Mapped " + std::to_string(mapped) + " of " + std::to_string(p6::programParameters().size())
            + " parameters. Report: " + pathText(file));
    say(r.restored ? "The original sound is back."
                   : "Could not confirm that the original sound is back. Reselect the program on the synth; "
                     "stored programs were not touched.");
}

std::filesystem::path SynthTasks::newFile(const std::string& prefix, const std::string& extension) const {
    const auto now = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, " %Y-%m-%d %H-%M-%S", std::localtime(&now));
    auto file = folder / (prefix + stamp + extension);
    for (int i = 2; std::filesystem::exists(file); ++i)
        file = folder / (prefix + stamp + " (" + std::to_string(i) + ")" + extension);
    return file;
}

// Reads the file back, so "saved" always means the bytes are really there.
bool SynthTasks::save(const std::filesystem::path& file, const p6::Bytes& data) {
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    {
        std::ofstream out(file, std::ios::binary);
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    std::ifstream in(file, std::ios::binary);
    const p6::Bytes check{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (check == data) return true;
    say("Could not write " + pathText(file) + " correctly. Do not rely on it.");
    return false;
}
