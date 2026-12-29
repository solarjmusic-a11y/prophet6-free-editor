#include "EnvelopeSection.h"
#include <algorithm>

EnvelopeSection::EnvelopeSection(const visage::Font& f, EditCallback edit, int firstEnvNrpn)
    : Section(std::move(edit)), font(f),
      attack(firstEnvNrpn, "Attack", f), decay(firstEnvNrpn + 1, "Decay", f),
      sustain(firstEnvNrpn + 2, "Sustain", f), release(firstEnvNrpn + 3, "Release", f) {}

void EnvelopeSection::setRows(std::vector<Row> upperRows, const char* envelopeTitle) {
    rows = std::move(upperRows);
    rows.push_back({envelopeTitle, {&attack, &decay, &sustain, &release}});
    for (const auto& row : rows)
        for (auto* c : row.controls)
            add(*c);
    addChild(envelope);
}

void EnvelopeSection::show(const std::optional<p6::Program>& sound) {
    Section::show(sound);
    if (sound)
        envelope.show(EnvelopeView::Shape{*attack.shown(), *decay.shown(), *sustain.shown(), *release.shown()});
    else
        envelope.show(std::nullopt);
}

float EnvelopeSection::padding() const { return std::max(2.0f, std::min(width(), height()) * 0.025f); }

float EnvelopeSection::bandHeight() const {
    const float n = static_cast<float>(std::max<std::size_t>(1, rows.size()));
    return (height() - (n + 1) * padding()) / n;
}

float EnvelopeSection::titleHeight() const { return std::max(12.0f, bandHeight() * 0.18f); }

void EnvelopeSection::draw(visage::Canvas& canvas) {
    const float pad = padding(), band = bandHeight(), titleH = titleHeight();
    const auto titleFont = font.withSize(std::max(6.0f, titleH * 0.78f));

    canvas.setColor(0xffd8dce0);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const float y = pad + static_cast<float>(i) * (band + pad);
        canvas.text(rows[i].title, titleFont, visage::Font::kLeft, pad, y, width() - 2 * pad, titleH);
    }
}

void EnvelopeSection::resized() {
    if (rows.empty()) return;
    const float pad = padding(), band = bandHeight(), titleH = titleHeight();
    const float ctrlH = std::max(0.0f, band - titleH);
    const float colW = (width() - 7 * pad) / 6;

    const auto place = [&](visage::Frame& f, std::size_t column, std::size_t row, int columns = 1) {
        const float x = pad + static_cast<float>(column) * (colW + pad);
        const float y = pad + static_cast<float>(row) * (band + pad) + titleH;
        f.setBounds(x, y, static_cast<float>(columns) * (colW + pad) - pad, ctrlH);
    };

    for (std::size_t r = 0; r < rows.size(); ++r)
        for (std::size_t c = 0; c < rows[r].controls.size(); ++c)
            place(*rows[r].controls[c], c, r);
    place(envelope, 4, rows.size() - 1, 2);
}
