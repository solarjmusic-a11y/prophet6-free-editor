#include "p6/Nrpn.h"

namespace p6 {

std::array<ControlChange, 4> encodeNrpn(ParameterChange c) {
    const auto hi = [](int v) { return static_cast<std::uint8_t>((v >> 7) & 0x7F); };
    const auto lo = [](int v) { return static_cast<std::uint8_t>(v & 0x7F); };
    return {{{99, hi(c.nrpn)}, {98, lo(c.nrpn)}, {6, hi(c.value)}, {38, lo(c.value)}}};
}

std::optional<ParameterChange> NrpnDecoder::process(ControlChange cc) {
    switch (cc.controller) {
        case 99: numberMsb = cc.value; valueMsb = -1; break;
        case 98: numberLsb = cc.value; valueMsb = -1; break;
        case 100:
        case 101: reset(); break; // an RPN was selected: data no longer belongs to our NRPN
        case 6: valueMsb = cc.value; break;
        case 38:
            if (numberMsb >= 0 && numberLsb >= 0 && valueMsb >= 0)
                return ParameterChange{numberMsb * 128 + numberLsb, valueMsb * 128 + cc.value};
            break;
        default: break;
    }
    return std::nullopt;
}

} // namespace p6
