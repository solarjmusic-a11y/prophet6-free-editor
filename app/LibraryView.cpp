#include "LibraryView.h"
#include "Paths.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

namespace {
constexpr float kRow = 22, kColumn = 175, kLine = 30, kGap = 10, kScrollBar = 20;
constexpr std::uintmax_t kLargestFile = 32 * 1024 * 1024; // a full backup is 1.2 MB

void enable(visage::UiButton& button, bool on) {
    button.setActive(on);
    button.setAlphaTransparency(on ? 1.0f : 0.35f);
}
} // namespace

int ProgramList::columns() const { return std::max(1, static_cast<int>((width() - kScrollBar) / kColumn)); }
float ProgramList::columnWidth() const { return std::max(0.0f, width() - kScrollBar) / static_cast<float>(columns()); }

void ProgramList::setHeight() {
    const auto count = static_cast<int>(entries.size());
    setScrollableHeight(static_cast<float>((count + columns() - 1) / columns()) * kRow);
}

void ProgramList::show(std::vector<const p6::LibraryEntry*> newEntries) {
    entries = std::move(newEntries);
    if (std::find(entries.begin(), entries.end(), selection) == entries.end()) selection = nullptr;
    setHeight();
    setYPosition(0);
    if (onSelect) onSelect();
    redraw();
}

void ProgramList::resized() {
    const float position = yPosition();
    ScrollableFrame::resized(); // forgets the height, as nothing in here is a frame
    setHeight();
    setYPosition(std::clamp(position, 0.0f, std::max(0.0f, scrollableHeight() - height())));
}

void ProgramList::draw(visage::Canvas& canvas) {
    canvas.setColor(0xff22262c);
    canvas.roundedRectangle(0, 0, width(), height(), 6);
    const int across = columns();
    const auto first = static_cast<std::size_t>(yPosition() / kRow) * static_cast<std::size_t>(across);
    for (std::size_t i = first; i < entries.size(); ++i) {
        const auto row = static_cast<int>(i) / across, column = static_cast<int>(i) % across;
        const float x = static_cast<float>(column) * columnWidth(), y = static_cast<float>(row) * kRow - yPosition();
        if (y > height()) break;
        if (entries[i] == selection) {
            canvas.setColor(0xff4a3a2a);
            canvas.roundedRectangle(x + 2, y, columnWidth() - 4, kRow, 4);
        }
        canvas.setColor(0xff8a929b);
        canvas.text(entries[i]->slot ? p6::slotText(*entries[i]->slot) : "-", font, visage::Font::kLeft, x + 8, y, 30, kRow);
        canvas.setColor(0xffd8dce0);
        canvas.text(entries[i]->program.name(), font, visage::Font::kLeft, x + 42, y, std::max(0.0f, columnWidth() - 46), kRow);
    }
}

void ProgramList::mouseDown(const visage::MouseEvent& e) {
    if (!e.isLeftButton() || e.position.x < 0 || e.position.y < 0) return;
    const int column = static_cast<int>(e.position.x / std::max(1.0f, columnWidth()));
    const auto index = static_cast<std::size_t>((e.position.y + yPosition()) / kRow) * static_cast<std::size_t>(columns())
                       + static_cast<std::size_t>(column);
    if (column >= columns() || index >= entries.size()) return;
    const bool again = selection == entries[index];
    selection = entries[index];
    if (onSelect) onSelect();
    redraw();
    if (again && e.repeatClickCount() == 2 && onChoose) onChoose();
}

LibraryView::LibraryView(const visage::Font& f, std::filesystem::path backupFolder)
    : font(f), folder(std::move(backupFolder)), fileButton("", f), auditionButton("Try", f), putBackButton("Back to my sound", f), list(f) {
    for (auto* b : {&fileButton, &auditionButton, &putBackButton}) addChild(b);
    searchField.setFont(font);
    searchField.setDefaultText("Search by name or number");
    searchField.setMaxCharacters(40);
    searchField.onTextChange() += [this] { filter(); };
    searchField.onEscapeKey() += [this] { searchField.setText(""); filter(); };
    addChild(searchField);
    addChild(list);
    fileButton.onToggle() = [this](visage::Button*, bool) { chooseFile(); };
    auditionButton.onToggle() = [this](visage::Button*, bool) { audition(); };
    putBackButton.onToggle() = [this](visage::Button*, bool) { if (canPutBack && onPutBack) onPutBack(); };
    list.onSelect = [this] { enableButtons(); };
    list.onChoose = [this] { audition(); };
    refresh();
}

std::vector<std::filesystem::path> LibraryView::backups() const {
    std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> found;
    std::error_code error;
    for (std::filesystem::directory_iterator i(folder, error), end; !error && i != end; i.increment(error)) {
        std::error_code unreadable;
        const auto time = i->last_write_time(unreadable);
        if (!unreadable && i->path().extension() == ".syx") found.emplace_back(time, i->path());
    }
    std::sort(found.rbegin(), found.rend());
    std::vector<std::filesystem::path> files;
    for (auto& [time, file] : found) files.push_back(std::move(file));
    return files;
}

void LibraryView::refresh() {
    const auto files = backups();
    if (!dropped && !files.empty() && files.front() != current) open(files.front());
    if (!current.empty()) return;
    statusText = "No backup yet. Press Back up to list the programs on the synth, or drop a .syx file here.";
    fileButton.setText("Choose a file");
    enableButtons();
    redraw();
}

bool LibraryView::open(const std::filesystem::path& file) {
    std::error_code error;
    const auto size = std::filesystem::file_size(file, error);
    p6::Library found;
    if (!error && size <= kLargestFile) {
        std::ifstream in(file, std::ios::binary);
        found = p6::readLibrary({std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()});
    }
    if (found.entries.empty()) {
        statusText = "No Prophet-6 programs found in " + pathText(file.filename());
        redraw();
        return false;
    }
    list.show({}); // it points into the old library
    library = std::move(found);
    current = file;
    fileButton.setText(pathText(file.stem()));
    filter();
    return true;
}

void LibraryView::filter() {
    std::vector<const p6::LibraryEntry*> found;
    const auto text = searchField.text().toUtf8();
    for (const auto& entry : library.entries)
        if (p6::matches(entry, text)) found.push_back(&entry);
    statusText = std::to_string(found.size()) + " of " + std::to_string(library.entries.size()) + " programs";
    if (library.damaged > 0) statusText += ", " + std::to_string(library.damaged) + " damaged and left out";
    statusText += ". Double-click one to try it. Nothing is stored on the synth.";
    list.show(std::move(found));
    redraw();
}

void LibraryView::chooseFile() {
    const auto files = backups();
    visage::PopupMenu menu;
    for (std::size_t i = 0; i < files.size(); ++i)
        menu.addOption(static_cast<int>(i), pathText(files[i].stem())).select(files[i] == current);
    if (files.empty()) menu.addOption(-1, "No backups yet").enable(false);
    menu.onSelection() = [this, files](int id) {
        if (id < 0 || id >= static_cast<int>(files.size())) return;
        if (open(files[static_cast<std::size_t>(id)])) dropped = id != 0; // keep an older one that was asked for
    };
    menu.show(&fileButton);
}

void LibraryView::dropFiles(const std::vector<std::string>& paths) {
    if (!paths.empty() && open(pathFrom(paths.front()))) dropped = true;
}

void LibraryView::audition() {
    if (!canAudition || !list.selected() || !onAudition) return;
    const bool ofThisSynth = current.parent_path() == folder; // the numbers in other files mean nothing here
    onAudition(list.selected()->program, ofThisSynth ? list.selected()->slot : std::nullopt);
}

void LibraryView::allow(bool audition, bool putBack) {
    if (canAudition == audition && canPutBack == putBack) return;
    canAudition = audition;
    canPutBack = putBack;
    enableButtons();
}

void LibraryView::enableButtons() {
    enable(auditionButton, canAudition && list.selected());
    enable(putBackButton, canPutBack);
}

void LibraryView::draw(visage::Canvas& canvas) {
    canvas.setColor(0xff8a929b);
    canvas.text(statusText, font, visage::Font::kLeft, 4, height() - kLine, width() - 8, kLine);
}

void LibraryView::resized() {
    const float w = std::max(0.0f, width() - 3 * kGap);
    float x = 0;
    for (const auto& [f, share] : std::initializer_list<std::pair<visage::Frame*, float>>{
             {&fileButton, 0.4f}, {&searchField, 0.26f}, {&auditionButton, 0.13f}, {&putBackButton, 0.21f}}) {
        f->setBounds(x, 0, share * w, kLine);
        x += share * w + kGap;
    }
    list.setBounds(0, kLine + kGap, width(), std::max(0.0f, height() - 2 * kLine - kGap));
}
