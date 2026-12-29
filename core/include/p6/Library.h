#pragma once
#include "p6/SysEx.h"

namespace p6 {

struct LibraryEntry {
    std::optional<Slot> slot; // empty if the file does not say where the program belongs
    Program program;
};

struct Library {
    std::vector<LibraryEntry> entries; // in the order of the file
    int damaged = 0;                   // programs that could not be read
};

Library readLibrary(const Bytes& syx); // the contents of a .syx file

std::string slotText(Slot slot); // "000" to "999", as on the synth's display

// Each word of the search must be in the name or the program number. Case does not matter.
bool matches(const LibraryEntry& entry, const std::string& search);

// The entry this sound most likely came from, even if it has been edited since: the one with the
// same name and the fewest differences. Null if there is none, or if several are equally close.
const LibraryEntry* findOrigin(const Library& library, const Program& sound);

} // namespace p6
