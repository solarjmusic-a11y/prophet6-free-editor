#include "GridSection.h"
#include <algorithm>

GridSection::GridSection(const visage::Font& f, EditCallback edit, int rows, int columns)
    : Section(std::move(edit)), font(f), rowCount(rows), columnCount(columns) {}

void GridSection::setGroups(std::vector<Group> newGroups) {
    groups = std::move(newGroups);
    for (const auto& group : groups)
        for (auto* c : group.controls) add(*c);
}

void GridSection::draw(visage::Canvas& canvas) {
    const float titleH = titleHeight(), rowH = rowHeight(), colW = columnWidth();
    const auto titleFont = font.withSize(std::max(6.0f, titleH * 0.8f));
    canvas.setColor(0xffd8dce0);
    for (const auto& group : groups)
        canvas.text(group.title, titleFont, visage::Font::kLeft,
                    static_cast<float>(group.column) * colW + titleH / 2,
                    static_cast<float>(group.row) * rowH,
                    static_cast<float>(group.controls.size()) * colW - titleH / 2, titleH);
}

void GridSection::resized() {
    const float titleH = titleHeight(), rowH = rowHeight(), colW = columnWidth();
    const float gap = 0.05f * std::min(rowH, colW);
    for (const auto& group : groups) {
        float x = static_cast<float>(group.column) * colW;
        for (auto* c : group.controls) {
            c->setBounds(x + gap, static_cast<float>(group.row) * rowH + titleH + gap,
                         colW - 2 * gap, rowH - titleH - 2 * gap);
            x += colW;
        }
    }
}
