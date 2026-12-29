// Works the controls the way the mouse and keyboard would, without a window.
#include "OscillatorSection.h"
#include "SoundPanel.h"
#include <embedded/fonts.h>
#include <iostream>
#include <map>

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

// Keeps track of the keyboard focus the way a window does.
struct Focus {
    Focus() {
        handler.request_keyboard_focus = [this](visage::Frame* f) {
            if (f == focused) return;
            auto* old = std::exchange(focused, f);
            if (old) old->processFocusChanged(false, false);
            if (focused) focused->processFocusChanged(true, false);
        };
        handler.keyboard_focused_frame = [this] { return focused; };
        handler.remove_from_hierarchy = [this](visage::Frame* f) { if (f == focused) focused = nullptr; };
    }
    visage::FrameEventHandler handler;
    visage::Frame* focused = nullptr;
};

static visage::PopupMenuFrame* menuIn(const visage::Frame& window) {
    for (auto* child : window.children())
        if (auto* m = dynamic_cast<visage::PopupMenuFrame*>(child)) return m;
    return nullptr;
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

    {
        Focus focus;
        visage::Frame window;
        Knob inWindow(45, "Frequency", font);
        inWindow.onEdit = edit;
        window.addChild(inWindow);
        window.setEventHandler(&focus.handler);
        inWindow.setBounds(0, 0, 100, 100);
        inWindow.show(10);
        const auto open = [&] {
            inWindow.processMouseDown(at(50, 70));
            inWindow.entry().setText("77");
            return focus.focused == &inWindow.entry();
        };
        check(open(), "typing takes the keyboard focus");
        focus.handler.request_keyboard_focus(nullptr);
        check(!inWindow.entry().isVisible() && inWindow.shown() == 10, "clicking elsewhere cancels typing");
        open();
        auto scroll = at(50, 30);
        scroll.precise_wheel_delta_y = 3;
        inWindow.processMouseWheel(scroll);
        check(inWindow.shown() == 10, "the wheel does nothing while typing");
        inWindow.entry().enterPressed();
        check(inWindow.shown() == 77, "Enter accepts, although hiding the field takes its focus");
        window.setEventHandler(nullptr);
    }
    {
        Focus focus;
        visage::Frame window;
        Selector selector(47, "Keyboard", font);
        selector.onEdit = edit;
        window.addChild(selector);
        window.setEventHandler(&focus.handler);
        window.setBounds(0, 0, 400, 400);
        selector.setBounds(0, 0, 100, 100);
        selector.processMouseDown(at(50, 40));
        check(!menuIn(window), "no menu without a sound");
        selector.show(0);
        selector.processMouseDown(at(50, 40));
        auto* menu = menuIn(window);
        check(menu != nullptr, "a click opens the menu");
        if (menu) menu->optionSelected(visage::PopupMenu("Full", 2), nullptr);
        check(selector.shown() == 2 && edits.back().nrpn == 47 && edits.back().value == 2, "a menu choice is an edit");
        if (menu) menu->timerCallback(); // closes it
        check(!menuIn(window), "then the menu is gone");

        selector.processMouseDown(at(50, 40));
        menu = menuIn(window);
        const auto count = edits.size();
        selector.show(std::nullopt); // another program was chosen on the synth
        selector.show(1);
        if (menu) menu->optionSelected(visage::PopupMenu("Off", 0), nullptr);
        check(menu && edits.size() == count && selector.shown() == 1, "an old menu cannot change the next sound");
        if (menu) menu->timerCallback();
        window.setEventHandler(nullptr);
    }

    {
        Focus focus;
        visage::Frame window;
        OscillatorSection section(font, edit);
        window.addChild(section);
        window.setEventHandler(&focus.handler);
        window.setBounds(0, 0, 740, 350);
        std::vector<Control*> controls;
        for (auto* child : section.children())
            if (auto* c = dynamic_cast<Control*>(child)) controls.push_back(c);

        bool inside = true, apart = true;
        for (const auto& [w, h] : {std::pair{140.0f, 600.0f}, {2000.0f, 200.0f}, {1500.0f, 900.0f}, {740.0f, 350.0f}}) {
            section.setBounds(0, 0, w, h);
            for (auto* a : controls) {
                inside = inside && a->width() > 0 && a->height() > 0 && a->x() >= 0 && a->y() >= 0 && a->right() <= section.width() && a->bottom() <= section.height();
                for (auto* b : controls)
                    apart = apart && (a == b || a->right() <= b->x() || b->right() <= a->x() || a->bottom() <= b->y() || b->bottom() <= a->y());
            }
        }
        check(inside && apart, "the oscillator controls fit and do not overlap");

        // Changes each control by one step, the way each kind is used.
        const auto use = [&](Control* c) {
            const float x = c->width() / 2, y = c->height() * 0.4f;
            if (dynamic_cast<Knob*>(c)) {
                auto turn = at(x, y);
                turn.precise_wheel_delta_y = 1;
                c->processMouseWheel(turn);
                return;
            }
            c->processMouseDown(at(x, y));
            if (auto* menu = menuIn(window)) {
                menu->optionSelected(visage::PopupMenu("", c->shown().value_or(0) + 1), nullptr);
                menu->timerCallback(); // closes it
            }
        };
        edits.clear();
        for (auto* c : controls) use(c);
        check(edits.empty(), "no oscillator edits without a sound");

        const std::map<std::string, int> values{ // each different where the range allows it
            {"osc1_freq", 11}, {"osc1_sync", 1}, {"osc1_level", 12}, {"osc1_shape", 13}, {"osc1_pw", 14}, {"osc2_freq", 15},
            {"osc2_fine", 16}, {"osc2_level", 17}, {"osc2_shape", 18}, {"osc2_pw", 19}, {"osc2_lowfreq", 1}, {"osc2_key", 1},
            {"sub_level", 20}, {"glide_mode", 2}, {"glide_on", 1}, {"glide_rate", 21}, {"noise_level", 22}, {"slop", 23}};
        p6::Program sound;
        std::map<int, int> expected; // by NRPN: a switch goes off, the others one step up
        for (const auto& p : p6::programParameters())
            if (const auto v = values.find(p.id); v != values.end()) {
                sound.data[static_cast<std::size_t>(p.offset)] = static_cast<std::uint8_t>(v->second);
                expected[p.nrpn] = p.max == 1 ? 0 : v->second + 1;
            }
        section.show(sound);
        check(edits.empty(), "showing the oscillators sends nothing");
        bool one = true;
        std::map<int, int> sent;
        for (auto* c : controls) {
            const auto count = edits.size();
            use(c);
            one = one && edits.size() == count + 1;
            if (!edits.empty()) sent[edits.back().nrpn] = edits.back().value;
        }
        check(one && controls.size() == values.size() && sent == expected, "each oscillator control edits its own parameter");
        std::vector<Control*> menus;
        std::copy_if(controls.begin(), controls.end(), std::back_inserter(menus), [](auto* c) { return dynamic_cast<Selector*>(c) != nullptr; });
        check(menus.size() == 1 && menus[0]->shown() == 3, "only the glide mode has a menu");
        section.show(std::nullopt);
        check(std::none_of(controls.begin(), controls.end(), [](auto* c) { return c->shown().has_value(); }), "the oscillators empty with the sound");
        window.setEventHandler(nullptr);
    }

    {
        Focus focus;
        visage::Frame window;
        SoundPanel panel(font, edit);
        window.addChild(panel);
        window.setEventHandler(&focus.handler);
        window.setBounds(0, 0, 760, 700);
        panel.setBounds(0, 0, 740, 351);

        auto* filter = panel.section(0);
        check(filter != nullptr && panel.tabCount() == 1 && panel.activeTab() == 0, "SoundPanel starts with Filter tab");

        // Layout check across several sizes: all children stay inside and do not overlap.
        bool inside = true, apart = true;
        for (const auto& [w, h] : {std::pair{140.0f, 600.0f}, {2000.0f, 200.0f}, {1500.0f, 900.0f}, {740.0f, 351.0f}}) {
            panel.setBounds(0, 0, w, h);
            const auto& items = filter->children();
            for (auto* a : items) {
                inside = inside && a->width() > 0 && a->height() > 0 && a->x() >= 0 && a->y() >= 0 &&
                         a->right() <= filter->width() && a->bottom() <= filter->height();
                for (auto* b : items)
                    apart = apart && (a == b || a->right() <= b->x() || b->right() <= a->x() ||
                                      a->bottom() <= b->y() || b->bottom() <= a->y());
            }
        }
        check(inside && apart, "FilterSection controls fit and do not overlap");

        const std::pair<int, int> filterValues[] = {
            {45, 120}, {46, 90}, {47, 1}, {48, 1}, {77, 180},
            {49, 60},  {50, 40}, {51, 2}, {52, 0}, {82, 50},
            {78, 30},  {79, 45}, {80, 100}, {81, 55},
        };

        auto wheelStep = [](Control& c) {
            auto e = at(c.width() / 2, c.height() / 3);
            e.precise_wheel_delta_y = 1.0f;
            c.processMouseWheel(e);
        };

        // No sound: nothing can be edited.
        edits.clear();
        bool allFound = true, noneShown = true;
        for (const auto& [nrpn, _] : filterValues) {
            auto* c = filter ? filter->control(nrpn) : nullptr;
            if (!c) { allFound = false; continue; }
            if (c->shown()) noneShown = false;
            if (dynamic_cast<Knob*>(c)) wheelStep(*c);
            else c->processMouseDown(at(c->width() / 2, c->height() / 2));
        }
        check(allFound, "FilterSection has all 14 controls");
        check(noneShown && edits.empty() && !menuIn(window), "FilterSection: no sound means nothing can be edited");

        // Showing a sound updates every control and sends nothing.
        p6::Program program;
        for (const auto& [nrpn, val] : filterValues)
            program.data[static_cast<std::size_t>(p6::findParameter(nrpn)->offset)] = static_cast<std::uint8_t>(val);
        panel.show(program);
        bool allMatch = true;
        for (const auto& [nrpn, val] : filterValues)
            if (!filter || !filter->control(nrpn) || filter->control(nrpn)->shown() != val) allMatch = false;
        check(edits.empty() && allMatch, "FilterSection: showing a sound displays values and sends nothing");

        // Each control sends the right NRPN and value.
        bool allEdited = true;
        for (const auto& [nrpn, val] : filterValues) {
            auto* c = filter->control(nrpn);
            const auto beforeCount = edits.size();
            int expected = val;
            if (dynamic_cast<Knob*>(c)) {
                expected = val + 1;
                wheelStep(*c);
            } else if (dynamic_cast<Switch*>(c)) {
                expected = val ? 0 : 1;
                c->processMouseDown(at(c->width() / 2, c->height() / 2));
            } else if (dynamic_cast<Selector*>(c)) {
                expected = (val + 1) % 3;
                c->processMouseDown(at(c->width() / 2, c->height() / 2));
                if (auto* menu = menuIn(window)) {
                    menu->optionSelected(visage::PopupMenu("", expected), nullptr);
                    menu->timerCallback();
                }
            }
            if (edits.size() != beforeCount + 1 || edits.back().nrpn != nrpn || edits.back().value != expected ||
                c->shown() != expected)
                allEdited = false;
        }
        check(allEdited, "FilterSection: each control sends the right NRPN and value");

        // Tab switching hides the old section, shows the new one, and keeps the sound in sync.
        struct DummySection : Section {
            DummySection(const visage::Font& f, EditCallback cb) : Section(std::move(cb)), k(62, "Volume", f) { add(k); }
            Knob k;
        };
        edits.clear();
        auto second = std::make_unique<DummySection>(font, edit);
        auto* secondPtr = second.get();
        program.data[static_cast<std::size_t>(p6::findParameter(62)->offset)] = 99;
        panel.show(program);
        panel.addSection("Second", std::move(second));
        check(panel.tabCount() == 2 && panel.activeTab() == 0 && filter->isVisible() && !secondPtr->isVisible(),
              "adding a second tab keeps the first active");
        panel.processMouseDown(at(130, 12)); // click second tab
        check(panel.activeTab() == 1 && !filter->isVisible() && secondPtr->isVisible() &&
                  secondPtr->control(62)->shown() == 99 && edits.empty(),
              "clicking a tab switches sections and shows the current sound");
        panel.processMouseDown(at(20, 12)); // click first tab
        check(panel.activeTab() == 0 && filter->isVisible() && !secondPtr->isVisible(), "clicking first tab switches back");

        panel.show(std::nullopt);
        check(edits.empty() && !filter->control(49)->shown() && !secondPtr->control(62)->shown(),
              "clearing the sound clears all tabs without sending");
        window.setEventHandler(nullptr);
    }
    return failures ? 1 : 0;
}
