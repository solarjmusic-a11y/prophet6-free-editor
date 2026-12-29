#pragma once
#include "GridSection.h"

// LFO, Poly Mod and aftertouch amounts and destinations.
class ModSection : public GridSection {
public:
    ModSection(const visage::Font& font, EditCallback edit);

private:
    Knob lfoFreq, lfoAmount;
    Selector lfoShape;
    Switch lfoSync, lfoToFreq1, lfoToFreq2, lfoToPw, lfoToLpf, lfoToHpf, lfoToAmp;
    Knob pmodEnv, pmodOsc2;
    Switch pmodToFreq1, pmodToShape1, pmodToPw1, pmodToLpf, pmodToHpf;
    Knob atAmount;
    Switch atToFreq1, atToFreq2, atToLpf, atToHpf, atToAmp, atToLfo;
};
