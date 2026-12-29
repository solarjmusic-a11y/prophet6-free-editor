// Works the controls the way the mouse and keyboard would, without a window.
#include "SoundPanel.h"
#include <embedded/fonts.h>
#include <iostream>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl;
    if (!ok) ++failures;
}

static visage::MouseEvent at(float x, float y, int clicks = 1, int modifiers = 0) {
    visage::MouseEvent e;
    e.position = {x, y};
    e.button_id = visage::kMouseButtonLeft;
    e.button_state = visage::kMouseButtonLeft;
    e.repeat_click_count = clicks;
    e.modifiers = modifiers;
    return e;
}

int main() {
    const visage::Font font(14, visage::fonts::Lato_Regular_ttf);
    std::vector<p6::ParameterChange> edits;
    bool possible = true;
    const auto edit = [&](p6::ParameterChange c) { if (possible) edits.push_back(c); return possible; };

    Knob knob(45, "Frequency", font); // 0-164
    knob.onEdit = edit;
    knob.setBounds(0, 0, 100, 100);
    const auto drag = [&](float dy, int modifiers = 0) {
        knob.processMouseDown(at(50, 30));
        knob.processMouseDrag(at(50, 30 - dy, 1, modifiers));
        knob.processMouseUp(at(50, 30 - dy));
    };

    drag(50);
    check(edits.empty() && !knob.shown(), "nothing to turn without a sound");
    knob.show(100);
    drag(10);
    check(edits.size() == 1 && edits[0].nrpn == 45 && edits[0].value == 108 && knob.shown() == 108, "drag up");
    drag(-10);
    check(knob.shown() == 100, "drag down");
    drag(6, visage::kModifierShift);
    check(knob.shown() == 101, "fine drag");
    possible = false;
    drag(50);
    check(knob.shown() == 101, "a refused edit is not shown");
    possible = true;

    knob.processMouseDown(at(50, 30));
    knob.show(20); // turned on the synth at the same time
    knob.processMouseDrag(at(50, 20));
    check(knob.shown() == 28, "a drag goes on from the synth's value");
    knob.show(std::nullopt);
    const auto before = edits.size();
    knob.processMouseDrag(at(50, 0));
    check(edits.size() == before, "a drag ends with the sound");
    knob.show(50);
    knob.processMouseDrag(at(50, 0));
    check(knob.shown() == 50, "and does not go on in the next one");

    knob.processMouseDown(at(50, 30, 2));
    check(knob.shown() == 164, "double-click resets");
    knob.processMouseUp(at(50, 30));

    auto wheel = at(50, 30);
    wheel.precise_wheel_delta_y = -0.5f;
    knob.processMouseWheel(wheel);
    check(knob.shown() == 164, "half a wheel step waits");
    knob.processMouseWheel(wheel);
    check(knob.shown() == 163, "wheel");

    const auto type = [&](const char* text) {
        knob.processMouseDown(at(50, 70));
        knob.processMouseUp(at(50, 70));
        if (!knob.entry().isVisible()) return false;
        knob.entry().setText(text);
        return true;
    };
    check(type("42"), "click the number to type");
    knob.entry().enterPressed();
    check(knob.shown() == 42 && !knob.entry().isVisible(), "typed value");
    type("nonsense");
    knob.entry().enterPressed();
    check(knob.shown() == 42, "nonsense is ignored");
    type("99");
    knob.entry().escapePressed();
    check(knob.shown() == 42 && !knob.entry().isVisible(), "Escape cancels");
    type("99");
    knob.show(std::nullopt);
    check(!knob.entry().isVisible(), "typing ends with the sound");

    Switch button(48, "Velocity", font);
    button.onEdit = edit;
    button.setBounds(0, 0, 100, 100);
    button.processMouseDown(at(50, 50));
    check(!button.shown(), "no switch without a sound");
    button.show(0);
    button.processMouseDown(at(50, 50));
    check(button.shown() == 1, "switch on");
    button.processMouseDown(at(50, 50));
    check(button.shown() == 0, "switch off");

    Selector selector(47, "Keyboard", font);
    selector.onEdit = edit;
    selector.show(0);
    selector.choose(2);
    check(selector.shown() == 2 && edits.back().nrpn == 47 && edits.back().value == 2, "selector");

    edits.clear();
    SoundPanel panel(font, edit);
    panel.setBounds(0, 0, 700, 400);
    panel.show(p6::Program{});
    panel.show(std::nullopt);
    check(edits.empty(), "showing a sound sends nothing");
    return failures ? 1 : 0;
}
