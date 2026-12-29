#pragma once
#include <vector>

namespace p6 {

struct Parameter {
    int nrpn;
    int min, max;
    int offset;        // position in Program::data, or -1 if unknown
    const char* id;    // stable: used for DAW automation, so never rename one
    const char* name;
};

const std::vector<Parameter>& programParameters(); // sorted by NRPN, without name and sequencer
const Parameter* findParameter(int nrpn);

// Names as the synth displays them, in the order of the stored value (OS 1.7.5).
const std::vector<const char*>& fx1Types(); // effect A, NRPN 119
const std::vector<const char*>& fx2Types(); // effect B, NRPN 127: the same, then the reverbs

constexpr int kNameNrpn = 236;
constexpr int kSeqVoices = 6, kSeqSteps = 64;
// voice 0-5, step 0-63
constexpr int seqNoteNrpn(int voice, int step) { return 256 + voice * 128 + step; }
constexpr int seqVelocityNrpn(int voice, int step) { return 320 + voice * 128 + step; }

} // namespace p6
