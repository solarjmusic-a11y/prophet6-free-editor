#include "p6/Backup.h"
#include "p6/ByteMapper.h"
#include "p6/Library.h"
#include "p6/LiveSync.h"
#include "p6/SimulatedSynth.h"
#include "p6/Values.h"
#include <algorithm>
#include <cstdio>
#include <functional>
#include <random>
#include <set>
#include <string>

using namespace p6;

static int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; std::printf("  FAILED %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)

static Program randomProgram(unsigned seed) {
    std::mt19937 rng(seed);
    Program p;
    for (auto& b : p.data) b = static_cast<std::uint8_t>(rng() & 0xFF);
    return p;
}

// An invented layout, shuffled so the mapper cannot succeed by luck.
static ByteMap inventedLayout() {
    std::vector<std::size_t> offsets;
    for (std::size_t i = 0; i < kNameOffset; ++i) offsets.push_back(i);
    std::shuffle(offsets.begin(), offsets.end(), std::mt19937(6));
    ByteMap map;
    std::size_t next = 0;
    for (const auto& p : programParameters()) map[p.nrpn] = offsets[next++];
    return map;
}

struct SimLink : SynthLink {
    explicit SimLink(SimulatedSynth& s) : synth(s) {}
    void setParameter(ParameterChange c) override {
        ++writes;
        for (const auto cc : encodeNrpn(c)) synth.receive(cc);
    }
    std::optional<Program> requestEditBuffer() override {
        for (const auto& r : synth.receiveSysEx(makeEditBufferRequest())) {
            const auto m = parse(r);
            if (m.type == MessageType::EditBufferDump) return m.program;
        }
        return std::nullopt;
    }
    std::optional<Program> requestProgram(Slot slot) override {
        for (const auto& r : synth.receiveSysEx(makeProgramRequest(slot))) {
            const auto m = parse(r);
            if (m.type == MessageType::ProgramDump && m.slot == slot) return m.program;
        }
        return std::nullopt;
    }
    void sendEditBuffer(const Program& p) override { ++writes; synth.receiveSysEx(makeEditBufferDump(p)); }
    SimulatedSynth& synth;
    int writes = 0;
};

static void packing() {
    const Bytes in{0x80, 0x01, 0xFF, 0x00, 0x7F, 0x80, 0x81};
    CHECK((pack(in.data(), in.size()) == Bytes{0x65, 0x00, 0x01, 0x7F, 0x00, 0x7F, 0x00, 0x01}));
    for (std::size_t n = 0; n <= 30; ++n) {
        const auto p = randomProgram(static_cast<unsigned>(n));
        const auto packed = pack(p.data.data(), n);
        const auto back = unpack(packed.data(), packed.size());
        CHECK(back && *back == Bytes(p.data.begin(), p.data.begin() + static_cast<std::ptrdiff_t>(n)));
    }
    const auto p = randomProgram(1);
    CHECK(pack(p.data.data(), kProgramSize).size() == kPackedProgramSize);
    const Bytes highBit{0x00, 0x80}, loneHeader{0x00};
    CHECK(!unpack(highBit.data(), 2));
    CHECK(!unpack(loneHeader.data(), 1));
}

static void messages() {
    CHECK((makeProgramRequest({3, 42}) == Bytes{0xF0, 0x01, 0x2D, 0x05, 3, 42, 0xF7}));
    CHECK((makeEditBufferRequest() == Bytes{0xF0, 0x01, 0x2D, 0x06, 0xF7}));
    CHECK((makeGlobalsRequest() == Bytes{0xF0, 0x01, 0x2D, 0x0E, 0xF7}));
    CHECK(makeProgramRequest({10, 0}).empty());
    CHECK(makeProgramDump({0, 100}, {}).empty());

    const auto p = randomProgram(2);
    auto m = parse(makeProgramDump({9, 99}, p));
    CHECK(m.type == MessageType::ProgramDump && m.slot == (Slot{9, 99}) && m.program == p);
    m = parse(makeEditBufferDump(p));
    CHECK(m.type == MessageType::EditBufferDump && m.program == p);

    // Replies captured from a Prophet-6 Module.
    m = parse({0xF0, 0x7E, 0x0E, 0x06, 0x02, 0x01, 0x2D, 0x01, 0x00, 0x00, 0x01, 0x07, 0x05, 0xF7});
    CHECK(m.type == MessageType::InquiryReply && m.channel == 14);
    CHECK(m.versionMajor == 1 && m.versionMinor == 7 && m.versionPatch == 5);
    m = parse({0xF0, 0x01, 0x2D, 0x0F, 0x0C, 0x32, 0x0F, 0x04, 0x01, 0x02, 0x01, 0x01, 0x01, 0x02, 0x01, 0x00, 0x01,
               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x2F, 0x00, 0x00, 0x00, 0xF7});
    CHECK(m.type == MessageType::GlobalsDump && m.globals.size() == 25);
    CHECK(m.globals.at(kGlobalMidiChannel) == 15 && m.globals.at(kGlobalParamReceive) == kParamReceiveCc);

    // The form described in the 2015 manual.
    Bytes documented{0xF0, 0x01, 0x2D, 0x0F};
    for (int i = 0; i < 25; ++i) { documented.push_back(0x02); documented.push_back(0x03); }
    documented.push_back(0xF7);
    CHECK(parse(documented).globals == Bytes(25, 0x32));
}

static void damagedMessages() {
    const auto good = makeProgramDump({1, 2}, randomProgram(3));
    // Any shortened dump must be rejected, wherever the bytes went missing.
    for (std::size_t cut = 1; cut < good.size() - 6; ++cut) {
        auto bad = good;
        bad.erase(bad.end() - 1 - static_cast<std::ptrdiff_t>(cut), bad.end() - 1);
        CHECK(parse(bad).type == MessageType::Malformed);
    }
    auto bad = good; bad[500] = 0x90;
    CHECK(parse(bad).type == MessageType::Malformed);
    bad = good; bad[4] = 10; // bank out of range
    CHECK(parse(bad).type == MessageType::Malformed);
    bad = good; bad[2] = 0x2E; // another synth
    CHECK(parse(bad).type == MessageType::Unknown);
    CHECK(parse({}).type == MessageType::Unknown);
    CHECK(parse({0xF0, 0xF7}).type == MessageType::Unknown);

    std::mt19937 rng(9); // random input must never crash the parser
    for (int i = 0; i < 20000; ++i) {
        Bytes junk{0xF0, 0x01, 0x2D};
        const auto n = rng() % 12;
        for (unsigned k = 0; k < n; ++k) junk.push_back(static_cast<std::uint8_t>(rng() & 0xFF));
        junk.push_back(0xF7);
        parse(junk);
    }
}

static void splitting() {
    const auto a = makeEditBufferRequest(), b = makeGlobalsRequest();
    Bytes s{0x00, 0x11};
    s.insert(s.end(), a.begin(), a.end());
    s.insert(s.end(), {0xF0, 0x01, 0x2D}); // interrupted message
    s.insert(s.end(), b.begin(), b.end());
    const auto r = splitSysEx(s);
    CHECK(r.messages.size() == 2 && r.messages[0] == a && r.messages[1] == b);
    CHECK(r.strayBytes == 5);
}

static void nrpn() {
    NrpnDecoder d;
    for (const ParameterChange c : {ParameterChange{0, 0}, {45, 164}, {129, 255}, {1023, 127}, {167, 250}}) {
        std::optional<ParameterChange> got;
        for (const auto cc : encodeNrpn(c)) got = d.process(cc);
        CHECK(got && got->nrpn == c.nrpn && got->value == c.value);
    }
    d.reset();
    CHECK(!d.process({6, 1}));
    CHECK(!d.process({38, 1})); // no parameter selected
    d.process({99, 0}); d.process({98, 5}); d.process({101, 127}); d.process({6, 0});
    CHECK(!d.process({38, 9})); // cancelled by the RPN
}

static void names() {
    Program p = randomProgram(4);
    const Program before = p;
    p.setName("Brassed Off");
    CHECK(p.name() == "Brassed Off");
    p.setName("A name that is far too long");
    CHECK(p.name() == "A name that is far t");
    for (std::size_t i = 0; i < kProgramSize; ++i)
        if (i < kNameOffset || i >= kNameOffset + kNameLength) CHECK(p.data[i] == before.data[i]);
}

static void parameterTable() {
    std::set<std::string> ids;
    std::set<int> offsets;
    int last = -1;
    for (const auto& p : programParameters()) {
        CHECK(p.nrpn > last && p.min < p.max && p.max <= 255);
        CHECK(ids.insert(p.id).second);
        if (p.offset >= 0) CHECK(offsets.insert(p.offset).second && p.offset < static_cast<int>(kNameOffset));
        else CHECK(p.nrpn == 169); // sequencer length, the only one not found yet
        CHECK(findParameter(p.nrpn) == &p);
        last = p.nrpn;
    }
    CHECK(findParameter(12) == nullptr);
    CHECK(static_cast<int>(fx1Types().size()) == findParameter(119)->max + 1);
    CHECK(static_cast<int>(fx2Types().size()) == findParameter(127)->max + 1);
    CHECK(seqNoteNrpn(0, 0) == 256 && seqVelocityNrpn(0, 0) == 320);
    CHECK(seqNoteNrpn(5, 63) == 959 && seqVelocityNrpn(5, 63) == 1023);
}

static void simulator() {
    SimulatedSynth s(inventedLayout());
    const auto inquiry = s.receiveSysEx(makeDeviceInquiry());
    CHECK(inquiry.size() == 1);
    const auto m = parse(inquiry.at(0));
    CHECK(m.type == MessageType::InquiryReply && m.versionMajor == 1 && m.versionMinor == 6 && m.versionPatch == 7);

    const auto p = randomProgram(5);
    s.receiveSysEx(makeProgramDump({4, 99}, p));
    CHECK(s.stored({4, 99}) == p);
    s.receiveSysEx(makeProgramDump({5, 0}, p));
    CHECK(s.stored({5, 0}) != p);

    const auto sent = s.turnKnob({45, 100});
    CHECK(s.editBuffer.data[inventedLayout().at(45)] == 100 && sent[3].value == 100);
}

static void mapperFindsLayout() {
    const auto layout = inventedLayout();
    SimulatedSynth s(layout);
    s.editBuffer = randomProgram(7);
    const auto before = s.editBuffer;
    s.dropReplies = 2; // recovers from lost replies
    SimLink link(s);
    const auto r = mapParameters(link, programParameters());
    CHECK(r.entries.size() == programParameters().size());
    for (const auto& e : r.entries)
        CHECK(e.status == MapStatus::Mapped && e.offsets.at(0) == layout.at(e.nrpn));
    CHECK(r.restored && s.editBuffer == before);
}

static void mapperReportsProblems() {
    { // synth silent: nothing may be changed
        SimulatedSynth s(inventedLayout());
        s.dropReplies = 1000;
        SimLink link(s);
        const auto r = mapParameters(link, programParameters());
        CHECK(r.entries.empty() && !r.restored && link.writes == 0);
    }
    { // damaged replies count as no reply
        SimulatedSynth s(inventedLayout());
        s.truncateReplies = 1000;
        SimLink link(s);
        CHECK(mapParameters(link, programParameters()).entries.empty() && link.writes == 0);
    }
    { // synth ignores parameter changes
        SimulatedSynth s(inventedLayout());
        s.globals[kGlobalParamReceive] = kParamReceiveCc;
        SimLink link(s);
        const auto r = mapParameters(link, programParameters());
        CHECK(r.restored);
        for (const auto& e : r.entries) CHECK(e.status == MapStatus::NoChange);
    }
}

static void mapperCancel() {
    SimulatedSynth s(inventedLayout());
    s.editBuffer = randomProgram(8);
    const auto before = s.editBuffer;
    SimLink link(s);
    const auto r = mapParameters(link, programParameters(), 3, [](int done, int) { return done < 5; });
    CHECK(r.entries.size() == 5 && r.restored && s.editBuffer == before);
}

static void backup() {
    SimulatedSynth s(inventedLayout());
    s.stored({9, 99}) = randomProgram(10);
    s.dropReplies = 2;
    s.editBuffer = randomProgram(11); // an edited sound that is stored nowhere
    const auto current = s.editBuffer;
    SimLink link(s);
    const auto r = backupPrograms(link);
    CHECK(r.complete() && r.saved == 1000);
    CHECK(r.restored && s.editBuffer == current && link.writes == 1);
    const auto split = splitSysEx(r.syx);
    CHECK(split.messages.size() == 1000 && split.strayBytes == 0);
    CHECK(parse(split.messages.back()).program == s.stored({9, 99}));

    s.dropReplies = 100000;
    const auto silent = backupPrograms(link);
    CHECK(!silent.complete() && !silent.started && link.writes == 1); // touches nothing without the current sound

    s.dropReplies = 0;
    int gone = 0;
    const auto lost = backupPrograms(link, 3, [&](int done, int) { if (done == 5) { s.dropReplies = 100000; gone = done; } return true; });
    CHECK(gone == 5 && lost.saved == 5 && lost.failed.size() == 3 && !lost.restored); // gives up early

    s.dropReplies = 0;
    s.editBuffer = current; // one program lost for good: reported, never hidden
    const auto partial = backupPrograms(link, 3, [&](int done, int) { if (done == 1) s.dropReplies = 3; return true; });
    CHECK(!partial.complete() && partial.saved == 999 && partial.failed.size() == 1);

    s.dropReplies = 0;
    const auto cancelled = backupPrograms(link, 3, [](int done, int) { return done < 10; });
    CHECK(!cancelled.complete() && cancelled.saved == 10 && cancelled.restored && s.editBuffer == current);
}

static int stored(const Program& p, int nrpn) {
    return p.data.at(static_cast<std::size_t>(findParameter(nrpn)->offset));
}

static void liveEdits() {
    LiveSync s;
    CHECK(!s.edit({45, 1}) && !s.sound() && !s.takeNext()); // nothing to edit yet
    s.load(Program{});
    CHECK(!s.edit({45, 165}) && !s.edit({45, -1}) && !s.edit({9999, 1}));
    CHECK(!s.edit({169, 5})); // we do not know where it is stored
    for (int v = 0; v <= 100; ++v) s.edit({45, v});
    s.edit({46, 7});
    CHECK(stored(*s.sound(), 45) == 100);
    const auto a = s.takeNext(), b = s.takeNext();
    CHECK(a && a->nrpn == 45 && a->value == 100); // one message with the last value
    CHECK(b && b->nrpn == 46 && b->value == 7);
    CHECK(!s.takeNext() && !s.needsRead()); // an edit never makes us ask the synth
    s.reset();
    CHECK(!s.sound() && !s.needsRead());
}

static void liveSynthChanges() {
    LiveSync s;
    s.receive({45, 5});
    CHECK(!s.sound());
    s.load(Program{});
    s.receive({45, 50});
    CHECK(stored(*s.sound(), 45) == 50 && !s.hasNext() && !s.needsRead()); // never sent back

    s.edit({45, 60}); s.takeNext(); s.edit({45, 70});
    s.receive({45, 60}); // an echo must not pull the control back
    CHECK(stored(*s.sound(), 45) == 70 && s.hasNext());
    s.receive({45, 20}); // but a knob turned on the synth wins
    CHECK(stored(*s.sound(), 45) == 20 && !s.hasNext());

    s.edit({46, 9});
    s.programChanged();
    CHECK(!s.hasNext() && s.needsRead());
    CHECK(!s.sound() && !s.edit({45, 1})); // the old sound can no longer be edited
    s.receive({45, 30});
    CHECK(!s.sound() && !s.hasNext() && s.needsRead());
    s.load(Program{});
    CHECK(!s.needsRead() && stored(*s.sound(), 45) == 0);
    s.receive({1030, 3}); // a global
    CHECK(!s.needsRead());
    s.receive({seqNoteNrpn(0, 0), 60});
    CHECK(!s.needsRead());
}

static void liveSettling() {
    LiveSync s;
    s.load(Program{});
    s.settle();
    CHECK(s.settled() && !s.hasNext()); // nothing to repeat
    s.edit({45, 33}); s.takeNext(); s.edit({45, 66}); s.takeNext();
    CHECK(!s.settled());
    s.settle();
    const auto again = s.takeNext();
    CHECK(again && again->nrpn == 45 && again->value == 66 && !s.hasNext()); // the last value once more
    s.receive({45, 66}); // its echo
    CHECK(stored(*s.sound(), 45) == 66 && !s.settled());
    s.settle();
    CHECK(s.settled() && !s.hasNext()); // and never again
    s.receive({45, 33}); // much later, on the synth: not an echo any more
    CHECK(stored(*s.sound(), 45) == 33);

    s.edit({48, 1}); s.takeNext(); s.edit({48, 0}); s.takeNext(); s.settle(); s.takeNext();
    s.receive({48, 1}); // after the repeat this is the knob, although we sent the same value before
    CHECK(stored(*s.sound(), 48) == 1);

    s.edit({46, 1}); s.takeNext(); s.settle(); s.takeNext();
    s.edit({46, 2}); s.takeNext(); // changed again after the repeat
    s.settle();
    const auto newer = s.takeNext();
    CHECK(newer && newer->value == 2);

    s.edit({45, 60}); s.takeNext();
    s.edit({47, 1}); // not sent yet when a sound arrives
    Program now;
    now.data[static_cast<std::size_t>(findParameter(45)->offset)] = 9;
    s.load(now);
    CHECK(stored(*s.sound(), 45) == 9 && stored(*s.sound(), 47) == 1 && s.hasNext());
}

// Both sides change things at random and programs change. In the end both must have the
// same sound, and nothing may reach the wrong program. Either messages get lost, or
// there are quiet moments: an edit whose repeat is lost too is beyond repair.
static void liveRandom() {
    ByteMap layout;
    for (const auto& p : programParameters())
        if (p.offset >= 0) layout[p.nrpn] = static_cast<std::size_t>(p.offset);
    const int nrpns[] = {0, 45, 46, 77, 119};
    for (unsigned seed = 0; seed < 300; ++seed) {
        std::mt19937 rng(seed);
        const auto pick = [&rng](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
        SimulatedSynth synth(layout);
        LiveSync s;
        s.load(synth.editBuffer);
        const bool pauses = seed % 2 == 0;
        bool lossy = !pauses;
        const auto send = [&] {
            const auto c = s.takeNext();
            if (!c || (lossy && pick(10) == 0)) return;
            for (const auto cc : encodeNrpn(*c)) synth.receive(cc);
            if (pick(2)) s.receive(*c); // it may echo
        };
        for (int i = 0; i < 200; ++i) {
            const ParameterChange c{nrpns[pick(5)], pick(10)};
            if (pauses && pick(4) == 0 && !s.hasNext() && !s.needsRead()) s.settle();
            switch (pick(6)) {
                case 0: case 1: CHECK(s.edit(c) == s.sound().has_value()); break;
                case 2: synth.turnKnob(c); s.receive(c); break;
                case 3: case 4: send(); break;
                default:
                    if (pick(10) == 0) {
                        synth.editBuffer = Program{};
                        s.programChanged();
                        CHECK(!s.hasNext() && !s.sound());
                    } else if (s.needsRead()) s.load(synth.editBuffer);
            }
        }
        lossy = false;
        if (s.needsRead()) s.load(synth.editBuffer);
        for (int i = 0; i < 2; ++i) {
            while (s.hasNext()) send();
            s.settle(); // repeats what was lost
        }
        CHECK(*s.sound() == synth.editBuffer && s.settled() && !s.hasNext() && !s.needsRead());
    }
}

static void values() {
    for (const auto& p : programParameters()) {
        const int d = defaultValue(p);
        CHECK(d >= p.min && d <= p.max);
        if (const auto* names = valueNames(p)) CHECK(p.min == 0 && static_cast<int>(names->size()) == p.max + 1);
        for (int v = p.min; v <= p.max; ++v) CHECK(parseValue(p, valueText(p, v)) == v); // typing what is shown changes nothing
    }
    const auto& amount = *findParameter(77);
    CHECK(valueText(amount, 0) == "-127" && valueText(amount, 127) == "0" && valueText(amount, 254) == "+127");
    CHECK(parseValue(amount, " -5 ") == 122 && parseValue(amount, "5") == 132 && parseValue(amount, "-999") == 0);
    const auto& cutoff = *findParameter(45);
    CHECK(parseValue(cutoff, "300") == 164 && parseValue(cutoff, "-3") == 0 && parseValue(cutoff, "99999999999") == 164);
    CHECK(parseValue(cutoff, "0000000005") == 5 && parseValue(amount, "-00000000") == 127);
    CHECK(!parseValue(cutoff, "") && !parseValue(cutoff, "-") && !parseValue(cutoff, "abc") && !parseValue(cutoff, "1.5") && !parseValue(cutoff, "12x"));
    CHECK(valueText(*findParameter(28), 0) == "FR" && parseValue(*findParameter(28), "fta") == 3);
    CHECK(valueText(*findParameter(47), 1) == "Half" && parseValue(*findParameter(47), "full") == 2);
}

static void dragging() {
    const auto& cutoff = *findParameter(45);
    ValueDrag d;
    d.start(0);
    CHECK(d.move(cutoff, 1000, false) == 164 && d.move(cutoff, -5000, false) == 0);
    d.start(100);
    for (int i = 0; i < 100; ++i) d.move(cutoff, 0.1f, false); // slow movement adds up
    CHECK(d.move(cutoff, 0, false) == 108);
    d.start(100);
    CHECK(d.move(cutoff, 2, true) == 100 && d.move(cutoff, 4, true) == 101); // 6 pixels for one fine step
}

static void library() {
    auto brass = randomProgram(1), bass = randomProgram(2), pad = randomProgram(3);
    brass.setName("Big Brass");
    bass.setName("Acid Bass");
    pad.setName("Pad 7");
    Bytes file{0x00, 0x01}; // stray bytes
    const auto add = [&](const Bytes& m) { file.insert(file.end(), m.begin(), m.end()); };
    add(makeProgramDump({4, 7}, brass));
    add(makeProgramDump({0, 0}, bass));
    auto broken = makeProgramDump({1, 1}, pad);
    broken.erase(broken.begin() + 100);
    add(broken);
    add(makeEditBufferDump(pad));
    add(makeDeviceInquiry());
    const auto found = readLibrary(file);
    CHECK(found.damaged == 1 && found.entries.size() == 3);
    if (found.entries.size() != 3) return;
    CHECK(found.entries[0].slot == Slot({4, 7}) && found.entries[0].program == brass);
    CHECK(found.entries[1].slot == Slot({0, 0}) && found.entries[1].program == bass);
    CHECK(!found.entries[2].slot && found.entries[2].program == pad);
    CHECK(readLibrary({}).entries.empty());

    CHECK(slotText({0, 0}) == "000" && slotText({0, 42}) == "042" && slotText({9, 99}) == "999");
    const auto count = [&](const char* search) {
        return std::count_if(found.entries.begin(), found.entries.end(), [&](const auto& e) { return matches(e, search); });
    };
    CHECK(count("") == 3 && count("  ") == 3 && count("BASS") == 1 && count("bra") == 1 && count("nothing") == 0);
    CHECK(count("ss b") == 2);    // each word anywhere
    CHECK(count("big bass") == 0); // but all of them
    auto edited = brass;
    edited.data[3] ^= 1;
    CHECK(findOrigin(found, edited) == &found.entries[0] && findOrigin(found, randomProgram(9)) == nullptr);
    CHECK(findOrigin(found, pad) == nullptr); // has no slot
    auto twins = found;
    twins.entries.push_back({Slot{1, 1}, brass});
    CHECK(findOrigin(twins, edited) == nullptr);
    twins.entries.back().program.data[200] ^= 1; // a little different
    CHECK(findOrigin(twins, edited) == &twins.entries[0]);

    CHECK(count("407") == 1 && count("40 brass") == 1 && count("7") == 2);
}

int main() {
    const std::pair<const char*, std::function<void()>> tests[] = {
        {"packing", packing}, {"messages", messages}, {"damaged messages", damagedMessages},
        {"splitting", splitting}, {"nrpn", nrpn}, {"names", names}, {"parameter table", parameterTable},
        {"simulator", simulator}, {"mapper finds layout", mapperFindsLayout},
        {"mapper reports problems", mapperReportsProblems},
        {"mapper cancel", mapperCancel}, {"backup", backup},
        {"live edits", liveEdits}, {"live synth changes", liveSynthChanges},
        {"live settling", liveSettling}, {"live random", liveRandom}, {"values", values}, {"dragging", dragging}, {"library", library}};
    for (const auto& [name, run] : tests) {
        const int before = failures;
        run();
        std::printf("%s  %s\n", failures == before ? "ok  " : "FAIL", name);
    }
    std::printf("%d failed checks\n", failures);
    return failures ? 1 : 0;
}
