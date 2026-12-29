#pragma once
#include "EnvelopeSection.h"

// Low-pass filter, high-pass filter and shared filter envelope.
class FilterSection : public EnvelopeSection {
public:
    FilterSection(const visage::Font& font, EditCallback edit);

private:
    Knob lpCutoff, lpResonance, lpEnvAmount;
    Selector lpKeyboard;
    Switch lpVelocity;
    Knob hpCutoff, hpResonance, hpEnvAmount;
    Selector hpKeyboard;
    Switch hpVelocity;
};
