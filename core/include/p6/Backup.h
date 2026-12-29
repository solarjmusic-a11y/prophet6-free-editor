#pragma once
#include "p6/SynthLink.h"

namespace p6 {

struct BackupResult {
    Bytes syx;                // contents for a .syx file
    int saved = 0;
    std::vector<Slot> failed; // no usable reply after all attempts
    bool started = false;     // false: the current sound could not be read, so nothing was done
    bool restored = false;    // the current sound is back
    bool complete() const { return saved == kNumBanks * kProgramsPerBank; }
};

// Reads all 1000 programs and changes none of them. Asking for a program also
// makes it the current sound, so that is read first and put back at the end.
// Gives up after three failed programs in a row, since the connection is then
// most likely gone.
BackupResult backupPrograms(SynthLink& link, int attempts = 3, const Progress& progress = {});

} // namespace p6
