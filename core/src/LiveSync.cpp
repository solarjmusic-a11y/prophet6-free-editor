#include "p6/LiveSync.h"
#include "p6/Parameters.h"
#include <algorithm>

namespace p6 {

namespace {
constexpr int kFirstGlobalNrpn = 1024;

// The parameter, if we know where it is stored and the value is allowed.
const Parameter* accepts(ParameterChange c) {
    const auto* p = findParameter(c.nrpn);
    return p != nullptr && p->offset >= 0 && c.value >= p->min && c.value <= p->max ? p : nullptr;
}
std::uint8_t& byteOf(Program& program, const Parameter& p) {
    return program.data.at(static_cast<std::size_t>(p.offset));
}
} // namespace

void LiveSync::reset() { *this = LiveSync{}; }

void LiveSync::enqueue(int nrpn, Edit& e) {
    if (e.queued) return;
    e.queued = true;
    queue.push_back(nrpn);
}

bool LiveSync::edit(ParameterChange c) {
    const auto* p = accepts(c);
    if (!current || p == nullptr) return false;
    byteOf(*current, *p) = static_cast<std::uint8_t>(c.value);
    auto& e = edits[c.nrpn];
    e.value = c.value;
    e.retried = false;
    enqueue(c.nrpn, e);
    return true;
}

std::optional<ParameterChange> LiveSync::takeNext() {
    if (queue.empty()) return std::nullopt;
    const int nrpn = queue.front();
    queue.pop_front();
    auto& e = edits.at(nrpn);
    e.queued = false;
    e.sent.insert(e.value);
    readNeeded = true;
    return ParameterChange{nrpn, e.value};
}

void LiveSync::receive(ParameterChange c) {
    if (!current || c.nrpn >= kFirstGlobalNrpn) return;
    const auto* p = accepts(c);
    if (p == nullptr) { // e.g. a sequencer step or a letter of the name
        readNeeded = true;
        return;
    }
    if (const auto it = edits.find(c.nrpn); it != edits.end()) {
        if (it->second.sent.count(c.value)) return;
        queue.erase(std::remove(queue.begin(), queue.end(), c.nrpn), queue.end());
        edits.erase(it); // someone turned the knob on the synth: that wins
    }
    byteOf(*current, *p) = static_cast<std::uint8_t>(c.value);
}

void LiveSync::programChanged() {
    reset(); // so edits of the previous program cannot reach the new one
    readNeeded = true;
}

void LiveSync::stopWaitingForConfirmation() {
    for (auto it = edits.begin(); it != edits.end();) {
        if (!it->second.queued) {
            it = edits.erase(it);
            continue;
        }
        it->second.sent.clear();
        it->second.retried = false;
        ++it;
    }
}

std::vector<int> LiveSync::load(const Program& program) {
    current = program;
    readNeeded = false;
    std::vector<int> refused;
    for (auto it = edits.begin(); it != edits.end();) {
        auto& [nrpn, e] = *it;
        auto& byte = byteOf(*current, *findParameter(nrpn));
        if (!e.queued) {
            const bool confirmed = byte == e.value;
            if (confirmed || e.retried) {
                if (!confirmed) refused.push_back(nrpn);
                it = edits.erase(it);
                continue;
            }
            e.retried = true;
            enqueue(nrpn, e);
        }
        byte = static_cast<std::uint8_t>(e.value);
        ++it;
    }
    return refused;
}

} // namespace p6
