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
// change it. This holds the rules only: the caller moves the messages, decides
// when to read the sound again, and provides any locking.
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

    // True if the sound should be read again: after edits, to confirm them, and
    // after anything we could not follow.
    bool needsRead() const { return readNeeded; }
    void requestRead() { readNeeded = true; }

    // The sound cannot be read for now. Edits already sent count as done, so that an
    // old one is never sent again over a knob turned on the synth in the meantime.
    void stopWaitingForConfirmation();

    // Takes a sound that was just read. An edit missing from it is sent once more.
    // Returns the parameters that failed twice, for which the synth's value is kept.
    std::vector<int> load(const Program& program);

private:
    struct Edit {
        int value = 0;
        bool queued = false, retried = false;
        std::set<int> sent; // the synth may echo these: they are not new changes
    };
    void enqueue(int nrpn, Edit& edit);

    std::optional<Program> current;
    std::map<int, Edit> edits; // not yet confirmed
    std::deque<int> queue;     // NRPNs waiting to be sent
    bool readNeeded = false;
};

} // namespace p6
