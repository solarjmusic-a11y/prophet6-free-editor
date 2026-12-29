#include "Section.h"

Section::Section(EditCallback onEdit) : edit(std::move(onEdit)) {}

void Section::show(const std::optional<p6::Program>& sound) {
    for (const auto& [nrpn, c] : controls)
        c->show(sound ? std::optional(valueOf(*sound, nrpn)) : std::nullopt);
}

Control* Section::control(int nrpn) const {
    for (const auto& [n, c] : controls)
        if (n == nrpn) return c;
    return nullptr;
}

void Section::add(Control& c) {
    c.onEdit = edit;
    addChild(c);
    controls.emplace_back(c.nrpn(), &c);
}

int Section::valueOf(const p6::Program& sound, int nrpn) {
    return sound.data.at(static_cast<std::size_t>(p6::findParameter(nrpn)->offset));
}
