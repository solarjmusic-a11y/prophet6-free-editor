#pragma once
#include "Section.h"
#include <vector>

// Rows of controls with titles. The last row is an ADSR envelope and its drawn curve.
class EnvelopeSection : public Section {
public:
    EnvelopeSection(const visage::Font& font, EditCallback edit, int firstEnvNrpn);

    void show(const std::optional<p6::Program>& sound) override;
    void draw(visage::Canvas& canvas) override;
    void resized() override;

protected:
    struct Row {
        const char* title;
        std::vector<Control*> controls;
    };

    void setRows(std::vector<Row> upperRows, const char* envelopeTitle);

private:
    float padding() const;
    float bandHeight() const;
    float titleHeight() const;

    const visage::Font font;
    Knob attack, decay, sustain, release;
    EnvelopeView envelope;
    std::vector<Row> rows;
};
