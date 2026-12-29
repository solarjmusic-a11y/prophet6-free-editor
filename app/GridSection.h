#pragma once
#include "Section.h"
#include <vector>

// Lays out named groups of controls on a fixed row/column grid.
class GridSection : public Section {
public:
    GridSection(const visage::Font& font, EditCallback edit, int rows, int columns);

    void draw(visage::Canvas& canvas) override;
    void resized() override;

protected:
    struct Group {
        const char* title;
        int row, column; // of its first control; the others follow to the right
        std::vector<Control*> controls;
    };

    void setGroups(std::vector<Group> newGroups);

private:
    float rowHeight() const { return height() / static_cast<float>(rowCount); }
    float columnWidth() const { return width() / static_cast<float>(columnCount); }
    float titleHeight() const { return 0.18f * std::min(rowHeight(), columnWidth()); }

    const visage::Font font;
    const int rowCount, columnCount;
    std::vector<Group> groups;
};
