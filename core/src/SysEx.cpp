#include "p6/SysEx.h"
#include <algorithm>

namespace p6 {
namespace {
constexpr std::uint8_t kStart = 0xF0, kEnd = 0xF7;
enum Command : std::uint8_t {
    cmdProgramDump = 0x02, cmdEditDump = 0x03, cmdProgramRequest = 0x05,
    cmdEditRequest = 0x06, cmdGlobalsRequest = 0x0E, cmdGlobalsDump = 0x0F
};

std::uint8_t u8(int v) { return static_cast<std::uint8_t>(v); }

void append(Bytes& out, const Program& p) {
    const auto packed = pack(p.data.data(), p.data.size());
    out.insert(out.end(), packed.begin(), packed.end());
    out.push_back(kEnd);
}

bool readProgram(const Bytes& m, std::size_t start, Program& out) {
    if (m.size() != start + kPackedProgramSize + 1) return false;
    const auto raw = unpack(m.data() + start, kPackedProgramSize);
    if (!raw || raw->size() != kProgramSize) return false;
    std::copy(raw->begin(), raw->end(), out.data.begin());
    return true;
}
} // namespace

Bytes pack(const std::uint8_t* data, std::size_t size) {
    Bytes out;
    out.reserve(size + (size + 6) / 7);
    for (std::size_t i = 0; i < size; i += 7) {
        const std::size_t n = std::min<std::size_t>(7, size - i);
        int high = 0;
        for (std::size_t k = 0; k < n; ++k)
            if (data[i + k] & 0x80) high |= 1 << k;
        out.push_back(u8(high));
        for (std::size_t k = 0; k < n; ++k) out.push_back(u8(data[i + k] & 0x7F));
    }
    return out;
}

std::optional<Bytes> unpack(const std::uint8_t* data, std::size_t size) {
    if (size % 8 == 1) return std::nullopt; // a header byte with no data behind it
    if (std::any_of(data, data + size, [](std::uint8_t b) { return b > 0x7F; })) return std::nullopt;
    Bytes out;
    out.reserve(size);
    for (std::size_t i = 0; i < size; i += 8) {
        const std::size_t n = std::min<std::size_t>(8, size - i) - 1;
        for (std::size_t k = 0; k < n; ++k)
            out.push_back(u8(data[i + 1 + k] | (((data[i] >> k) & 1) << 7)));
    }
    return out;
}

Bytes makeDeviceInquiry() { return {kStart, 0x7E, 0x7F, 0x06, 0x01, kEnd}; }

Bytes makeProgramRequest(Slot s) {
    if (!s.valid()) return {};
    return {kStart, kDsiId, kProphet6Id, cmdProgramRequest, u8(s.bank), u8(s.program), kEnd};
}
Bytes makeEditBufferRequest() { return {kStart, kDsiId, kProphet6Id, cmdEditRequest, kEnd}; }
Bytes makeGlobalsRequest() { return {kStart, kDsiId, kProphet6Id, cmdGlobalsRequest, kEnd}; }

Bytes makeProgramDump(Slot s, const Program& p) {
    if (!s.valid()) return {};
    Bytes out{kStart, kDsiId, kProphet6Id, cmdProgramDump, u8(s.bank), u8(s.program)};
    append(out, p);
    return out;
}
Bytes makeEditBufferDump(const Program& p) {
    Bytes out{kStart, kDsiId, kProphet6Id, cmdEditDump};
    append(out, p);
    return out;
}

Message parse(const Bytes& m) {
    Message r;
    if (m.size() < 5 || m.front() != kStart || m.back() != kEnd) return r;

    if (m[1] == 0x7E) {
        if (m.size() == 6 && m[3] == 0x06 && m[4] == 0x01) r.type = MessageType::DeviceInquiry;
        // F0 7E ch 06 02 01 2D 01 00 00 ver ... F7. Only the documented prefix
        // is checked, so extra version bytes in newer firmware are accepted.
        else if (m.size() >= 12 && m[3] == 0x06 && m[4] == 0x02 && m[5] == kDsiId && m[6] == kProphet6Id) {
            r.type = MessageType::InquiryReply;
            r.channel = m[2];
            if (m.size() == 14) { // seen on hardware: major, minor, patch
                r.versionMajor = m[10];
                r.versionMinor = m[11];
                r.versionPatch = m[12];
            } else { // the 2015 manual: both packed in one byte
                r.versionMajor = m[10] & 0x0F;
                r.versionMinor = (m[10] >> 4) & 0x07;
            }
        }
        return r;
    }

    if (m[1] != kDsiId || m[2] != kProphet6Id) return r;
    r.type = MessageType::Malformed;
    if (std::any_of(m.begin() + 1, m.end() - 1, [](std::uint8_t b) { return b > 0x7F; })) return r;

    switch (m[3]) {
        case cmdEditRequest:
            if (m.size() == 5) r.type = MessageType::EditBufferRequest;
            break;
        case cmdGlobalsRequest:
            if (m.size() == 5) r.type = MessageType::GlobalsRequest;
            break;
        case cmdProgramRequest:
            if (m.size() != 7) break;
            r.slot = {m[4], m[5]};
            if (r.slot.valid()) r.type = MessageType::ProgramRequest;
            break;
        case cmdProgramDump:
            if (m.size() < 7) break;
            r.slot = {m[4], m[5]};
            if (r.slot.valid() && readProgram(m, 6, r.program)) r.type = MessageType::ProgramDump;
            break;
        case cmdEditDump:
            if (readProgram(m, 4, r.program)) r.type = MessageType::EditBufferDump;
            break;
        case cmdGlobalsDump: {
            // Real hardware sends one byte per parameter. The 2015 manual says
            // 50 nibbles, low first, so exactly that form is accepted too.
            const std::size_t n = m.size() - 5;
            if (n == 0) break;
            const bool nibbles = n == 50 && std::none_of(m.begin() + 4, m.end() - 1,
                                                         [](std::uint8_t b) { return b > 0x0F; });
            if (nibbles)
                for (std::size_t i = 0; i < n; i += 2) r.globals.push_back(u8(m[4 + i] | (m[5 + i] << 4)));
            else
                r.globals.assign(m.begin() + 4, m.end() - 1);
            r.type = MessageType::GlobalsDump;
            break;
        }
        default: r.type = MessageType::Unknown;
    }
    return r;
}

SplitResult splitSysEx(const Bytes& stream) {
    SplitResult r;
    Bytes current;
    for (const auto b : stream) {
        if (b == kStart) {
            r.strayBytes += current.size(); // previous message never ended
            current.assign(1, b);
        } else if (current.empty()) {
            ++r.strayBytes;
        } else {
            current.push_back(b);
            if (b == kEnd) { r.messages.push_back(std::move(current)); current = {}; }
        }
    }
    r.strayBytes += current.size();
    return r;
}

} // namespace p6
