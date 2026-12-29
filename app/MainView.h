#pragma once
#include "LibraryView.h"
#include "SoundPanel.h"
#include "SynthTasks.h"
#include <visage/ui.h>
#include <visage/widgets.h>

class ProgressBar : public visage::Frame {
public:
    void draw(visage::Canvas& canvas) override;
    void set(double newValue);
private:
    double value = 0;
};

void sayFirstSteps(SynthTasks& tasks); // once, before the first window opens

// The contents of the window. It checks the tasks about 30 times a second instead of
// being called from the worker thread.
class MainView : public visage::Frame {
public:
    explicit MainView(SynthTasks& tasks, bool inHost = false); // only a host has a tempo to send

    // Returns true if the window may close now. Otherwise the job in progress is
    // cancelled and whenIdle runs once the original sound is back.
    bool requestClose(std::function<void()> whenIdle);

    void draw(visage::Canvas& canvas) override;
    void resized() override;

private:
    void update();
    void refreshPorts();
    void showSound(const SynthTasks::State& state);
    void choosePort(visage::UiButton& button, const std::vector<std::string>& ports, std::string& chosen);

    SynthTasks& tasks;
    const bool inHost;
    visage::Font font;
    visage::UiButton inputButton, outputButton, connectButton, backUpButton, mapButton, cancelButton, copyButton, clockButton, viewButton;
    ProgressBar progressBar;
    SoundPanel panel;
    LibraryView library; // in the place of the panel, when asked for
    visage::TextEditor logView;
    std::string logText, soundText, clockText;
    std::size_t logSeen = 0;
    std::optional<p6::Program> sound;
    PortNames ports;
    std::string input, output;
    int ticks = 0;
    bool wasBusy = false;
    std::function<void()> onIdle;
    visage::EventTimer timer;
};
