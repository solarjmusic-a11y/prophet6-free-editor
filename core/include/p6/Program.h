#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace p6 {

using Bytes = std::vector<std::uint8_t>;

constexpr std::size_t kProgramSize = 1024;
constexpr std::size_t kPackedProgramSize = 1171;
constexpr std::size_t kNameOffset = 107; // verified against the v1.01 factory bank
constexpr std::size_t kNameLength = 20;

// One program as the synth stores it. Bytes we do not understand are always
// kept as they are, so a load/save cycle can never damage a sound.
struct Program {
    std::array<std::uint8_t, kProgramSize> data{};

    std::string name() const;                // trailing spaces removed
    void setName(const std::string& text);   // padded or cut to 20 characters

    bool operator==(const Program& o) const { return data == o.data; }
    bool operator!=(const Program& o) const { return data != o.data; }
};

} // namespace p6
