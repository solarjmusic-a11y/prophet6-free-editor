#include "OscillatorSection.h"

OscillatorSection::OscillatorSection(const visage::Font& f, std::function<bool(p6::ParameterChange)> edit)
    : font(f), freq1(0, "Frequency", f), shape1(3, "Shape", f), width1(4, "Pulse Width", f), sync(1, "Sync", f),
      freq2(5, "Frequency", f), fine(6, "Fine", f), shape2(8, "Shape", f), width2(9, "Pulse Width", f),
      lowFreq(10, "Low Freq", f), keyboard(11, "Keyboard", f), level1(2, "Osc 1", f), level2(7, "Osc 2", f),
      sub(27, "Sub Octave", f), noise(32, "Noise", f), slop(33, "Amount", f), glide(29, "On", f),
      glideMode(28, "Mode", f), glideRate(30, "Rate", f),
      groups{{"Oscillator 1", 0, 0, {&freq1, &shape1, &width1, &sync}},
             {"Glide", 0, 4, {&glide, &glideMode, &glideRate}},
             {"Oscillator 2", 1, 0, {&freq2, &fine, &shape2, &width2, &lowFreq, &keyboard}},
             {"Slop", 1, 6, {&slop}},
             {"Mixer", 2, 0, {&level1, &level2, &sub, &noise}}} {
    for (const auto& group : groups)
        for (auto* control : group.controls) {
            control->onEdit = edit;
            addChild(control);
        }
}

void OscillatorSection::show(const std::optional<p6::Program>& sound) {
    for (const auto& group : groups)
        for (auto* control : group.controls) control->showFrom(sound);
}

void OscillatorSection::draw(visage::Canvas& canvas) {
    const auto titleFont = font.withSize(std::max(6.0f, titleHeight() * 0.8f));
    canvas.setColor(0xffd8dce0);
    for (const auto& group : groups)
        canvas.text(group.title, titleFont, visage::Font::kLeft, static_cast<float>(group.column) * columnWidth() + titleHeight() / 2,
                    static_cast<float>(group.row) * rowHeight(), static_cast<float>(group.controls.size()) * columnWidth() - titleHeight() / 2, titleHeight());
}

void OscillatorSection::resized() {
    const float gap = 0.05f * std::min(rowHeight(), columnWidth());
    for (const auto& group : groups) {
        float x = static_cast<float>(group.column) * columnWidth();
        for (auto* control : group.controls) {
            control->setBounds(x + gap, static_cast<float>(group.row) * rowHeight() + titleHeight() + gap, columnWidth() - 2 * gap,
                               rowHeight() - titleHeight() - 2 * gap);
            x += columnWidth();
        }
    }
}
