#pragma once
#include "SynthTasks.h"
#include "p6/Library.h"
#include <chrono>
#include <filesystem>
#include <functional>
#include <visage/ui.h>
#include <visage/widgets.h>

// The programs found, in as many columns as fit. Choose one with a click or the arrow keys.
class ProgramList : public visage::ScrollableFrame {
public:
    explicit ProgramList(const visage::Font& font) : font(font) { setAcceptsKeystrokes(true); }

    std::function<void()> onChoose;

    void show(std::vector<const p6::LibraryEntry*> newEntries); // they must stay alive
    const p6::LibraryEntry* selected() const { return selection; }
    void select(const p6::LibraryEntry* entry, bool scroll = true); // without choosing it; null for none
    void markOriginal(const p6::LibraryEntry* entry);

    void draw(visage::Canvas& canvas) override;
    void resized() override;
    void mouseDown(const visage::MouseEvent& e) override;
    bool keyPress(const visage::KeyEvent& e) override;

private:
    void choose(std::size_t index);
    int columns() const;
    float columnWidth() const;
    void setHeight();

    const visage::Font font;
    std::vector<const p6::LibraryEntry*> entries;
    const p6::LibraryEntry* selection = nullptr;
    const p6::LibraryEntry* original = nullptr;
};

// Shows one of the two sounds of a trial: what it is, its name, and a button for it.
class SoundBox : public visage::Frame {
public:
    SoundBox(const visage::Font& font, unsigned int color, const std::string& action);
    void show(std::string newCaption, std::string newName, bool nowPlaying, bool withButton);
    const std::string& caption() const { return captionText; }
    const std::string& name() const { return nameText; }
    visage::UiButton& button() { return actionButton; }

    void draw(visage::Canvas& canvas) override;
    void resized() override;

private:
    const visage::Font font;
    const unsigned int color;
    std::string captionText, nameText;
    bool playing = false;
    visage::UiButton actionButton;
};

// Lists the programs in one file at a time: a backup, or a .syx file dropped here.
class LibraryView : public visage::Frame {
public:
    LibraryView(const visage::Font& font, std::filesystem::path backupFolder);

    // What the synth does at the moment.
    struct Synth {
        bool connected = false, ready = false; // ready: a program can be played now
        std::optional<p6::Slot> slot;          // on its display, if known
        int timesChosen = 0;                   // programs, on the synth
        std::optional<p6::Program> sound;      // the current one, once it has been read
        std::optional<SynthTasks::Trial> trial;
        bool operator==(const Synth& o) const {
            return connected == o.connected && ready == o.ready && slot == o.slot && timesChosen == o.timesChosen
                   && sound == o.sound && trial == o.trial;
        }
    };
    void update(const Synth& now);

    // These return false if that is not possible right now.
    std::function<bool(const p6::Program&, std::optional<p6::Slot>)> onPlay; // the slot if it comes from this synth
    std::function<bool(std::optional<p6::Slot>)> onBack;                     // the slot the original most likely has
    std::function<bool()> onKeep;

    void refresh();                               // opens the newest backup, unless another file was dropped here
    bool open(const std::filesystem::path& file); // false: it holds no programs, and the old list stays

    ProgramList& programs() { return list; }
    visage::TextEditor& search() { return searchField; }
    const std::string& status() const { return statusText; }
    SoundBox& original() { return originalBox; }
    SoundBox& trying() { return tryingBox; }

    void draw(visage::Canvas& canvas) override;
    void resized() override;
    bool receivesDragDropFiles() override { return true; }
    std::string dragDropFileExtensionRegex() override { return ".*\\.[sS][yY][xX]"; }
    void dropFiles(const std::vector<std::string>& paths) override;

private:
    std::vector<std::filesystem::path> backups() const; // newest first
    void chooseFile();
    void filter();
    void request(std::function<bool()> action);
    void carryOut();
    void describe();
    void mark(bool scroll);
    std::string title(const p6::Program& program, std::optional<p6::Slot> slot, bool edited) const;
    bool ofThisSynth() const { return current.parent_path() == folder; } // the numbers in other files mean nothing here
    const p6::LibraryEntry* entryAt(p6::Slot slot) const;
    const p6::LibraryEntry* entryOf(const SynthTasks::Sound& sound) const;

    const visage::Font font;
    const std::filesystem::path folder;
    std::filesystem::path current;
    bool dropped = false;
    Synth synth;
    std::function<bool()> wanted; // the last thing asked for, until the synth is ready for it
    std::chrono::steady_clock::time_point askedAt;
    std::optional<p6::Slot> originalSlot;
    p6::Library library;
    std::string statusText;
    visage::UiButton fileButton;
    SoundBox originalBox, tryingBox;
    visage::TextEditor searchField;
    ProgramList list;
};
