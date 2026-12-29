#pragma once
#include "p6/Parameters.h"
#include <optional>
#include <string>
#include <vector>

// How parameter values are shown, typed, dragged and reset. No user interface here.
namespace p6 {

// Amounts that can be negative are stored as 0-254 and shown as -127 to +127.
bool isBipolar(const Parameter& p);

// The names of all values, or nullptr if the value is just a number.
const std::vector<const char*>* valueNames(const Parameter& p);

int defaultValue(const Parameter& p); // for a plain sound
std::string valueText(const Parameter& p, int value);

// Understands what valueText writes, and names in upper or lower case. Numbers
// outside the range become the nearest allowed value. Empty if it makes no sense.
std::optional<int> parseValue(const Parameter& p, const std::string& text);

// Turns mouse movement into a value, without losing the fractions of a step.
class ValueDrag {
public:
    void start(int value) { position = value; }
    // pixels: up or right is positive. Fine movement takes several pixels per step.
    int move(const Parameter& p, float pixels, bool fine);
private:
    double position = 0;
};

} // namespace p6
