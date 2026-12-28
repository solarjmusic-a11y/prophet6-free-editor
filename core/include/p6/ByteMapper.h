#pragma once
#include "p6/Nrpn.h"
#include "p6/Parameters.h"
#include "p6/Program.h"
#include <optional>

namespace p6 {

// The blocking operations the mapper needs. Implemented by the simulator in
// tests and by the MIDI connection for real hardware.
class SynthLink {
public:
    virtual ~SynthLink() = default;
    virtual void setParameter(ParameterChange change) = 0;
    virtual std::optional<Program> requestEditBuffer() = 0; // empty on timeout or damaged reply
    virtual void sendEditBuffer(const Program& program) = 0;
};

enum class MapStatus {
    Mapped,     // exactly one byte followed the parameter
    Ambiguous,  // several bytes followed it
    Encoded,    // bytes changed, but not to the values we sent
    NoChange,   // nothing changed: Param Rcv is probably not set to NR
    NoResponse
};

struct MapEntry {
    int nrpn = 0;
    MapStatus status = MapStatus::NoResponse;
    std::vector<std::size_t> offsets;
};

struct MapReport {
    std::vector<MapEntry> entries;
    bool restored = false; // the original edit buffer was sent back and verified
};

// Finds where each parameter is stored by setting it to its lowest and highest
// value and comparing the edit buffer. Only touches the edit buffer, never the
// stored programs, and puts the original sound back at the end.
MapReport mapParameters(SynthLink& link, const std::vector<Parameter>& parameters, int attempts = 3);

} // namespace p6
