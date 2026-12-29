#pragma once
#include "p6/Program.h"
#include <optional>

namespace p6 {

constexpr std::uint8_t kDsiId = 0x01;
constexpr std::uint8_t kProphet6Id = 0x2D;
constexpr int kNumBanks = 10;
constexpr int kProgramsPerBank = 100;

constexpr std::uint8_t kBankSelect = 32; // controller, 0-9; a program change (0-99) follows

struct Slot {
    int bank = 0;    // 0-9
    int program = 0; // 0-99
    bool valid() const {
        return bank >= 0 && bank < kNumBanks && program >= 0 && program < kProgramsPerBank;
    }
    bool isUser() const { return valid() && bank < 5; }
    bool operator==(const Slot& o) const { return bank == o.bank && program == o.program; }
};

// "Packed MS bit" format: 7 data bytes become 8 MIDI bytes, high bits first.
Bytes pack(const std::uint8_t* data, std::size_t size);
// Empty result if the input is not valid packed data.
std::optional<Bytes> unpack(const std::uint8_t* data, std::size_t size);

Bytes makeDeviceInquiry();
Bytes makeProgramRequest(Slot slot); // empty if the slot is invalid
Bytes makeEditBufferRequest();
Bytes makeGlobalsRequest();
Bytes makeProgramDump(Slot slot, const Program& program); // empty if the slot is invalid
Bytes makeEditBufferDump(const Program& program);

// Positions in Message::globals, as seen on OS 1.7.5.
constexpr std::size_t kGlobalMidiChannel = 2; // 0 = all, 1-16
constexpr std::size_t kGlobalParamReceive = 6;
constexpr std::size_t kGlobalParamTransmit = 5; // same values; seen as 2 when set to NR
constexpr int kParamReceiveCc = 1; // 0 = off
constexpr int kParamReceiveNrpn = 2;

enum class MessageType {
    Unknown,   // not ours, or not something we understand
    Malformed, // addressed to a Prophet-6 but damaged; must never be used
    DeviceInquiry, InquiryReply,
    ProgramRequest, EditBufferRequest, GlobalsRequest,
    ProgramDump, EditBufferDump, GlobalsDump
};

struct Message {
    MessageType type = MessageType::Unknown;
    Slot slot;              // ProgramRequest, ProgramDump
    Program program;        // ProgramDump, EditBufferDump
    Bytes globals;          // GlobalsDump, one byte per parameter
    int channel = -1;       // InquiryReply: 0-15, or 127 when the synth listens on all
    int versionMajor = 0;   // InquiryReply
    int versionMinor = 0;
    int versionPatch = 0;
};

// Expects one complete message, including F0 and F7.
Message parse(const Bytes& message);

struct SplitResult {
    std::vector<Bytes> messages;
    std::size_t strayBytes = 0; // bytes outside any complete message
};
SplitResult splitSysEx(const Bytes& stream); // e.g. the contents of a .syx file

} // namespace p6
