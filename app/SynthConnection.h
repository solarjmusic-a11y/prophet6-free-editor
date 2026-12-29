#pragma once
#include "p6/SynthLink.h"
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

// A MIDI connection to one Prophet-6. The request functions block, so call them
// from a worker thread, one at a time.
class SynthConnection : public p6::SynthLink {
public:
    ~SynthConnection() override { close(); }

    // Returns an error text, or an empty string if both ports opened.
    std::string open(const std::string& input, const std::string& output);
    void close();
    bool isOpen() const { return in != nullptr && out != nullptr; }
    int timesReopened() const { return reopened; } // for tests and diagnostics

    // Asks who is there and adopts the synth's MIDI channel.
    std::optional<p6::Message> identify();
    std::optional<p6::Bytes> requestGlobals();

    void setParameter(p6::ParameterChange change) override;
    std::optional<p6::Program> requestEditBuffer() override;
    std::optional<p6::Program> requestProgram(p6::Slot slot) override;
    void sendEditBuffer(const p6::Program& program) override;

private:
    using Filter = std::function<bool(const p6::Message&)>;
    std::optional<p6::Message> request(const p6::Bytes& message, Filter wanted);
    std::optional<p6::Message> exchange(const p6::Bytes& message, Filter wanted);
    bool resync();
    std::string openPorts();
    void send(const p6::Bytes& message);
    void received(const libremidi::message& message);

    std::unique_ptr<libremidi::midi_in> in;
    std::unique_ptr<libremidi::midi_out> out;
    std::string inputName, outputName;
    int channel = 0;        // 0-15
    bool needsSync = false; // the last request got no answer, so a late one may still come
    int reopened = 0;

    std::mutex mutex;
    std::condition_variable arrived;
    Filter filter; // set only while a request is waiting
    std::optional<p6::Message> reply;
};
