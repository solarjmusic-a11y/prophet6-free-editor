#pragma once
#include "p6/Program.h"
#include <optional>

namespace p6 {

constexpr std::uint8_t kDsiId = 0x01;
constexpr std::uint8_t kProphet6Id = 0x2D;
constexpr int kNumBanks = 10;
constexpr int kProgramsPerBank = 100;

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
    int versionMajor = 0;   // InquiryReply
    int versionMinor = 0;
};

// Expects one complete message, including F0 and F7.
Message parse(const Bytes& message);

struct SplitResult {
    std::vector<Bytes> messages;
    std::size_t strayBytes = 0; // bytes outside any complete message
};
SplitResult splitSysEx(const Bytes& stream); // e.g. the contents of a .syx file

} // namespace p6
