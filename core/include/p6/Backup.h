#pragma once
#include "p6/SynthLink.h"

namespace p6 {

struct BackupResult {
    Bytes syx;                // contents for a .syx file
    int saved = 0;
    std::vector<Slot> failed; // no usable reply after all attempts
    bool complete() const { return saved == kNumBanks * kProgramsPerBank; }
};

// Reads all 1000 programs. Never writes to the synth. Gives up after three
// failed programs in a row, since the connection is then most likely gone.
BackupResult backupPrograms(SynthLink& link, int attempts = 3, const Progress& progress = {});

} // namespace p6
