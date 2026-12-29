#pragma once
#include "p6/Nrpn.h"
#include "p6/SysEx.h"
#include <functional>
#include <optional>

namespace p6 {

// Blocking operations on a synth. Implemented by the simulator in tests and by
// the MIDI connection for real hardware. Requests return nothing on a timeout
// or a damaged reply.
class SynthLink {
public:
    virtual ~SynthLink() = default;
    virtual void setParameter(ParameterChange change) = 0;
    virtual std::optional<Program> requestEditBuffer() = 0;
    virtual std::optional<Program> requestProgram(Slot slot) = 0;
    virtual void sendEditBuffer(const Program& program) = 0;
};

// Called with (done, total). Return false to cancel.
using Progress = std::function<bool(int, int)>;

} // namespace p6
