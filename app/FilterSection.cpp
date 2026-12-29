#include "FilterSection.h"
#include <algorithm>

namespace {
int valueOf(const p6::Program& sound, int nrpn) {
    return sound.data.at(static_cast<std::size_t>(p6::findParameter(nrpn)->offset));
}
} // namespace

FilterSection::FilterSection(const visage::Font& f, EditCallback edit)
    : Section(std::move(edit)), font(f),
      lpCutoff(45, "Frequency", f), lpResonance(46, "Resonance", f), lpEnvAmount(77, "Env Amount", f),
      lpKeyboard(47, "Keyboard", f), lpVelocity(48, "Velocity", f),
      hpCutoff(49, "Frequency", f), hpResonance(50, "Resonance", f), hpEnvAmount(82, "Env Amount", f),
      hpKeyboard(51, "Keyboard", f), hpVelocity(52, "Velocity", f),
      attack(78, "Attack", f), decay(79, "Decay", f), sustain(80, "Sustain", f), release(81, "Release", f) {
    for (Control* c : {static_cast<Control*>(&lpCutoff), static_cast<Control*>(&lpResonance),
                       static_cast<Control*>(&lpEnvAmount), static_cast<Control*>(&lpKeyboard),
                       static_cast<Control*>(&lpVelocity), static_cast<Control*>(&hpCutoff),
                       static_cast<Control*>(&hpResonance), static_cast<Control*>(&hpEnvAmount),
                       static_cast<Control*>(&hpKeyboard), static_cast<Control*>(&hpVelocity),
                       static_cast<Control*>(&attack), static_cast<Control*>(&decay),
                       static_cast<Control*>(&sustain), static_cast<Control*>(&release)})
        add(*c);
    addChild(envelope);
}

void FilterSection::show(const std::optional<p6::Program>& sound) {
    Section::show(sound);
    if (sound)
        envelope.show(EnvelopeView::Shape{valueOf(*sound, 78), valueOf(*sound, 79), valueOf(*sound, 80), valueOf(*sound, 81)});
    else
        envelope.show(std::nullopt);
}

void FilterSection::draw(visage::Canvas& canvas) {
    const float pad = std::max(2.0f, std::min(width(), height()) * 0.025f);
    const float band = (height() - 4 * pad) / 3;
    const float titleH = std::max(12.0f, band * 0.18f);
    const auto titleFont = font.withSize(std::max(6.0f, titleH * 0.78f));
    const char* titles[] = {"Low-pass filter", "High-pass filter", "Filter envelope"};

    canvas.setColor(0xffd8dce0);
    for (int row = 0; row < 3; ++row) {
        const float y = pad + static_cast<float>(row) * (band + pad);
        canvas.text(titles[row], titleFont, visage::Font::kLeft, pad, y, width() - 2 * pad, titleH);
    }
}

void FilterSection::resized() {
    const float pad = std::max(2.0f, std::min(width(), height()) * 0.025f);
    const float band = (height() - 4 * pad) / 3;
    const float titleH = std::max(12.0f, band * 0.18f);
    const float ctrlH = std::max(0.0f, band - titleH);
    const float colW = (width() - 7 * pad) / 6;

    const auto place = [&](visage::Frame& f, int column, int row, int columns = 1) {
        const float x = pad + static_cast<float>(column) * (colW + pad);
        const float y = pad + static_cast<float>(row) * (band + pad) + titleH;
        f.setBounds(x, y, static_cast<float>(columns) * (colW + pad) - pad, ctrlH);
    };

    place(lpCutoff, 0, 0);
    place(lpResonance, 1, 0);
    place(lpEnvAmount, 2, 0);
    place(lpKeyboard, 3, 0);
    place(lpVelocity, 4, 0);

    place(hpCutoff, 0, 1);
    place(hpResonance, 1, 1);
    place(hpEnvAmount, 2, 1);
    place(hpKeyboard, 3, 1);
    place(hpVelocity, 4, 1);

    place(attack, 0, 2);
    place(decay, 1, 2);
    place(sustain, 2, 2);
    place(release, 3, 2);
    place(envelope, 4, 2, 2);
}
