#pragma once
#include "Controls.h"

// Oscillators 1 and 2, the mixer, slop and glide.
class OscillatorSection : public visage::Frame {
public:
    OscillatorSection(const visage::Font& font, std::function<bool(p6::ParameterChange)> edit);

    void show(const std::optional<p6::Program>& sound);
    void draw(visage::Canvas& canvas) override;
    void resized() override;

private:
    struct Group {
        const char* title;
        int row, column; // of its first control; the others follow to the right
        std::vector<Control*> controls;
    };
    float rowHeight() const { return height() / 3; }
    float columnWidth() const { return width() / 7; }
    float titleHeight() const { return 0.18f * std::min(rowHeight(), columnWidth()); }

    const visage::Font font;
    Knob freq1, shape1, width1;
    Switch sync;
    Knob freq2, fine, shape2, width2;
    Switch lowFreq, keyboard;
    Knob level1, level2, sub, noise, slop;
    Switch glide;
    Selector glideMode;
    Knob glideRate;
    const std::vector<Group> groups;
};
