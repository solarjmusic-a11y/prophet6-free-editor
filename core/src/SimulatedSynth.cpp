#include "p6/SimulatedSynth.h"
#include "p6/Parameters.h"
#include <stdexcept>
#include <utility>

namespace p6 {

SimulatedSynth::SimulatedSynth(ByteMap map)
    : layout(std::move(map)), memory(static_cast<std::size_t>(kNumBanks * kProgramsPerBank)) {
    for (std::size_t i = 0; i < memory.size(); ++i) memory[i].setName("Program " + std::to_string(i));
    editBuffer = memory[0];
    globals.assign(25, 0);
    globals[kGlobalParamTransmit] = globals[kGlobalParamReceive] = kParamReceiveNrpn;
}

Program& SimulatedSynth::stored(Slot s) {
    if (!s.valid()) throw std::out_of_range("invalid program slot");
    return memory[static_cast<std::size_t>(s.bank * kProgramsPerBank + s.program)];
}

std::vector<Bytes> SimulatedSynth::receiveSysEx(const Bytes& bytes) {
    const auto m = parse(bytes);
    Bytes reply;
    switch (m.type) {
        case MessageType::DeviceInquiry: // reports OS 1.6.7
            reply = {0xF0, 0x7E, static_cast<std::uint8_t>(channel), 0x06, 0x02, kDsiId, kProphet6Id, 0x01, 0x00, 0x00, 1, 6, 7, 0xF7};
            break;
        case MessageType::ProgramRequest: // also selects the program, as seen on a Prophet-6 Module
            if (sendsDumps) editBuffer = stored(m.slot);
            reply = makeProgramDump(m.slot, stored(m.slot));
            break;
        case MessageType::EditBufferRequest: reply = makeEditBufferDump(editBuffer); break;
        case MessageType::GlobalsRequest:
            reply = {0xF0, kDsiId, kProphet6Id, 0x0F};
            reply.insert(reply.end(), globals.begin(), globals.end());
            reply.push_back(0xF7);
            break;
        case MessageType::EditBufferDump:
            editBuffer = m.program;
            ++soundsReceived;
            break;
        case MessageType::ProgramDump:
            // ASSUMED: writes to the permanent factory banks (5-9) are silently ignored.
            if (m.slot.isUser()) stored(m.slot) = m.program;
            break;
        default: break;
    }
    if (reply.empty() || (!sendsDumps && m.type != MessageType::DeviceInquiry)) return {};
    if (dropReplies > 0) { --dropReplies; return {}; }
    if (truncateReplies > 0) { --truncateReplies; reply.erase(reply.end() - 11, reply.end() - 1); }
    return {reply};
}

void SimulatedSynth::programChange(int program) {
    if (!followsProgramChanges) return;
    selected = {bank, program};
    editBuffer = stored(selected);
}

void SimulatedSynth::receive(ControlChange cc) {
    if (cc.controller == kBankSelect) {
        if (cc.value < kNumBanks) bank = cc.value;
        return;
    }
    if (globals.at(kGlobalParamReceive) != kParamReceiveNrpn) return;
    if (const auto change = decoder.process(cc)) apply(*change);
}

std::array<ControlChange, 4> SimulatedSynth::turnKnob(ParameterChange change) {
    apply(change);
    return encodeNrpn(change);
}

void SimulatedSynth::apply(ParameterChange c) {
    // ASSUMED: out-of-range values are ignored rather than clamped.
    if (const auto* p = findParameter(c.nrpn))
        if (c.value < p->min || c.value > p->max) return;
    const auto it = layout.find(c.nrpn);
    if (it != layout.end()) editBuffer.data.at(it->second) = static_cast<std::uint8_t>(c.value);
}

} // namespace p6
