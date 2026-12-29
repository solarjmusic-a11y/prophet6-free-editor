#include "AmpSection.h"
#include <algorithm>

AmpSection::AmpSection(const visage::Font& f, EditCallback edit)
    : Section(std::move(edit)), font(f),
      voiceVolume(62, "Voice Volume", f), panSpread(63, "Pan Spread", f),
      envAmount(66, "Env Amount", f), velocity(71, "Velocity", f),
      attack(67, "Attack", f), decay(68, "Decay", f), sustain(69, "Sustain", f), release(70, "Release", f) {
    for (Control* c : {static_cast<Control*>(&voiceVolume), static_cast<Control*>(&panSpread),
                       static_cast<Control*>(&envAmount), static_cast<Control*>(&velocity),
                       static_cast<Control*>(&attack), static_cast<Control*>(&decay),
                       static_cast<Control*>(&sustain), static_cast<Control*>(&release)})
        add(*c);
    addChild(envelope);
}

void AmpSection::show(const std::optional<p6::Program>& sound) {
    Section::show(sound);
    if (sound)
        envelope.show(EnvelopeView::Shape{*attack.shown(), *decay.shown(), *sustain.shown(), *release.shown()});
    else
        envelope.show(std::nullopt);
}

float AmpSection::padding() const { return std::max(2.0f, std::min(width(), height()) * 0.025f); }
float AmpSection::bandHeight() const { return (height() - 3 * padding()) / 2; }
float AmpSection::titleHeight() const { return std::max(12.0f, bandHeight() * 0.16f); }

void AmpSection::draw(visage::Canvas& canvas) {
    const float pad = padding(), band = bandHeight(), titleH = titleHeight();
    const auto titleFont = font.withSize(std::max(6.0f, titleH * 0.78f));
    const char* titles[] = {"Amplifier", "Amp envelope"};

    canvas.setColor(0xffd8dce0);
    for (int row = 0; row < 2; ++row) {
        const float y = pad + static_cast<float>(row) * (band + pad);
        canvas.text(titles[row], titleFont, visage::Font::kLeft, pad, y, width() - 2 * pad, titleH);
    }
}

void AmpSection::resized() {
    const float pad = padding(), band = bandHeight(), titleH = titleHeight();
    const float ctrlH = std::max(0.0f, band - titleH);
    const float colW = (width() - 7 * pad) / 6;

    const auto place = [&](visage::Frame& f, int column, int row, int columns = 1) {
        const float x = pad + static_cast<float>(column) * (colW + pad);
        const float y = pad + static_cast<float>(row) * (band + pad) + titleH;
        f.setBounds(x, y, static_cast<float>(columns) * (colW + pad) - pad, ctrlH);
    };

    place(voiceVolume, 0, 0);
    place(panSpread, 1, 0);
    place(envAmount, 2, 0);
    place(velocity, 3, 0);

    place(attack, 0, 1);
    place(decay, 1, 1);
    place(sustain, 2, 1);
    place(release, 3, 1);
    place(envelope, 4, 1, 2);
}
