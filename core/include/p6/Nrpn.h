#pragma once
#include <array>
#include <cstdint>
#include <optional>

namespace p6 {

constexpr int kMidiChannelNrpn = 1026; // a global: 0 = all, 1-16

struct ControlChange { std::uint8_t controller = 0, value = 0; };
struct ParameterChange { int nrpn = 0, value = 0; };

// Always the full four messages, as the manual recommends.
std::array<ControlChange, 4> encodeNrpn(ParameterChange change);

// Rebuilds parameter changes from a CC stream. Use one decoder per MIDI channel.
class NrpnDecoder {
public:
    std::optional<ParameterChange> process(ControlChange cc);
    void reset() { *this = NrpnDecoder{}; }
private:
    int numberMsb = -1, numberLsb = -1, valueMsb = -1;
};

} // namespace p6
