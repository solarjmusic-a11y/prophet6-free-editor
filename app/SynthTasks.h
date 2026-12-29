#pragma once
#include "SynthConnection.h"
#include <atomic>
#include <filesystem>
#include <thread>

// Runs the long jobs on a worker thread. The window polls state() and takeLog(),
// so nothing here needs to know about the user interface.
class SynthTasks {
public:
    struct State {
        bool busy = false, connected = false, backedUp = false;
        double progress = 0;
    };

    explicit SynthTasks(std::filesystem::path outputFolder) : folder(std::move(outputFolder)) {}
    ~SynthTasks(); // cancels, then waits until the original sound is back

    // Each returns false, and does nothing, if it is not allowed right now.
    bool connect(const std::string& input, const std::string& output);
    bool backUp();
    bool mapParameters(); // only after a complete backup
    void cancel() { cancelled = true; }

    State state() const;
    void say(const std::string& line);
    std::vector<std::string> takeLog();

private:
    bool start(std::function<void()> job);
    void connectJob(const std::string& input, const std::string& output);
    void backUpJob();
    void mapJob();
    p6::Progress progress();
    std::filesystem::path newFile(const std::string& prefix, const std::string& extension) const;
    bool save(const std::filesystem::path& file, const p6::Bytes& data);

    const std::filesystem::path folder;
    SynthConnection link; // used by the worker only
    std::thread worker;
    std::atomic<bool> cancelled{false};
    mutable std::mutex mutex; // guards current and log
    State current;
    std::vector<std::string> log;
};

std::filesystem::path defaultBackupFolder();
