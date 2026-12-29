#include "LibraryView.h"
#include "Paths.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

namespace {
constexpr float kRow = 22, kColumn = 175, kLine = 30, kGap = 10, kScrollBar = 20, kBox = 46;
constexpr std::uintmax_t kLargestFile = 32 * 1024 * 1024; // a full backup is 1.2 MB

constexpr unsigned int kOriginalColor = 0xff5bb5a2, kTryingColor = 0xffff9a3c;
constexpr auto kPatience = std::chrono::seconds(3); // how long a click waits for the synth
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
    redraw();
}

void ProgramList::select(const p6::LibraryEntry* entry, bool scroll) {
    const auto found = std::find(entries.begin(), entries.end(), entry);
    selection = found == entries.end() ? nullptr : entry;
    redraw();
    if (!selection || !scroll) return;
    const float top = static_cast<float>((found - entries.begin()) / columns()) * kRow;
    if (top < yPosition()) setYPosition(top);
    else if (top + kRow > yPosition() + height()) setYPosition(top + kRow - height());
}

void ProgramList::markOriginal(const p6::LibraryEntry* entry) {
    if (original == entry) return;
    original = entry;
    redraw();
}

void ProgramList::choose(std::size_t index) {
    select(entries[index]);
    if (onChoose) onChoose();
}

bool ProgramList::keyPress(const visage::KeyEvent& e) {
    if (e.modifierMask() != 0) return false;
    int step = 0;
    switch (e.keyCode()) {
        case visage::KeyCode::Left: step = -1; break;
        case visage::KeyCode::Right: step = 1; break;
        case visage::KeyCode::Up: step = -columns(); break;
        case visage::KeyCode::Down: step = columns(); break;
        default: return false; // the host may want it
    }
    const auto at = std::find(entries.begin(), entries.end(), selection);
    const auto next = at == entries.end() ? 0 : (at - entries.begin()) + step;
    if (next >= 0 && next < static_cast<std::ptrdiff_t>(entries.size())) choose(static_cast<std::size_t>(next));
    return true;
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
        const bool mine = entries[i] == original;
        if (mine || (original && entries[i] == selection)) {
            canvas.setColor(mine ? kOriginalColor : kTryingColor);
            canvas.roundedRectangleBorder(x + 2, y, columnWidth() - 4, kRow, 4, 1.5f);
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
    choose(index);
}

SoundBox::SoundBox(const visage::Font& f, unsigned int c, const std::string& action) : font(f), color(c), actionButton(action, f) {
    addChild(actionButton, false);
}

void SoundBox::show(std::string newCaption, std::string newName, bool nowPlaying, bool withButton) {
    captionText = std::move(newCaption);
    nameText = std::move(newName);
    playing = nowPlaying;
    actionButton.setVisible(withButton);
    redraw();
}

void SoundBox::draw(visage::Canvas& canvas) {
    canvas.setColor(0xff22262c);
    canvas.roundedRectangle(0, 0, width(), height(), 6);
    if (playing) {
        canvas.setColor(color);
        canvas.roundedRectangleBorder(0, 0, width(), height(), 6, 2);
    }
    const float w = std::max(0.0f, (actionButton.isVisible() ? actionButton.x() : width()) - 18);
    canvas.setColor(captionText.empty() ? 0xff8a929b : color);
    canvas.text(captionText, font.withSize(11), visage::Font::kLeft, 10, 5, w, 15);
    canvas.setColor(captionText.empty() ? 0xff8a929b : 0xffd8dce0);
    canvas.text(nameText, font, visage::Font::kLeft, 10, captionText.empty() ? 0 : 20, w, captionText.empty() ? height() : 20);
}

void SoundBox::resized() {
    const float w = std::min(130.0f, 0.4f * width());
    actionButton.setBounds(width() - w - 8, 8, w, std::max(0.0f, height() - 16));
}

LibraryView::LibraryView(const visage::Font& f, std::filesystem::path backupFolder)
    : font(f), folder(std::move(backupFolder)), fileButton("", f), originalBox(f, kOriginalColor, "Back to my sound"),
      tryingBox(f, kTryingColor, "Keep this one"), list(f) {
    addChild(fileButton);
    addChild(originalBox);
    addChild(tryingBox);
    searchField.setFont(font);
    searchField.setDefaultText("Search by name or number");
    searchField.setMaxCharacters(40);
    searchField.onTextChange() += [this] { filter(); };
    searchField.onEscapeKey() += [this] { searchField.setText(""); filter(); };
    addChild(searchField);
    addChild(list);
    fileButton.onToggle() = [this](visage::Button*, bool) { chooseFile(); };
    originalBox.button().onToggle() = [this](visage::Button*, bool) { request([this] { return onBack && onBack(originalSlot); }); };
    tryingBox.button().onToggle() = [this](visage::Button*, bool) { request([this] { return onKeep && onKeep(); }); };
    list.onChoose = [this] {
        const auto slot = ofThisSynth() ? list.selected()->slot : std::nullopt;
        request([this, slot, program = list.selected()->program] { return onPlay && onPlay(program, slot); });
    };
    describe();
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
    list.markOriginal(nullptr);
    wanted = nullptr;
    library = std::move(found);
    current = file;
    fileButton.setText(pathText(file.stem()));
    filter();
    describe();
    mark(true);
    return true;
}

void LibraryView::filter() {
    std::vector<const p6::LibraryEntry*> found;
    const auto text = searchField.text().toUtf8();
    for (const auto& entry : library.entries)
        if (p6::matches(entry, text)) found.push_back(&entry);
    statusText = std::to_string(found.size()) + " of " + std::to_string(library.entries.size()) + " programs";
    if (library.damaged > 0) statusText += ", " + std::to_string(library.damaged) + " damaged and left out";
    list.show(std::move(found));
    mark(false);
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

const p6::LibraryEntry* LibraryView::entryAt(p6::Slot slot) const {
    if (!ofThisSynth()) return nullptr;
    const auto found = std::find_if(library.entries.begin(), library.entries.end(), [slot](const auto& e) { return e.slot == slot; });
    return found == library.entries.end() ? nullptr : &*found;
}

const p6::LibraryEntry* LibraryView::entryOf(const SynthTasks::Sound& sound) const {
    if (sound.slot)
        if (const auto* entry = entryAt(*sound.slot)) return entry;
    const auto found = std::find_if(library.entries.begin(), library.entries.end(), [&](const auto& e) { return e.program == sound.program; });
    return found == library.entries.end() ? nullptr : &*found;
}

// Does it now, or as soon as the synth is ready. Of several clicks meanwhile, only the last one counts.
void LibraryView::request(std::function<bool()> action) {
    if (!synth.connected) return;
    wanted = std::move(action);
    askedAt = std::chrono::steady_clock::now();
    carryOut();
}

void LibraryView::carryOut() {
    if (!wanted || !synth.ready) return;
    if (!wanted()) return; // tried again with the next update
    wanted = nullptr;
    synth.ready = false; // until the next update
}

void LibraryView::update(const Synth& now) {
    bool changed = !(now == synth);
    const bool asks = now.trial && now.trial->asking && !(synth.trial && synth.trial->asking);
    if (asks || now.timesChosen != synth.timesChosen) wanted = nullptr; // clicked before the user could know
    if (changed) {
        synth = now;
        describe();
    }
    if (wanted && (!now.connected || std::chrono::steady_clock::now() - askedAt > kPatience)) {
        wanted = nullptr;
        changed = true;
    }
    carryOut();
    if (changed) mark(true);
}

// Highlights what the synth plays, unless something else is about to.
void LibraryView::mark(bool scroll) {
    if (!synth.connected || !synth.ready || wanted) return;
    const auto* playing = synth.trial ? entryOf(synth.trial->trying) : originalSlot ? entryAt(*originalSlot) : nullptr;
    if (playing != list.selected()) list.select(playing, scroll);
}

std::string LibraryView::title(const p6::Program& program, std::optional<p6::Slot> slot, bool edited) const {
    return (slot ? p6::slotText(*slot) + " " : "") + program.name() + (edited ? " (edited)" : "");
}

// Which sound is the user's own, and which one is only being tried.
void LibraryView::describe() {
    originalSlot.reset();
    const auto& trial = synth.trial;
    const auto* mine = trial ? &trial->original.program : synth.sound ? &*synth.sound : nullptr;
    const p6::LibraryEntry* stored = nullptr;
    if (mine) {
        originalSlot = trial ? trial->original.slot : synth.slot;
        if (!originalSlot && ofThisSynth())
            if (const auto* origin = p6::findOrigin(library, *mine)) originalSlot = origin->slot;
        if (originalSlot) stored = entryAt(*originalSlot);
    }
    list.markOriginal(trial ? stored : nullptr);
    const bool shown = synth.connected && mine;
    originalBox.show("MY SOUND", shown ? title(*mine, originalSlot, stored && stored->program != *mine)
                                       : synth.connected ? "Reading..." : "Not connected", shown && !trial, shown && trial);
    if (shown && trial)
        tryingBox.show(trial->asking ? "KEEP IT, OR CLICK AGAIN" : "TRYING",
                       title(trial->trying.program, trial->trying.slot, trial->edited || trial->asking), true, true);
    else
        tryingBox.show("", synth.connected ? "Click a program to try it. Nothing is stored." : "Connect to try programs.", false, false);
}

void LibraryView::draw(visage::Canvas& canvas) {
    canvas.setColor(0xff8a929b);
    canvas.text(statusText, font, visage::Font::kLeft, 4, height() - kLine, width() - 8, kLine);
}

void LibraryView::resized() {
    const float w = std::max(0.0f, width() - kGap);
    fileButton.setBounds(0, 0, 0.45f * w, kLine);
    searchField.setBounds(0.45f * w + kGap, 0, 0.55f * w, kLine);
    originalBox.setBounds(0, kLine + kGap, 0.5f * w, kBox);
    tryingBox.setBounds(0.5f * w + kGap, kLine + kGap, 0.5f * w, kBox);
    const float top = kLine + kBox + 2 * kGap;
    list.setBounds(0, top, width(), std::max(0.0f, height() - top - kLine));
}
