#pragma once
#include "p6/SynthLink.h"
#include <array>
#include <atomic>
#include <chrono>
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
    p6::ParameterChange change; // if the program is still the same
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

    // Asks who is there and adopts the synth's MIDI channel.
    std::optional<p6::Message> identify();
    std::optional<p6::Bytes> requestGlobals();

    void sendParameter(p6::ParameterChange change);         // does not wait
    void setParameter(p6::ParameterChange change) override; // waits until it has taken effect
    std::optional<p6::Program> requestEditBuffer() override { return requestEditBuffer(kReplyTimeout); }
    std::optional<p6::Program> requestEditBuffer(std::chrono::milliseconds timeout);
    std::optional<p6::Program> requestProgram(p6::Slot slot) override;
    void sendEditBuffer(const p6::Program& program) override;

private:
    using Filter = std::function<bool(const p6::Message&)>;
    static constexpr std::chrono::milliseconds kReplyTimeout{1500}; // a dump takes about 0.4 s over a DIN cable
    std::optional<p6::Message> request(const p6::Bytes& message, Filter wanted, std::chrono::milliseconds timeout = kReplyTimeout);
    std::optional<p6::Message> exchange(const p6::Bytes& message, Filter wanted, std::chrono::milliseconds timeout = kReplyTimeout);
    bool resync();
    std::string openPorts();
    void send(const p6::Bytes& message);
    void received(const libremidi::message& message);

    std::unique_ptr<libremidi::midi_in> in;
    std::unique_ptr<libremidi::midi_out> out;
    std::string inputName, outputName;
    int channel = 0;        // 0-15, for sending
    std::atomic<int> listenTo{0}; // 0-15, or -1 for all channels
    bool needsSync = false; // the last request got no answer, so a late one may still come
    int reopened = 0;

    const std::function<void(const SynthEvent&)> notify;
    std::array<p6::NrpnDecoder, 16> decoders; // MIDI thread only while the port is open

    std::mutex mutex;
    std::condition_variable arrived;
    Filter filter; // set only while a request is waiting
    std::optional<p6::Message> reply;
};
