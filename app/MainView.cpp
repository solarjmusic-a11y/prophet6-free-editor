#include "MainView.h"
#include "p6/Parameters.h"
#include <algorithm>
#include <embedded/fonts.h>
#include <tuple>

namespace {
constexpr float kLabelWidth = 90, kRow = 30, kGap = 10;
constexpr int kUpdateMs = 30;

// Keeps the choice while that port exists; otherwise picks a Prophet-6 if there is one.
void updateChoice(const std::vector<std::string>& ports, std::string& chosen) {
    if (std::find(ports.begin(), ports.end(), chosen) != ports.end()) return;
    chosen.clear();
    for (const auto& p : ports)
        if (p.find("Prophet 6") != std::string::npos || p.find("Prophet-6") != std::string::npos) chosen = p;
}

void enable(visage::UiButton& button, bool on) {
    if (button.isActive() == on) return;
    button.setActive(on);
    button.setAlphaTransparency(on ? 1.0f : 0.35f);
}
} // namespace

void ProgressBar::draw(visage::Canvas& canvas) {
    canvas.setColor(0xff2b3037);
    canvas.roundedRectangle(0, 0, width(), height(), height() / 2);
    if (value <= 0) return;
    canvas.setColor(0xffff9a3c);
    canvas.roundedRectangle(0, 0, std::max(height(), width() * static_cast<float>(value)), height(), height() / 2);
}

void ProgressBar::set(double newValue) {
    if (value == newValue) return;
    value = newValue;
    redraw();
}

void sayFirstSteps(SynthTasks& tasks) {
    tasks.say("On the synth, open Globals and set MIDI SysEx to USB, MIDI Out to USB, and Param Xmit and Param Rcv to NR.");
    tasks.say("Then choose the Prophet-6 ports and press Connect.");
}

MainView::MainView(SynthTasks& t, bool host)
    : tasks(t), inHost(host), font(14, visage::fonts::Lato_Regular_ttf), inputButton("", font), outputButton("", font),
      connectButton("Connect", font), backUpButton("Back up", font), mapButton("Map parameters", font),
      cancelButton("Cancel", font), copyButton("Copy log", font), clockButton("", font),
      viewButton("Library", font), panel(font, [&t](p6::ParameterChange change) { return t.edit(change); }), library(font, t.backupFolder()) {
    for (auto* b : {&inputButton, &outputButton, &connectButton, &backUpButton, &mapButton, &cancelButton, &copyButton, &viewButton})
        addChild(b);
    if (inHost) addChild(clockButton);
    addChild(progressBar);
    addChild(panel);
    addChild(library, false);
    logView.setFont(font);
    logView.setMultiLine(true);
    logView.setJustification(visage::Font::kTopLeft);
    logView.setActive(false); // read-only
    addChild(logView);

    inputButton.onToggle() = [this](visage::Button*, bool) { choosePort(inputButton, ports.inputs, input); };
    outputButton.onToggle() = [this](visage::Button*, bool) { choosePort(outputButton, ports.outputs, output); };
    connectButton.onToggle() = [this](visage::Button*, bool) {
        if (input.empty() || output.empty()) tasks.say("Choose both MIDI ports first.");
        else tasks.connect(input, output);
    };
    backUpButton.onToggle() = [this](visage::Button*, bool) { tasks.backUp(); };
    mapButton.onToggle() = [this](visage::Button*, bool) { tasks.mapParameters(); };
    cancelButton.onToggle() = [this](visage::Button*, bool) {
        if (!tasks.state().busy) return;
        tasks.say("Cancelling...");
        tasks.cancel();
    };
    clockButton.onToggle() = [this](visage::Button*, bool) { tasks.setClock(!tasks.clock().isOn()); };
    viewButton.onToggle() = [this](visage::Button*, bool) {
        const bool showLibrary = !library.isVisible();
        library.setVisible(showLibrary);
        panel.setVisible(!showLibrary);
        viewButton.setText(showLibrary ? "Controls" : "Library");
        if (showLibrary) library.refresh();
    };
    library.onPlay = [this](const p6::Program& program, std::optional<p6::Slot> slot) { return tasks.audition(program, slot); };
    library.onBack = [this](std::optional<p6::Slot> slot) { return tasks.goBack(slot); };
    library.onKeep = [this] { return tasks.keepTrial(); };
    copyButton.onToggle() = [this](visage::Button*, bool) { setClipboardText(logText); };

    std::tie(input, output) = tasks.ports(); // after the window was closed and opened again
    timer.onTimerCallback() = [this] { update(); };
    timer.startTimer(kUpdateMs);
    update();
}

bool MainView::requestClose(std::function<void()> whenIdle) {
    if (!tasks.state().busy) return true;
    if (!onIdle) tasks.say("Finishing before closing...");
    onIdle = std::move(whenIdle);
    tasks.cancel();
    return false;
}

void MainView::update() {
    const auto s = tasks.state();
    if (!s.busy && ticks++ % (1000 / kUpdateMs) == 0) refreshPorts(); // once a second, so plugging in just works

    enable(inputButton, !s.busy);
    enable(outputButton, !s.busy);
    enable(connectButton, !s.busy);
    enable(backUpButton, !s.busy && s.connected);
    enable(mapButton, !s.busy && s.connected && s.backedUp);
    enable(cancelButton, s.busy);
    library.update({s.connected, s.canAudition, s.slot, s.timesChosen, tasks.sound(), tasks.trial()});
    if (std::exchange(wasBusy, s.busy) && !s.busy && library.isVisible()) library.refresh(); // there may be a new backup
    progressBar.set(s.progress);
    if (const char* clock = tasks.clock().isOn() ? "Clock: on" : "Clock: off"; clockText != clock) clockButton.setText(clockText = clock);
    showSound(s);

    const auto lines = tasks.logSince(logSeen);
    for (const auto& line : lines) logText += line + "\n";
    if (!lines.empty()) logView.setText(logText);

    if (!s.busy && onIdle) std::exchange(onIdle, nullptr)();
}

// The panel, the name of the current sound and the last parameter that changed.
void MainView::showSound(const SynthTasks::State& state) {
    // The connection may come back between the two calls, so go by the state alone.
    auto now = state.connected ? tasks.sound() : std::nullopt;
    panel.show(state.busy ? std::nullopt : now); // nothing can be edited while a job runs
    std::string line = "Not connected";
    if (state.connected) line = now ? "Live: " + now->name() : "Reading the sound...";
    if (now && sound) {
        if (now->name() == sound->name()) {
            if (*now == *sound) return;
            for (const auto& p : p6::programParameters()) {
                if (p.offset < 0) continue;
                const auto at = static_cast<std::size_t>(p.offset);
                if (now->data[at] != sound->data[at])
                    line = "Live: " + now->name() + "    " + p.name + ": " + p6::valueText(p, now->data[at]);
            }
        }
    }
    sound = std::move(now);
    if (line == soundText) return;
    soundText = std::move(line);
    redraw();
}

void MainView::refreshPorts() {
    auto found = listPorts();
    if (found == ports && ticks > 1) return;
    ports = std::move(found);
    updateChoice(ports.inputs, input);
    updateChoice(ports.outputs, output);
    inputButton.setText(input.empty() ? "Choose a port" : input);
    outputButton.setText(output.empty() ? "Choose a port" : output);
}

void MainView::choosePort(visage::UiButton& button, const std::vector<std::string>& names, std::string& chosen) {
    visage::PopupMenu menu;
    for (std::size_t i = 0; i < names.size(); ++i)
        menu.addOption(static_cast<int>(i), names[i]).select(names[i] == chosen);
    if (names.empty()) menu.addOption(-1, "No MIDI ports found").enable(false);
    menu.onSelection() = [&button, &chosen, names](int id) {
        if (id < 0 || id >= static_cast<int>(names.size())) return;
        chosen = names[static_cast<std::size_t>(id)];
        button.setText(chosen);
    };
    menu.show(&button);
}

void MainView::draw(visage::Canvas& canvas) {
    canvas.setColor(0xff1b1e23);
    canvas.fill(0, 0, width(), height());
    canvas.setColor(0xffd8dce0);
    canvas.text("From synth", font, visage::Font::kLeft, kGap + 4, kGap, kLabelWidth, kRow);
    canvas.text("To synth", font, visage::Font::kLeft, kGap + 4, 2 * kGap + kRow, kLabelWidth, kRow);
    canvas.text(soundText, font, visage::Font::kLeft, kGap + 4, 3 * kGap + 2 * kRow, width() - 4 * kGap - kLabelWidth, kRow);
}

void MainView::resized() {
    const float w = width() - 2 * kGap;
    float y = kGap;
    for (auto* b : {&inputButton, &outputButton}) {
        b->setBounds(kGap + kLabelWidth, y, w - kLabelWidth, kRow);
        y += kRow + kGap;
    }
    viewButton.setBounds(width() - kGap - kLabelWidth, y, kLabelWidth, kRow - 4); // next to the current sound
    y += kRow;
    std::vector<visage::UiButton*> row = {&connectButton, &backUpButton, &mapButton, &cancelButton, &copyButton};
    if (inHost) row.push_back(&clockButton);
    const auto count = static_cast<float>(row.size());
    const float each = (w - (count - 1) * kGap) / count;
    float x = kGap;
    for (auto* b : row) {
        b->setBounds(x, y, each, kRow);
        x += each + kGap;
    }
    y += kRow + kGap;
    progressBar.setBounds(kGap, y, w, 8);
    y += 8 + kGap;
    const float rest = std::max(0.0f, height() - y - kGap), panelHeight = std::max(0.0f, rest - kGap) * 0.7f;
    panel.setBounds(kGap, y, w, panelHeight);
    library.setBounds(kGap, y, w, panelHeight);
    logView.setBounds(kGap, y + panelHeight + kGap, w, std::max(0.0f, rest - panelHeight - kGap));
}
