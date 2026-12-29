#pragma once
#include "EnvelopeSection.h"

// Amplifier controls and amp envelope.
class AmpSection : public EnvelopeSection {
public:
    AmpSection(const visage::Font& font, EditCallback edit);

private:
    Knob voiceVolume, panSpread, envAmount;
    Switch velocity;
};
