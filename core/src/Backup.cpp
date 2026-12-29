#include "p6/Backup.h"

namespace p6 {

BackupResult backupPrograms(SynthLink& link, int attempts, const Progress& progress) {
    constexpr int total = kNumBanks * kProgramsPerBank;
    BackupResult r;
    int failedInARow = 0;
    for (int i = 0; i < total && failedInARow < 3; ++i) {
        if (progress && !progress(i, total)) break;
        const Slot slot{i / kProgramsPerBank, i % kProgramsPerBank};
        std::optional<Program> program;
        for (int a = 0; a < attempts && !program; ++a) program = link.requestProgram(slot);
        if (!program) {
            r.failed.push_back(slot);
            ++failedInARow;
            continue;
        }
        failedInARow = 0;
        const auto dump = makeProgramDump(slot, *program);
        r.syx.insert(r.syx.end(), dump.begin(), dump.end());
        ++r.saved;
    }
    return r;
}

} // namespace p6
