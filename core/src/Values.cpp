#include "p6/Values.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace p6 {

namespace {
constexpr int kCentre = 127;
constexpr double kPixelsForWholeRange = 200, kFinePixelsPerStep = 6;

std::string simplified(const std::string& text) { // lower case, no spaces
    std::string s;
    for (const char c : text)
        if (!std::isspace(static_cast<unsigned char>(c)))
            s += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
} // namespace

bool isBipolar(const Parameter& p) {
    switch (p.nrpn) {
        case 6: case 77: case 82: case 109: case 143: case 144: return true;
        default: return false;
    }
}

const std::vector<const char*>* valueNames(const Parameter& p) {
    static const std::vector<const char*> offOn{"Off", "On"}, keyAmount{"Off", "Half", "Full"},
        glideMode{"FR", "FRA", "FT", "FTA"}, // as on the display: fixed rate, fixed time; A: only when playing legato
        lfoShape{"Triangle", "Sawtooth", "Reverse Saw", "Square", "Random"},
        keyMode{"Low", "Low Retrig", "High", "High Retrig", "Last", "Last Retrig"},
        arpMode{"Up", "Down", "Up + Down", "Random", "Assign"},
        arpRange{"1 Octave", "2 Octaves", "3 Octaves"},
        arpTimeSig{"Half", "Qtr", "8th", "8th D", "8th S", "8th T", "16th", "16th S", "16th T", "32nd"};
    switch (p.nrpn) {
        case 28: return &glideMode;
        case 47: case 51: return &keyAmount;
        case 90: return &lfoShape;
        case 119: return &fx1Types();
        case 127: return &fx2Types();
        case 158: return &keyMode;
        case 161: return &arpMode;
        case 162: return &arpRange;
        case 163: return &arpTimeSig;
        case 170: case 171: return nullptr; // two values, but not off and on
        default: return p.min == 0 && p.max == 1 ? &offOn : nullptr;
    }
}

// Mostly the values found most often in 1000 stored programs.
int defaultValue(const Parameter& p) {
    if (isBipolar(p)) return kCentre;
    switch (p.nrpn) {
        case 0: case 5: return 24;            // oscillator frequencies
        case 2: case 7: return 127;           // oscillator levels
        case 3: case 8: return 127;           // shapes: sawtooth, halfway between triangle and pulse
        case 4: case 9: return 127;           // pulse widths: square
        case 11: return 1;                    // oscillator 2 follows the keyboard
        case 31: return 2;                    // pitch bend range
        case 45: return p.max;                // low-pass filter open
        case 62: case 66: case 69: case 80: return 127; // volume, amp amount, sustain levels
        case 167: return 120;                 // BPM
        default: return p.min;
    }
}

std::string valueText(const Parameter& p, int value) {
    if (const auto* names = valueNames(p); names && value >= 0 && value < static_cast<int>(names->size()))
        return names->at(static_cast<std::size_t>(value));
    if (!isBipolar(p)) return std::to_string(value);
    return (value > kCentre ? "+" : "") + std::to_string(value - kCentre);
}

std::optional<int> parseValue(const Parameter& p, const std::string& text) {
    const auto s = simplified(text);
    if (const auto* names = valueNames(p))
        for (std::size_t i = 0; i < names->size(); ++i)
            if (s == simplified((*names)[i])) return static_cast<int>(i);

    const std::size_t digits = !s.empty() && (s[0] == '+' || s[0] == '-') ? 1 : 0;
    if (s.size() == digits || s.find_first_not_of("0123456789", digits) != std::string::npos) return std::nullopt;
    int size = 0;
    for (std::size_t i = digits; i < s.size(); ++i) size = std::min(size * 10 + (s[i] - '0'), 99999); // cannot overflow
    const int number = (s[0] == '-' ? -size : size) + (isBipolar(p) ? kCentre : 0);
    return std::clamp(number, p.min, p.max);
}

int ValueDrag::move(const Parameter& p, float pixels, bool fine) {
    double perPixel = (p.max - p.min) / kPixelsForWholeRange;
    if (fine) perPixel = std::min(perPixel / 4, 1 / kFinePixelsPerStep);
    position = std::clamp(position + pixels * perPixel, static_cast<double>(p.min), static_cast<double>(p.max));
    return static_cast<int>(std::lround(position));
}

} // namespace p6
