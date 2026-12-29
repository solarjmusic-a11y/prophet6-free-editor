#include "p6/ByteMapper.h"

namespace p6 {
namespace {
std::optional<Program> readEditBuffer(SynthLink& link, int attempts) {
    for (int i = 0; i < attempts; ++i)
        if (auto p = link.requestEditBuffer()) return p;
    return std::nullopt;
}

MapEntry mapOne(SynthLink& link, const Parameter& param, int attempts) {
    MapEntry e;
    e.nrpn = param.nrpn;
    link.setParameter({param.nrpn, param.min});
    const auto low = readEditBuffer(link, attempts);
    if (!low) return e;
    link.setParameter({param.nrpn, param.max});
    const auto high = readEditBuffer(link, attempts);
    if (!high) return e;

    std::vector<std::size_t> changed;
    for (std::size_t i = 0; i < kProgramSize; ++i) {
        if (low->data[i] == high->data[i]) continue;
        changed.push_back(i);
        if (low->data[i] == param.min && high->data[i] == param.max) e.offsets.push_back(i);
    }
    if (changed.empty()) e.status = MapStatus::NoChange;
    else if (e.offsets.empty()) { e.status = MapStatus::Encoded; e.offsets = changed; }
    else e.status = e.offsets.size() == 1 ? MapStatus::Mapped : MapStatus::Ambiguous;
    return e;
}
} // namespace

MapReport mapParameters(SynthLink& link, const std::vector<Parameter>& parameters, int attempts,
                        const Progress& progress) {
    MapReport report;
    // Without a copy of the current sound we could not restore it, so change nothing.
    const auto original = readEditBuffer(link, attempts);
    if (!original) return report;

    for (const auto& p : parameters) {
        if (progress && !progress(static_cast<int>(report.entries.size()), static_cast<int>(parameters.size()))) break;
        report.entries.push_back(mapOne(link, p, attempts));
        if (report.entries.back().status == MapStatus::NoResponse) break; // connection lost
    }

    for (int i = 0; i < attempts && !report.restored; ++i) {
        link.sendEditBuffer(*original);
        const auto now = readEditBuffer(link, attempts);
        report.restored = now && *now == *original;
    }
    return report;
}

} // namespace p6
