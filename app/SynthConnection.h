#pragma once
#include "p6/SynthLink.h"
#include <array>
#include <atomic>
#include <bitset>
#include <condition_variable>
#include <libremidi/libremidi.hpp>
#include <memory>
#include <mutex>
#include <string>

struct PortNames {
    std::vector<std::string> inputs, outputs; // as seen from the computer
    bool operator==(const PortNames&) const = default;
};
PortNames listPorts();

// Something changed on the synth itself.
struct SynthEvent {
    bool programChanged = false;
    std::optional<p6::Slot> slot; // the program chosen, if its bank is known
    int program = -1; // 0-99 in its bank, if a program changed
    unsigned channelHints = 0;  // not 0: the synth may use another MIDI channel now, see channelChanged()
    p6::ParameterChange change; // if neither of these
};

// A MIDI connection to one Prophet-6. The request functions block, so call them
// from a worker thread, one at a time.
class SynthConnection : public p6::SynthLink {
public:
    // onEvent is called on the MIDI thread, in the order the messages arrive.
    explicit SynthConnection(std::function<void(const SynthEvent&)> onEvent = {}) : notify(std::move(onEvent)) {}
    ~SynthConnection() override { close(); }

    // Returns an error text, or an empty string if both ports opened.
    std::string open(const std::string& input, const std::string& output);
    void close();
    bool isOpen() const { return in != nullptr && out != nullptr; }
    int timesReopened() const { return reopened; } // for tests and diagnostics

    // Whether the computer still lists both ports. Sends nothing to the synth.
    bool portsPresent() const;

    // Asks who is there and adopts the synth's MIDI channel.
    std::optional<p6::Message> identify();
    std::optional<p6::Bytes> requestGlobals();

    // Asks the synth for its MIDI channel and adopts it. True if it is a new one. If not, the
    // channels in hints (from the events) belong to something else and give no more hints.
    bool channelChanged(unsigned hints);
    std::string channelName() const { return listenTo < 0 ? "all" : std::to_string(listenTo + 1); }

    // Sends a note or playing controller on the synth's channel, or MIDI clock. For any thread. Does
    // nothing until the synth has been identified. Notes still held when the ports are
    // closed are released, because their ends might get lost.
    void play(const std::array<std::uint8_t, 3>& message);

    void sendParameter(p6::ParameterChange change);         // does not wait
    void setParameter(p6::ParameterChange change) override; // waits until it has taken effect
    std::optional<p6::Program> requestEditBuffer() override;
    std::optional<p6::Program> requestProgram(p6::Slot slot) override;
    void sendEditBuffer(const p6::Program& program) override;
    void selectProgram(p6::Slot slot); // like choosing it on the synth; does not wait

private:
    using Filter = std::function<bool(const p6::Message&)>;
    std::optional<p6::Message> request(const p6::Bytes& message, Filter wanted);
    std::optional<p6::Message> exchange(const p6::Bytes& message, Filter wanted);
    bool resync();
    std::string openPorts();
    void send(const p6::Bytes& message);
    void sendNow(const p6::Bytes& message); // with outMutex locked
    void releaseHeld();                      // with outMutex locked
    void received(const libremidi::message& message);

    std::unique_ptr<libremidi::midi_in> in;
    std::unique_ptr<libremidi::midi_out> out; // changed and used only with outMutex locked
    std::mutex outMutex;
    std::bitset<128> held; // notes; this and the next two only with outMutex locked
    bool pedal = false;
    std::string inputName, outputName;
    bool known = false;              // the synth has been identified on these ports
    std::atomic<int> channel{0};     // 0-15, for sending
    std::atomic<int> listenTo{0}; // 0-15, or -1 for all channels
    std::atomic<unsigned> strangers{0}; // a bit for each channel known to be used by something else
    bool needsSync = false; // the last request got no answer, so a late one may still come
    int reopened = 0;
    std::atomic<int> bank{-1}; // last named by the synth; -1 if unknown

    const std::function<void(const SynthEvent&)> notify;
    std::array<p6::NrpnDecoder, 16> decoders; // MIDI thread only while the port is open

    std::mutex mutex;
    std::condition_variable arrived;
    Filter filter; // set only while a request is waiting
    std::optional<p6::Message> reply;
};
