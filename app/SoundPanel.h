#pragma once
#include "Section.h"
#include <memory>
#include <string>
#include <vector>

// Arranges the synth sections in tabs and forwards the current sound to all of them.
class SoundPanel : public visage::Frame {
public:
    SoundPanel(const visage::Font& font, Section::EditCallback edit);

    void addSection(std::string name, std::unique_ptr<Section> section);
    void selectTab(std::size_t index);
    std::size_t activeTab() const { return active; }
    std::size_t tabCount() const { return tabs.size(); }
    Section* section(std::size_t index) const { return index < tabs.size() ? tabs[index].section.get() : nullptr; }

    void show(const std::optional<p6::Program>& sound);
    void draw(visage::Canvas& canvas) override;
    void resized() override;
    void mouseDown(const visage::MouseEvent& e) override;

private:
    struct Tab {
        std::string name;
        std::unique_ptr<Section> section;
    };

    float tabBarHeight() const;
    float tabWidth() const;

    const visage::Font font;
    std::vector<Tab> tabs;
    std::size_t active = 0;
    std::optional<p6::Program> currentSound;
};
