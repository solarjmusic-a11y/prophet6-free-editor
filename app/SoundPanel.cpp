#include "SoundPanel.h"
#include "AmpSection.h"
#include "FilterSection.h"
#include "ModSection.h"
#include "OscillatorSection.h"
#include "PlaySection.h"
#include <algorithm>

namespace {
constexpr float kTabGap = 4.0f, kMaxTabWidth = 115.0f;
constexpr unsigned kPanelBg = 0xff22262c, kInactiveTab = 0xff1e2228;
constexpr unsigned kText = 0xffd8dce0, kDimText = 0xff8a929b, kAccent = 0xffff9a3c;
} // namespace

SoundPanel::SoundPanel(const visage::Font& f, Section::EditCallback edit) : font(f) {
    addSection("Oscillators", std::make_unique<OscillatorSection>(font, edit));
    addSection("Filter", std::make_unique<FilterSection>(font, edit));
    addSection("Amp", std::make_unique<AmpSection>(font, edit));
    addSection("Mod", std::make_unique<ModSection>(font, edit));
    addSection("Play", std::make_unique<PlaySection>(font, std::move(edit)));
}

void SoundPanel::addSection(std::string name, std::unique_ptr<Section> s) {
    const bool first = tabs.empty();
    s->show(currentSound);
    addChild(s.get(), first);
    tabs.push_back({std::move(name), std::move(s)});
    resized();
    redraw();
}

void SoundPanel::selectTab(std::size_t index) {
    if (index >= tabs.size() || index == active) return;
    tabs[active].section->setVisible(false);
    active = index;
    tabs[active].section->setVisible(true);
    redraw();
}

void SoundPanel::show(const std::optional<p6::Program>& sound) {
    currentSound = sound;
    for (auto& tab : tabs)
        tab.section->show(sound);
}

float SoundPanel::tabBarHeight() const {
    return std::clamp(height() * 0.085f, 24.0f, 32.0f);
}

float SoundPanel::tabWidth() const {
    if (tabs.empty()) return 0;
    const float n = static_cast<float>(tabs.size());
    return std::min(kMaxTabWidth, (width() - (n - 1) * kTabGap) / n);
}

void SoundPanel::draw(visage::Canvas& canvas) {
    const float barH = tabBarHeight(), tabW = tabWidth();
    const auto tabFont = font.withSize(std::max(6.0f, barH * 0.45f));

    for (std::size_t i = 0; i < tabs.size(); ++i) {
        const float x = static_cast<float>(i) * (tabW + kTabGap);
        const bool selected = i == active;
        canvas.setColor(selected ? kPanelBg : kInactiveTab);
        canvas.roundedRectangle(x, 0, tabW, barH + 6, 6);
        if (selected) {
            canvas.setColor(kAccent);
            canvas.rectangle(x + 6, 0, std::max(0.0f, tabW - 12), 2);
        }
        canvas.setColor(selected ? kText : kDimText);
        canvas.text(tabs[i].name, tabFont, visage::Font::kCenter, x, 2, tabW, barH - 2);
    }

    canvas.setColor(kPanelBg);
    canvas.roundedRectangle(0, barH, width(), std::max(0.0f, height() - barH), 6);
}

void SoundPanel::resized() {
    const float barH = tabBarHeight();
    const float bodyH = std::max(0.0f, height() - barH);
    for (auto& tab : tabs)
        tab.section->setBounds(0, barH, width(), bodyH);
}

void SoundPanel::mouseDown(const visage::MouseEvent& e) {
    if (!e.isLeftButton() || tabs.empty() || e.position.y >= tabBarHeight()) return;
    const float tabW = tabWidth(), stride = tabW + kTabGap;
    if (e.position.x < 0) return;
    const auto index = static_cast<std::size_t>(e.position.x / stride);
    if (index < tabs.size() && e.position.x <= static_cast<float>(index) * stride + tabW)
        selectTab(index);
}
