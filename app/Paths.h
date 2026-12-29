#pragma once
#include <filesystem>
#include <string>

// Paths as UTF-8 text, on Windows too.
inline std::string pathText(const std::filesystem::path& p) {
    const auto u = p.u8string();
    return {u.begin(), u.end()};
}
inline std::filesystem::path pathFrom(const std::string& text) { return std::u8string(text.begin(), text.end()); }
