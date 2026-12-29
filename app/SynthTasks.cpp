#include "SynthTasks.h"
#include "p6/Backup.h"
#include "p6/ByteMapper.h"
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
constexpr auto kSendSpacing = 10ms;  // between parameter changes; the synth's limit is unknown
constexpr auto kQuiet = 300ms;       // without changes, before the sound is read again
constexpr auto kCheckInterval = 2s;  // how often an idle synth is asked whether it is still there
constexpr auto kRetry = 1s;          // between attempts to reconnect

std::string text(const std::filesystem::path& p) {
    const auto u = p.u8string();
    return {u.begin(), u.end()};
}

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
    : folder(std::move(outputFolder)), link([this] { wakeUp(); }), worker([this] { run(); }) {}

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
    return current;
}

void SynthTasks::say(const std::string& line) {
    const std::lock_guard lock(mutex);
    log.push_back(line);
}

std::vector<std::string> SynthTasks::takeLog() {
    const std::lock_guard lock(mutex);
    return std::exchange(log, {});
}

bool SynthTasks::connect(const std::string& input, const std::string& output) {
    return start([=, this] { connectJob(input, output); });
}
bool SynthTasks::backUp() { return state().connected && start([this] { backUpJob(); }); }
bool SynthTasks::mapParameters() {
    const auto s = state();
    return s.connected && s.backedUp && start([this] { mapJob(); });
}

bool SynthTasks::start(std::function<void()> job) {
    {
        const std::lock_guard lock(mutex);
        if (current.busy) return false;
        current.busy = true;
        current.progress = 0;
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
        woken = true;
    }
    wake.notify_one();
    return true;
}

std::optional<p6::Program> SynthTasks::sound() const {
    const std::lock_guard lock(mutex);
    return sync.sound();
}

void SynthTasks::wakeUp() {
    {
        const std::lock_guard lock(mutex);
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
            job = std::exchange(pending, nullptr);
            if (!job && quit) return;
        }
        try {
            if (job) runJob(job);
            else if (live != Live::Off) followSynth();
        } catch (const std::exception& e) {
            say(std::string("Something went wrong: ") + e.what());
            nextStep = Clock::now() + kRetry;
        }
    }
}

void SynthTasks::runJob(const std::function<void()>& work) {
    try {
        work();
    } catch (const std::exception& e) {
        say(std::string("Something went wrong: ") + e.what());
    }
    // The job may have changed the sound, or missed a change made on the synth.
    takeSynthEvents();
    nextStep = readAfter = lastAnswer = Clock::now();
    const std::lock_guard lock(mutex);
    sync.requestRead();
    current.busy = false;
    current.progress = 0;
}

void SynthTasks::followSynth() {
    if (live == Live::Lost) {
        nextStep = Clock::now() + kRetry;
        if (!link.identify()) return;
        say("The synth is back.");
        setConnected(true);
        const std::lock_guard lock(mutex);
        sync.requestRead();
    }

    takeSynthEvents();
    std::optional<p6::ParameterChange> change;
    bool readNeeded = false;
    if (Clock::now() >= nextSend) {
        const std::lock_guard lock(mutex);
        change = sync.takeNext();
    }
    if (change) {
        link.sendParameter(*change);
        nextSend = Clock::now() + kSendSpacing;
        readAfter = Clock::now() + kQuiet;
    }
    {
        const std::lock_guard lock(mutex);
        readNeeded = sync.needsRead();
    }
    if (readNeeded && Clock::now() >= readAfter && Clock::now() >= nextSend) readSound();
    else if (Clock::now() >= lastAnswer + kCheckInterval && !stillThere()) connectionLost();
    if (live == Live::Lost) return;

    const std::lock_guard lock(mutex);
    nextStep = lastAnswer + kCheckInterval;
    if (sync.needsRead()) nextStep = std::min(nextStep, std::max(readAfter, nextSend));
    if (sync.hasNext()) nextStep = std::min(nextStep, nextSend);
}

void SynthTasks::takeSynthEvents() {
    const auto events = link.takeEvents();
    const bool gap = std::exchange(timesReopened, link.timesReopened()) != link.timesReopened();
    if (events.empty() && !gap) return;
    const std::lock_guard lock(mutex);
    if (gap) sync.programChanged(); // we may have missed that it did
    for (const auto& e : events) {
        if (e.programChanged) sync.programChanged();
        else sync.receive(e.change);
    }
    readAfter = Clock::now() + kQuiet;
}

void SynthTasks::readSound() {
    auto program = link.requestEditBuffer();
    if (!program) program = link.requestEditBuffer(); // the second try also reopens the ports if needed
    if (!program) return connectionLost();
    lastAnswer = Clock::now();

    // Messages arrive in order. If the program changed before this answer came,
    // the answer may still be the old sound, so read again.
    // The same goes for a connection that had to be reopened.
    const auto events = link.takeEvents();
    const bool gap = std::exchange(timesReopened, link.timesReopened()) != link.timesReopened();
    std::vector<int> refused;
    {
        const std::lock_guard lock(mutex);
        if (gap || std::any_of(events.begin(), events.end(), [](const SynthEvent& e) { return e.programChanged; })) {
            sync.programChanged();
        } else {
            refused = sync.load(*program);
            for (const auto& e : events) sync.receive(e.change);
        }
    }
    readAfter = Clock::now() + kQuiet;
    for (const int nrpn : refused)
        say(std::string("The synth did not accept a change of ") + p6::findParameter(nrpn)->name
            + ". Is Param Rcv set to NR?");
}

bool SynthTasks::stillThere() {
    if (!link.identify()) {
        if (!link.identify()) return false;
        const std::lock_guard lock(mutex);
        sync.requestRead(); // something may have been missed
    }
    takeSynthEvents();
    lastAnswer = Clock::now();
    return true;
}

void SynthTasks::connectionLost() {
    say("The synth stopped answering. Trying to reconnect...");
    setConnected(false);
    live = Live::Lost;
    nextStep = Clock::now() + kRetry;
}

// Starts without a sound in either case: after a gap, the old one may be wrong.
void SynthTasks::setConnected(bool connected) {
    live = connected ? Live::On : Live::Off;
    nextSend = readAfter = lastAnswer = Clock::now();
    const std::lock_guard lock(mutex);
    current.connected = connected;
    sync.reset();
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
    say("Reading all 1000 programs. Nothing is written to the synth.");
    const auto r = p6::backupPrograms(link, 3, progress());
    if (r.saved == 0) return say("No programs were read, so no file was saved.");

    const auto file = newFile(r.complete() ? "Prophet-6 backup" : "Prophet-6 INCOMPLETE backup", ".syx");
    if (!save(file, r.syx)) return;
    say("Saved " + std::to_string(r.saved) + " programs to " + text(file));
    if (!r.complete()) return say("This backup is incomplete. Run it again before going on.");
    const std::lock_guard lock(mutex);
    current.backedUp = true;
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
            + " parameters. Report: " + text(file));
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
    say("Could not write " + text(file) + " correctly. Do not rely on it.");
    return false;
}
