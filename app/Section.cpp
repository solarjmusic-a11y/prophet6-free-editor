#include "Section.h"

Section::Section(EditCallback onEdit) : edit(std::move(onEdit)) {}

void Section::show(const std::optional<p6::Program>& sound) {
    for (auto* c : controls)
        c->showFrom(sound);
}

Control* Section::control(int nrpn) const {
    for (auto* c : controls)
        if (c->nrpn() == nrpn) return c;
    return nullptr;
}

void Section::add(Control& c) {
    c.onEdit = edit;
    addChild(c);
    controls.push_back(&c);
}
