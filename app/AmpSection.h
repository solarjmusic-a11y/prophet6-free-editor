#pragma once
#include "Section.h"

// Amplifier controls and amp envelope.
class AmpSection : public Section {
public:
    AmpSection(const visage::Font& font, EditCallback edit);

    void show(const std::optional<p6::Program>& sound) override;
    void draw(visage::Canvas& canvas) override;
    void resized() override;

private:
    float padding() const;
    float bandHeight() const;
    float titleHeight() const;

    const visage::Font font;
    Knob voiceVolume, panSpread, envAmount;
    Switch velocity;
    Knob attack, decay, sustain, release;
    EnvelopeView envelope;
};
