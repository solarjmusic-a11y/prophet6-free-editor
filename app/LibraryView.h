#pragma once
#include "p6/Library.h"
#include <filesystem>
#include <functional>
#include <visage/ui.h>
#include <visage/widgets.h>

// The programs found, in as many columns as fit. Click to select, double-click to choose.
class ProgramList : public visage::ScrollableFrame {
public:
    explicit ProgramList(const visage::Font& font) : font(font) {}

    std::function<void()> onSelect, onChoose;

    void show(std::vector<const p6::LibraryEntry*> newEntries); // they must stay alive
    const p6::LibraryEntry* selected() const { return selection; }

    void draw(visage::Canvas& canvas) override;
    void resized() override;
    void mouseDown(const visage::MouseEvent& e) override;

private:
    int columns() const;
    float columnWidth() const;
    void setHeight();

    const visage::Font font;
    std::vector<const p6::LibraryEntry*> entries;
    const p6::LibraryEntry* selection = nullptr;
};

// Lists the programs in one file at a time: a backup, or a .syx file dropped here.
class LibraryView : public visage::Frame {
public:
    LibraryView(const visage::Font& font, std::filesystem::path backupFolder);

    std::function<void(const p6::Program&, std::optional<p6::Slot>)> onAudition; // the slot if it comes from this synth
    std::function<void()> onPutBack;

    void refresh();                               // opens the newest backup, unless another file was dropped here
    void allow(bool audition, bool putBack);      // what can be done now
    bool open(const std::filesystem::path& file); // false: it holds no programs, and the old list stays

    ProgramList& programs() { return list; }
    visage::TextEditor& search() { return searchField; }
    const std::string& status() const { return statusText; }

    void draw(visage::Canvas& canvas) override;
    void resized() override;
    bool receivesDragDropFiles() override { return true; }
    std::string dragDropFileExtensionRegex() override { return ".*\\.[sS][yY][xX]"; }
    void dropFiles(const std::vector<std::string>& paths) override;

private:
    std::vector<std::filesystem::path> backups() const; // newest first
    void chooseFile();
    void filter();
    void audition();
    void enableButtons();

    const visage::Font font;
    const std::filesystem::path folder;
    std::filesystem::path current;
    bool dropped = false, canAudition = false, canPutBack = false;
    p6::Library library;
    std::string statusText;
    visage::UiButton fileButton, auditionButton, putBackButton;
    visage::TextEditor searchField;
    ProgramList list;
};
