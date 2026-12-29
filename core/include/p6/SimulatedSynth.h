#pragma once
#include "p6/Nrpn.h"
#include "p6/SysEx.h"
#include <map>

namespace p6 {

using ByteMap = std::map<int, std::size_t>; // NRPN -> offset in Program::data

// Stands in for the hardware in tests. It implements the documented protocol;
// anything marked ASSUMED has not been checked against a real Prophet-6.
class SimulatedSynth {
public:
    explicit SimulatedSynth(ByteMap layout);

    std::vector<Bytes> receiveSysEx(const Bytes& message); // returns the replies
    void receive(ControlChange cc);
    void programChange(int program); // 0-99 in the bank last selected
    std::array<ControlChange, 4> turnKnob(ParameterChange change); // returns what the synth transmits

    int channel = 0; // 0-15, or 127 for all
    Program editBuffer;
    Slot selected; // as on the display; a program request does not change it
    int soundsReceived = 0; // edit buffer dumps
    Bytes globals; // parameter changes are ignored unless Param Rcv is NR, as it is at the start
    Program& stored(Slot slot);

    bool followsProgramChanges = true;
    bool sendsDumps = true; // false: as with MIDI SysEx not set to USB, only the inquiry is answered

    // Fault injection
    int dropReplies = 0;     // ignore this many replies
    int truncateReplies = 0; // cut this many replies short

private:
    void apply(ParameterChange change);
    ByteMap layout;
    int bank = 0;
    NrpnDecoder decoder;
    std::vector<Program> memory;
};

} // namespace p6
