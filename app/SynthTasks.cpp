#include "SynthTasks.h"
#include "p6/Backup.h"
#include "p6/ByteMapper.h"
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#endif

namespace {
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

SynthTasks::~SynthTasks() {
    cancel();
    if (worker.joinable()) worker.join();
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
    }
    if (worker.joinable()) worker.join(); // the previous job has already finished
    cancelled = false;
    worker = std::thread([this, job = std::move(job)] {
        try {
            job();
        } catch (const std::exception& e) {
            say(std::string("Something went wrong: ") + e.what());
        }
        const std::lock_guard lock(mutex);
        current.busy = false;
        current.progress = 0;
    });
    return true;
}

p6::Progress SynthTasks::progress() {
    return [this](int done, int total) {
        const std::lock_guard lock(mutex);
        current.progress = static_cast<double>(done) / total;
        return !cancelled;
    };
}

void SynthTasks::connectJob(const std::string& input, const std::string& output) {
    {
        const std::lock_guard lock(mutex);
        current.connected = current.backedUp = false;
    }
    if (const auto error = link.open(input, output); !error.empty()) return say(error);
    const auto id = link.identify();
    if (!id) return say("No answer from a Prophet-6. Check the ports, the cable and the Globals settings above.");
    say("Connected. The synth reports OS " + std::to_string(id->versionMajor) + "." + std::to_string(id->versionMinor)
        + "." + std::to_string(id->versionPatch) + ". Next, make a backup.");
    const std::lock_guard lock(mutex);
    current.connected = true;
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
