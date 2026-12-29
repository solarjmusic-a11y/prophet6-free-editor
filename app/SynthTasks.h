#pragma once
#include "SynthConnection.h"
#include "p6/LiveSync.h"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <thread>

// Owns the worker thread, the only one that talks to the synth. It runs one long
// job at a time, and between jobs keeps the current sound in step with the synth.
// The window polls state(), sound() and takeLog(), so nothing here needs to know
// about the user interface.
class SynthTasks {
public:
    struct State {
        bool busy = false, connected = false, backedUp = false;
        double progress = 0;
    };

    explicit SynthTasks(std::filesystem::path outputFolder);
    ~SynthTasks(); // cancels, then waits until the original sound is back

    // Each returns false, and does nothing, if it is not allowed right now.
    bool connect(const std::string& input, const std::string& output);
    bool backUp();
    bool mapParameters(); // only after a complete backup
    void cancel() { cancelled = true; }

    // Changes the current sound, here at once and on the synth a moment later.
    // Stored programs are not touched. False while a job runs, before the sound
    // has been read, or if the value is not allowed.
    bool edit(p6::ParameterChange change);
    std::optional<p6::Program> sound() const; // empty until it has been read

    State state() const;
    void say(const std::string& line);
    std::vector<std::string> takeLog();

private:
    using Clock = std::chrono::steady_clock;

    bool start(bool (*allowed)(const State&), std::function<void()> job);
    void run();
    void synthChanged(const SynthEvent& event); // called on the MIDI thread
    void runJob(const std::function<void()>& work);
    void followSynth(); // one short step; sets nextStep
    Clock::time_point nextRead() const;
    void readSound(int seen);
    bool stillThere();
    void connectionLost();
    void setConnected(bool connected);
    void connectJob(const std::string& input, const std::string& output);
    void backUpJob();
    void mapJob();
    p6::Progress progress();
    std::filesystem::path newFile(const std::string& prefix, const std::string& extension) const;
    bool save(const std::filesystem::path& file, const p6::Bytes& data);

    const std::filesystem::path folder;
    std::atomic<bool> cancelled{false};

    mutable std::mutex mutex; // guards this group
    std::condition_variable wake;
    bool woken = false, quit = false;
    std::function<void()> pending; // the job to run next
    State current;
    p6::LiveSync sync;
    int changesSeen = 0; // made on the synth
    Clock::time_point lastChange;
    std::vector<std::string> log;

    // Used by the worker only. The link is destroyed before the group above, which it calls into.
    enum class Live { Off, On, Lost } live = Live::Off;
    bool dumpsMissing = false; // the synth answers, but does not send its sound
    Clock::time_point nextStep, nextSend, readAfter, lastAnswer, dumpRetryAt;
    SynthConnection link;

    std::thread worker; // last, so it starts when everything else exists
};

std::filesystem::path defaultBackupFolder();
