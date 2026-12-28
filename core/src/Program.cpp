#include "p6/Program.h"

namespace p6 {

std::string Program::name() const {
    std::string s(data.begin() + kNameOffset, data.begin() + kNameOffset + kNameLength);
    for (auto& c : s)
        if (c < 32 || c > 126) c = ' ';
    const auto end = s.find_last_not_of(' ');
    return end == std::string::npos ? std::string{} : s.substr(0, end + 1);
}

void Program::setName(const std::string& text) {
    for (std::size_t i = 0; i < kNameLength; ++i) {
        const char c = i < text.size() ? text[i] : ' ';
        // The manual documents 32-125 as the valid character range.
        data[kNameOffset + i] = static_cast<std::uint8_t>(c < 32 || c > 125 ? ' ' : c);
    }
}

} // namespace p6
