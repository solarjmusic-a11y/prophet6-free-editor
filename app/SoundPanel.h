#pragma once
#include "Controls.h"

// The controls for the current sound. For now the low-pass filter and its
// envelope; the other sections follow.
class SoundPanel : public visage::Frame {
public:
    SoundPanel(const visage::Font& font, std::function<bool(p6::ParameterChange)> edit);

    void show(const std::optional<p6::Program>& sound);
    void draw(visage::Canvas& canvas) override;
    void resized() override;

private:
    const visage::Font font;
    Knob cutoff, resonance, envAmount;
    Selector keyboard;
    Switch velocity;
    Knob attack, decay, sustain, release;
    EnvelopeView envelope;
    std::vector<std::pair<int, Control*>> controls; // by NRPN
};
