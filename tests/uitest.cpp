// Works the controls the way the mouse and keyboard would, without a window.
#include "LibraryView.h"
#include "OscillatorSection.h"
#include "Paths.h"
#include "SoundPanel.h"
#include <embedded/fonts.h>
#include <fstream>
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

// Checks across several sizes that all children stay inside the container and do not overlap.
static bool fitsWithoutOverlap(visage::Frame& target, const visage::Frame& container,
                               const std::vector<visage::Frame*>& items) {
    bool ok = true;
    for (const auto& [w, h] : {std::pair{140.0f, 600.0f}, {2000.0f, 200.0f}, {1500.0f, 900.0f}, {740.0f, 350.0f}}) {
        target.setBounds(0, 0, w, h);
        for (auto* a : items) {
            ok = ok && a->width() > 0 && a->height() > 0 && a->x() >= 0 && a->y() >= 0 &&
                 a->right() <= container.width() && a->bottom() <= container.height();
            for (auto* b : items)
                ok = ok && (a == b || a->right() <= b->x() || b->right() <= a->x() ||
                            a->bottom() <= b->y() || b->bottom() <= a->y());
        }
    }
    return ok;
}

// Changes a control by one step, the way each kind is used.
static void useControl(Control* c, visage::Frame& window) {
    const float x = c->width() / 2, y = c->height() * 0.4f;
    if (dynamic_cast<Knob*>(c)) {
        auto turn = at(x, y);
        turn.precise_wheel_delta_y = 1;
        c->processMouseWheel(turn);
        return;
    }
    c->processMouseDown(at(x, y));
    if (auto* menu = menuIn(window)) {
        const auto* p = p6::findParameter(c->nrpn());
        const int cur = c->shown().value_or(p->min);
        const int next = cur < p->max ? cur + 1 : p->min;
        menu->optionSelected(visage::PopupMenu("", next), nullptr);
        menu->timerCallback(); // closes it
    }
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
        std::vector<visage::Frame*> items;
        for (auto* child : section.children())
            if (auto* c = dynamic_cast<Control*>(child)) { controls.push_back(c); items.push_back(c); }

        check(fitsWithoutOverlap(section, section, items), "the oscillator controls fit and do not overlap");

        edits.clear();
        for (auto* c : controls) useControl(c, window);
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
            useControl(c, window);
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
        namespace fs = std::filesystem;
        const auto folder = fs::temp_directory_path() / ("p6 library test " + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        const auto write = [&](const fs::path& file, int count, const std::string& prefix, int hoursAgo) {
            fs::create_directories(file.parent_path());
            {
                std::ofstream out(file, std::ios::binary);
                for (int i = 0; i < count; ++i) {
                    p6::Program p;
                    p.setName(prefix + " " + std::to_string(i));
                    const auto dump = p6::makeProgramDump({i / 100, i % 100}, p);
                    out.write(reinterpret_cast<const char*>(dump.data()), static_cast<std::streamsize>(dump.size()));
                }
            }
            fs::last_write_time(file, fs::file_time_type::clock::now() - std::chrono::hours(hoursAgo));
        };
        LibraryView view(font, folder);
        view.setBounds(0, 0, 740, 350);
        std::vector<std::string> played;
        int back = 0, kept = 0;
        bool possible = true;
        std::optional<p6::Slot> backTo;
        std::optional<p6::Slot> slot;
        view.onPlay = [&](const p6::Program& p, std::optional<p6::Slot> from) { if (possible) { played.push_back(p.name()); slot = from; } return possible; };
        view.onBack = [&](std::optional<p6::Slot> to) { ++back; backTo = to; return true; };
        view.onKeep = [&] { ++kept; return true; };
        check(view.status().find("No backup yet") == 0, "without backups the library says what to do");

        write(folder / "old.syx", 5, "Old", 2);
        write(folder / "new.syx", 1000, "New", 1);
        view.refresh();
        check(view.status().find("1000 of 1000 programs") == 0, "the newest backup is opened");
        auto& list = view.programs();
        check(list.scrollableHeight() == 250 * 22, "all of it can be scrolled to");
        const float row = 22, column = (740 - 20) / 4.0f; // four columns fit
        list.processMouseDown(at(column * 1.5f, row * 2.5f, 1));
        check(list.selected() && list.selected()->program.name() == "New 9", "a click selects");
        check(played.empty(), "nothing can be played without a synth");

        const auto stored = [&](int i) { p6::Program p; p.setName("New " + std::to_string(i)); return p; };
        LibraryView::Synth synth;
        synth.connected = synth.ready = true;
        synth.sound = stored(5);
        view.update(synth);
        check(view.original().name() == "005 New 5" && !view.original().button().isVisible() && list.selected()->slot == p6::Slot({0, 5}),
              "the current sound is mine, with the number found by its name");
        synth.sound->data[3] ^= 1;
        view.update(synth);
        check(view.original().name() == "005 New 5 (edited)", "and so it says if it was edited");
        const auto mine = *synth.sound;
        list.processMouseDown(at(column * 1.5f, row * 2.5f, 1));
        check(played == std::vector<std::string>{"New 9"} && slot == p6::Slot({0, 9}), "one click plays");
        list.processMouseDown(at(column * 2.5f, row * 2.5f, 1));
        list.processMouseDown(at(column * 3.5f, row * 2.5f, 1));
        check(played.size() == 1, "clicks wait while a program is loading");
        synth.ready = false;
        view.update(synth);
        check(played.size() == 1 && list.selected()->program.name() == "New 11", "the last one is highlighted already");
        synth.ready = true;
        view.update(synth);
        check(played.size() == 2 && played.back() == "New 11", "and only that one plays");
        const auto trial = [&](int i) {
            synth.sound = stored(i);
            synth.slot = p6::Slot{i / 100, i % 100};
            synth.trial = SynthTasks::Trial{{mine, {}}, {stored(i), synth.slot}};
            view.update(synth);
        };
        trial(11);
        check(view.original().name() == "005 New 5 (edited)" && view.original().button().isVisible(), "my sound stays on screen");
        check(view.trying().caption() == "TRYING" && view.trying().name() == "011 New 11" && view.trying().button().isVisible(), "next to the one being tried");

        visage::KeyEvent key(visage::KeyCode::Down, 0, true);
        check(list.keyPress(key) && played.back() == "New 15", "an arrow key plays the next one");
        trial(15);
        check(!list.keyPress(visage::KeyEvent(visage::KeyCode::Space, 0, true)) && !list.keyPress(visage::KeyEvent(visage::KeyCode::Down, visage::kModifierShift, true)),
              "other keys are left to the host");
        list.processMouseDown(at(5, 5));
        list.processMouseDown(at(5, 5, 2)); // waits
        auto count = played.size();
        synth.trial->asking = true;
        view.update(synth);
        check(played.size() == count, "the second click of a double-click does not answer the question");
        check(list.selected()->program.name() == "New 15" && view.trying().caption().find("KEEP IT") != std::string::npos && view.trying().name() == "015 New 15 (edited)",
              "a refused program is not highlighted, and the view asks about the edits");
        view.original().button().onToggle().callback(nullptr, false);
        check(back == 1 && backTo == p6::Slot({0, 5}), "back, with the number found");
        trial(15);
        view.trying().button().onToggle().callback(nullptr, false);
        check(kept == 1, "keep");
        synth.trial.reset();
        view.update(synth);
        check(view.original().name() == "015 New 15" && !view.trying().button().isVisible(), "then the tried one is mine");
        possible = false;
        ++synth.timesChosen;
        list.processMouseDown(at(5, 5));
        view.update(synth);
        possible = true;
        ++synth.timesChosen;
        count = played.size();
        view.update(synth);
        view.update(synth);
        check(played.size() == count, "a program chosen on the synth cancels a waiting click");
        possible = false;
        list.processMouseDown(at(5, 5));
        possible = true;
        view.update(synth);
        check(played.size() == count + 1, "what is not possible yet is tried again");
        view.update({});
        check(!view.original().button().isVisible() && view.original().name() == "Not connected", "without a synth there is no sound");

        list.setYPosition(row * 100);
        list.processMouseDown(at(5, 5));
        check(list.selected()->program.name() == "New 400", "a click after scrolling");
        list.setYPosition(1e6f);
        view.setBounds(0, 0, 740, 360);
        list.processMouseDown(at(5, list.height() - 5));
        check(list.selected()->program.name() == "New 996", "the last row can be reached, also after resizing");

        view.search().setText("new 99");
        view.search().onTextChange().callback();
        check(view.status().find("19 of 1000 programs") == 0 && list.selected() && list.selected()->program.name() == "New 996", "search keeps a selection it finds");
        list.processMouseDown(at(5, 5));
        check(list.selected()->program.name() == "New 99", "clicks go to what was found");
        list.processMouseDown(at(5, row * 5));
        check(list.selected()->program.name() == "New 99", "a click below the list changes nothing");
        view.search().setText("new 1");
        view.search().onTextChange().callback();
        list.setYPosition(row * 10);
        view.search().setText("new");
        view.search().onTextChange().callback();
        check(list.yPosition() == 0, "a new search starts at the top");
        view.search().setText("nothing");
        view.search().onTextChange().callback();
        check(!list.selected(), "a selection that is not found is gone");
        view.search().escapePressed();
        check(view.status().find("1000 of 1000 programs") == 0, "Escape clears the search");

        const auto dropped = folder / "elsewhere" / pathFrom("b\xC3\xA4nk.syx");
        write(dropped, 3, "Dropped", 0);
        view.dropFiles({pathText(dropped)});
        check(view.status().find("3 of 3 programs") == 0, "a dropped file is opened, whatever its name");
        write(folder / "newer.syx", 7, "Newer", 0);
        view.refresh();
        check(view.status().find("3 of 3 programs") == 0, "and stays when there is a new backup");
        { std::ofstream(folder / "elsewhere" / "text.syx") << "not a bank"; }
        view.dropFiles({pathText(folder / "elsewhere" / "text.syx")});
        check(view.status().find("No Prophet-6 programs") == 0, "a file without programs is refused");
        list.processMouseDown(at(5, 5));
        check(list.selected() && list.selected()->program.name() == "Dropped 0", "and the old list stays");
        view.update(synth);
        list.processMouseDown(at(5, 5));
        check(played.back() == "Dropped 0" && !slot, "the program numbers of a dropped file are not used");
        view.dropFiles({pathText(folder / "old.syx")});
        synth.sound->data[9] ^= 1; // anything new
        view.update(synth);
        list.processMouseDown(at(5, 5));
        check(played.back() == "Old 0" && slot == p6::Slot({0, 0}), "those of an older backup are");
        fs::remove_all(folder);
        check(back == 1 && kept == 1, "nothing was put back or kept by itself");
    }

    {
        Focus focus;
        visage::Frame window;
        SoundPanel panel(font, edit);
        window.addChild(panel);
        window.setEventHandler(&focus.handler);
        window.setBounds(0, 0, 760, 700);
        panel.setBounds(0, 0, 740, 351);

        auto *oscillators = panel.section(0), *filter = panel.section(1), *amp = panel.section(2), *mod = panel.section(3), *play = panel.section(4);
        check(dynamic_cast<OscillatorSection*>(oscillators) && filter && amp && mod && play && panel.tabCount() == 5 &&
                  panel.activeTab() == 0 && oscillators->isVisible() && !filter->isVisible() && !amp->isVisible() &&
                  !mod->isVisible() && !play->isVisible(),
              "SoundPanel starts with the oscillators");
        check(filter && fitsWithoutOverlap(panel, *filter, filter->children()), "FilterSection controls fit and do not overlap");
        check(amp && fitsWithoutOverlap(panel, *amp, amp->children()), "AmpSection controls fit and do not overlap");
        check(mod && fitsWithoutOverlap(panel, *mod, mod->children()), "ModSection controls fit and do not overlap");
        check(play && fitsWithoutOverlap(panel, *play, play->children()), "PlaySection controls fit and do not overlap");
        panel.setBounds(0, 0, 740, 351);

        const auto testSection = [&](Section* section, const std::vector<std::pair<int, int>>& values,
                                     std::optional<EnvelopeView::Shape> expectedEnv, const char* name) {
            if (!section) { check(false, (std::string(name) + " exists").c_str()); return; }
            edits.clear();
            EnvelopeView* envView = nullptr;
            for (auto* child : section->children())
                if (auto* e = dynamic_cast<EnvelopeView*>(child)) envView = e;
            bool allFound = true, noneShown = true;
            for (const auto& [nrpn, _] : values) {
                auto* c = section->control(nrpn);
                if (!c) { allFound = false; continue; }
                if (c->shown()) noneShown = false;
                useControl(c, window);
            }
            check(allFound, (std::string(name) + " has all controls").c_str());
            check(noneShown && edits.empty() && !menuIn(window) && (!expectedEnv || (envView && !envView->shown())),
                  (std::string(name) + ": no sound means nothing can be edited").c_str());

            p6::Program program;
            for (const auto& [nrpn, val] : values)
                program.data[static_cast<std::size_t>(p6::findParameter(nrpn)->offset)] = static_cast<std::uint8_t>(val);
            panel.show(program);
            bool allMatch = true;
            for (const auto& [nrpn, val] : values)
                if (!section->control(nrpn) || section->control(nrpn)->shown() != val) allMatch = false;
            check(edits.empty() && allMatch && (!expectedEnv || (envView && envView->shown() == expectedEnv)),
                  (std::string(name) + ": showing a sound displays values and sends nothing").c_str());

            bool allEdited = true;
            for (const auto& [nrpn, val] : values) {
                auto* c = section->control(nrpn);
                const auto beforeCount = edits.size();
                const auto* p = p6::findParameter(nrpn);
                const int expected = p->max == 1 ? (val ? 0 : 1) : (val < p->max ? val + 1 : p->min);
                useControl(c, window);
                if (edits.size() != beforeCount + 1 || edits.back().nrpn != nrpn || edits.back().value != expected ||
                    c->shown() != expected)
                    allEdited = false;
            }
            check(allEdited, (std::string(name) + ": each control sends the right NRPN and value").c_str());
            panel.show(std::nullopt);
            if (expectedEnv) check(envView && !envView->shown(), (std::string(name) + ": envelope clears without a sound").c_str());
        };

        testSection(filter,
                    {{45, 120}, {46, 90}, {47, 1}, {48, 1}, {77, 180},
                     {49, 60},  {50, 40}, {51, 2}, {52, 0}, {82, 50},
                     {78, 30},  {79, 45}, {80, 100}, {81, 55}},
                    EnvelopeView::Shape{30, 45, 100, 55}, "FilterSection");
        testSection(amp,
                    {{62, 110}, {63, 40}, {66, 95}, {67, 15}, {68, 35}, {69, 85}, {70, 50}, {71, 1}},
                    EnvelopeView::Shape{15, 35, 85, 50}, "AmpSection");
        testSection(mod,
                    {{88, 100}, {89, 80}, {90, 2}, {91, 1},
                     {93, 1}, {94, 0}, {95, 1}, {96, 0}, {97, 1}, {98, 0},
                     {143, 150}, {144, 90}, {145, 0}, {146, 1}, {147, 0}, {148, 1}, {149, 0},
                     {109, 170}, {110, 1}, {111, 0}, {112, 1}, {113, 0}, {114, 1}, {115, 0}},
                    std::nullopt, "ModSection");
        testSection(play,
                    {{31, 5}, {156, 1}, {157, 3}, {158, 4}, {160, 1}, {161, 2}, {162, 1}, {163, 6}, {167, 128}},
                    std::nullopt, "PlaySection");

        // Tab switching hides the old section, shows the new one, and keeps the sound in sync.
        edits.clear();
        p6::Program program;
        program.data[static_cast<std::size_t>(p6::findParameter(2)->offset)] = 99;
        program.data[static_cast<std::size_t>(p6::findParameter(45)->offset)] = 88;
        program.data[static_cast<std::size_t>(p6::findParameter(62)->offset)] = 77;
        program.data[static_cast<std::size_t>(p6::findParameter(88)->offset)] = 66;
        program.data[static_cast<std::size_t>(p6::findParameter(167)->offset)] = 140;
        panel.show(program);
        panel.processMouseDown(at(130, 12)); // click second tab (Filter)
        check(panel.activeTab() == 1 && filter->isVisible() && !oscillators->isVisible() && !amp->isVisible() &&
                  !mod->isVisible() && !play->isVisible() && filter->control(45)->shown() == 88,
              "clicking a tab switches sections and shows the current sound");
        panel.processMouseDown(at(250, 12)); // click third tab (Amp)
        check(panel.activeTab() == 2 && amp->isVisible() && !filter->isVisible() && !oscillators->isVisible() &&
                  !mod->isVisible() && !play->isVisible() && amp->control(62)->shown() == 77,
              "clicking the Amp tab switches to it and shows the current sound");
        panel.processMouseDown(at(370, 12)); // click fourth tab (Mod)
        check(panel.activeTab() == 3 && mod->isVisible() && !amp->isVisible() && !filter->isVisible() &&
                  !oscillators->isVisible() && !play->isVisible() && mod->control(88)->shown() == 66,
              "clicking the Mod tab switches to it and shows the current sound");
        panel.processMouseDown(at(490, 12)); // click fifth tab (Play)
        check(panel.activeTab() == 4 && play->isVisible() && !mod->isVisible() && !amp->isVisible() &&
                  !filter->isVisible() && !oscillators->isVisible() && play->control(167)->shown() == 140,
              "clicking the Play tab switches to it and shows the current sound");
        panel.processMouseDown(at(20, 12)); // click first tab
        check(panel.activeTab() == 0 && !filter->isVisible() && !amp->isVisible() && !mod->isVisible() &&
                  !play->isVisible() && oscillators->isVisible() && oscillators->control(2)->shown() == 99 && edits.empty(),
              "clicking first tab switches back");

        panel.show(std::nullopt);
        check(edits.empty() && !filter->control(49)->shown() && !oscillators->control(2)->shown() &&
                  !amp->control(62)->shown() && !mod->control(88)->shown() && !play->control(167)->shown(),
              "clearing the sound clears all tabs without sending");
        window.setEventHandler(nullptr);
    }
    return failures ? 1 : 0;
}
