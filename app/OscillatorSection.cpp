#include "OscillatorSection.h"

OscillatorSection::OscillatorSection(const visage::Font& f, EditCallback edit)
    : GridSection(f, std::move(edit), 3, 7), freq1(0, "Frequency", f), shape1(3, "Shape", f),
      width1(4, "Pulse Width", f), sync(1, "Sync", f), freq2(5, "Frequency", f), fine(6, "Fine", f),
      shape2(8, "Shape", f), width2(9, "Pulse Width", f), lowFreq(10, "Low Freq", f), keyboard(11, "Keyboard", f),
      level1(2, "Osc 1", f), level2(7, "Osc 2", f), sub(27, "Sub Octave", f), noise(32, "Noise", f),
      slop(33, "Amount", f), glide(29, "On", f), glideMode(28, "Mode", f), glideRate(30, "Rate", f) {
    setGroups({{"Oscillator 1", 0, 0, {&freq1, &shape1, &width1, &sync}},
               {"Glide", 0, 4, {&glide, &glideMode, &glideRate}},
               {"Oscillator 2", 1, 0, {&freq2, &fine, &shape2, &width2, &lowFreq, &keyboard}},
               {"Slop", 1, 6, {&slop}},
               {"Mixer", 2, 0, {&level1, &level2, &sub, &noise}}});
}
