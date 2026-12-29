#pragma once
#include "p6/Nrpn.h"
#include "p6/Program.h"
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace p6 {

// Keeps our copy of the current sound equal to the synth's while both sides
// change it, without asking the synth for anything while it is being played. This
// holds the rules only: the caller moves the messages, keeps the time, and
// provides any locking.
class LiveSync {
public:
    void reset(); // forgets everything, e.g. when the connection is lost

    // The sound, once it has been read. Includes edits that are still to be sent.
    const std::optional<Program>& sound() const { return current; }

    // A change made on screen. False if there is no sound yet or the value is not allowed.
    bool edit(ParameterChange change);

    // The next edit to send. Several edits of one parameter become one message with the last value.
    std::optional<ParameterChange> takeNext();
    bool hasNext() const { return !queue.empty(); }

    // What the synth told us.
    void receive(ParameterChange change);
    void programChanged(); // no sound, and so no edits, until the new one has been read

    // True if there is no sound yet: at the start, and after a program change.
    bool needsRead() const { return readNeeded; }
    void requestRead() { readNeeded = true; }
    void load(const Program& program); // a sound that was just read

    // Call when both sides have been quiet for a moment and nothing is left to send.
    // The first time, the last value of each edit is queued once more, since a lost
    // half of a message can leave a parameter at 0. After that the edits are done.
    void settle();
    bool settled() const { return edits.empty(); }

private:
    struct Edit {
        int value = 0;
        bool queued = false, repeated = false;
        std::set<int> sent; // the synth may echo these: they are not new changes
    };
    void enqueue(int nrpn, Edit& edit);

    std::optional<Program> current;
    std::map<int, Edit> edits; // made a moment ago
    std::deque<int> queue;     // NRPNs waiting to be sent
    bool readNeeded = false;
};

} // namespace p6
