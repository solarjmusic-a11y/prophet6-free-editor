#include "p6/Library.h"
#include <algorithm>
#include <cctype>
#include <sstream>

namespace p6 {

namespace {
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}
} // namespace

Library readLibrary(const Bytes& syx) {
    Library r;
    for (const auto& raw : splitSysEx(syx).messages) {
        const auto m = parse(raw);
        if (m.type == MessageType::ProgramDump) r.entries.push_back({m.slot, m.program});
        else if (m.type == MessageType::EditBufferDump) r.entries.push_back({std::nullopt, m.program});
        else if (m.type == MessageType::Malformed) ++r.damaged;
    }
    return r;
}

std::string slotText(Slot slot) {
    const auto number = std::to_string(slot.bank * kProgramsPerBank + slot.program);
    return std::string(3 - std::min<std::size_t>(3, number.size()), '0') + number;
}

const LibraryEntry* findOrigin(const Library& library, const Program& sound) {
    const LibraryEntry* best = nullptr;
    std::size_t fewest = kProgramSize + 1;
    const auto name = sound.name();
    for (const auto& entry : library.entries) {
        if (!entry.slot || entry.program.name() != name) continue;
        std::size_t differences = 0;
        for (std::size_t i = 0; i < kProgramSize; ++i) differences += entry.program.data[i] != sound.data[i];
        if (differences == fewest) best = nullptr;
        if (differences >= fewest) continue;
        fewest = differences;
        best = &entry;
    }
    return best;
}

bool matches(const LibraryEntry& entry, const std::string& search) {
    const auto name = lower(entry.program.name()), number = entry.slot ? slotText(*entry.slot) : std::string{};
    std::istringstream words(lower(search));
    for (std::string word; words >> word;)
        if (name.find(word) == std::string::npos && number.find(word) == std::string::npos) return false;
    return true;
}

} // namespace p6
