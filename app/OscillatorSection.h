#pragma once
#include "GridSection.h"

// Oscillators 1 and 2, the mixer, slop and glide.
class OscillatorSection : public GridSection {
public:
    OscillatorSection(const visage::Font& font, EditCallback edit);

private:
    Knob freq1, shape1, width1;
    Switch sync;
    Knob freq2, fine, shape2, width2;
    Switch lowFreq, keyboard;
    Knob level1, level2, sub, noise, slop;
    Switch glide;
    Selector glideMode;
    Knob glideRate;
};
