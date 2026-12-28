// Lists the programs in a Prophet-6 .syx file and reports anything damaged.
#include "p6/SysEx.h"
#include <cstdio>
#include <fstream>
#include <iterator>

int main(int argc, char** argv) {
    if (argc != 2) { std::fprintf(stderr, "usage: p6info file.syx\n"); return 2; }
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) { std::fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
    const p6::Bytes bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto split = p6::splitSysEx(bytes);

    int programs = 0, damaged = 0, other = 0, changed = 0;
    for (const auto& raw : split.messages) {
        const auto m = p6::parse(raw);
        if (m.type == p6::MessageType::ProgramDump) {
            ++programs;
            std::printf("%d %02d  %s\n", m.slot.bank, m.slot.program, m.program.name().c_str());
            if (p6::makeProgramDump(m.slot, m.program) != raw) ++changed;
        } else if (m.type == p6::MessageType::EditBufferDump) {
            ++programs;
            std::printf("edit   %s\n", m.program.name().c_str());
            if (p6::makeEditBufferDump(m.program) != raw) ++changed;
        } else if (m.type == p6::MessageType::Malformed) ++damaged;
        else ++other;
    }
    std::printf("\n%d programs, %d damaged, %d other messages, %zu stray bytes, %d not byte-identical when re-encoded\n",
                programs, damaged, other, split.strayBytes, changed);
    return damaged || changed || split.strayBytes ? 1 : 0;
}
