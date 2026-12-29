#pragma once
#include "Section.h"

// Low-pass filter, high-pass filter and shared filter envelope.
class FilterSection : public Section {
public:
    FilterSection(const visage::Font& font, EditCallback edit);

    void show(const std::optional<p6::Program>& sound) override;
    void draw(visage::Canvas& canvas) override;
    void resized() override;

private:
    float padding() const;
    float bandHeight() const;
    float titleHeight() const;

    const visage::Font font;
    Knob lpCutoff, lpResonance, lpEnvAmount;
    Selector lpKeyboard;
    Switch lpVelocity;
    Knob hpCutoff, hpResonance, hpEnvAmount;
    Selector hpKeyboard;
    Switch hpVelocity;
    Knob attack, decay, sustain, release;
    EnvelopeView envelope;
};
