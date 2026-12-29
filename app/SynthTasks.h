#pragma once
#include "ClockSender.h"
#include "SynthConnection.h"
#include "p6/LiveSync.h"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <thread>

// Owns the worker thread, the only one that talks to the synth. It runs one long
// job at a time, and between jobs keeps the current sound in step with the synth.
// The window polls state(), sound() and logSince(), so nothing here needs to know
// about the user interface.
class SynthTasks {
public:
    struct State {
        bool busy = false, connected = false, backedUp = false;
        bool canAudition = false;
        bool auditioning = false; // endAudition() can put the sound from before back
        double progress = 0;
    };

    explicit SynthTasks(std::filesystem::path outputFolder);
    ~SynthTasks(); // cancels, then waits until the original sound is back

    // Each returns false, and does nothing, if it is not allowed right now.
    bool connect(const std::string& input, const std::string& output);
    bool backUp();
    bool mapParameters(); // only after a complete backup

    // Plays a program without storing it: it replaces the current sound, which is kept first.
    // Stored programs are not touched. False also while there is no current sound to keep.
    // If the synth still holds it in the given slot, the synth selects that, as if chosen there, and its display follows.
    bool audition(const p6::Program& program, std::optional<p6::Slot> slot = {});
    bool endAudition(); // puts the sound from before the first audition back

    void cancel() { cancelled = true; }

    // Changes the current sound, here at once and on the synth a moment later.
    // Stored programs are not touched. False while a job runs, before the sound
    // has been read, or if the value is not allowed.
    bool edit(p6::ParameterChange change);
    std::optional<p6::Program> sound() const; // empty until it has been read

    // Notes and playing controllers, passed on at once from any thread, even while a job runs.
    void play(const std::array<std::uint8_t, 3>& message) { link.play(message); }

    // MIDI clock from the host's tempo. Off at first.
    void setClock(bool on);
    ClockSender& clock() { return clockSender; }

    State state() const;
    const std::filesystem::path& backupFolder() const { return folder; }
    std::pair<std::string, std::string> ports() const; // input and output of the last connect()
    void say(const std::string& line);
    std::vector<std::string> logSince(std::size_t& seen) const; // the lines after the first `seen`, which it updates

private:
    using Clock = std::chrono::steady_clock;

    bool start(const std::function<bool(const State&)>& allowed, std::function<void()> job);
    bool auditionPossible() const;
    void run();
    void synthChanged(const SynthEvent& event); // called on the MIDI thread
    void runJob(const std::function<void()>& work);
    void followSynth(); // one short step; sets nextStep
    Clock::time_point quietSince() const;
    void readSound(int seen);
    void checkChannel();
    void connectionLost();
    void setConnected(bool connected);
    void connectJob(const std::string& input, const std::string& output);
    void backUpJob();
    void mapJob();
    void auditionJob(const p6::Program& program, std::optional<p6::Slot> slot);
    bool keepSound();
    bool selectStored(p6::Slot slot, const p6::Program& program);
    void endAuditionJob();
    void forgetAudition();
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
    std::pair<std::string, std::string> chosenPorts;
    p6::LiveSync sync;
    std::optional<p6::Program> soundBefore; // while auditioning
    int changesSeen = 0; // made on the synth
    unsigned channelHints = 0; // that the synth's MIDI channel may be another one now
    Clock::time_point lastChange;
    std::vector<std::string> log;

    // Used by the worker only. The link is destroyed before the group above, which it calls into.
    enum class Live { Off, On, Lost } live = Live::Off;
    bool dumpsMissing = false; // the synth answers, but does not send its sound
    Clock::time_point nextStep, nextSend, nextRead, nextPortCheck, nextChannelCheck, quietAfter;
    SynthConnection link;
    ClockSender clockSender{[this](std::uint8_t status) { link.play({status, 0, 0}); }};

    std::thread worker; // last, so it starts when everything else exists
};

std::filesystem::path defaultBackupFolder();
