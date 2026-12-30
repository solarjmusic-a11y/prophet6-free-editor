#pragma once
#include "GridSection.h"

// Unison, key mode, pitch bend range, arpeggiator and BPM.
class PlaySection : public GridSection {
public:
    PlaySection(const visage::Font& font, EditCallback edit);

private:
    Switch unisonOn;
    Selector unisonMode, keyMode;
    Knob bendRange;
    Switch arpOn;
    Selector arpMode, arpRange, arpTimeSig;
    Knob bpm;
};
