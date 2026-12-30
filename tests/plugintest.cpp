// Drives the plugin like a host does, without opening its window.
#include <array>
#include "ClockSender.h"
#include "NotePlayer.h"
#include "Plugin.h"
#ifdef __APPLE__
#include "VirtualSynth.h"
#else
#include <algorithm>
#include <chrono>
#include <iostream>
#include <thread>
using namespace std::chrono_literals;
static int failures = 0;
static void check(bool ok, const char* what) {
    std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl;
    if (!ok) ++failures;
}
template <typename Condition>
static bool soon(Condition condition, std::chrono::milliseconds limit) {
    const auto end = std::chrono::steady_clock::now() + limit;
    while (!condition()) {
        if (std::chrono::steady_clock::now() > end) return false;
        std::this_thread::sleep_for(5ms);
    }
    return true;
}
#endif
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <tuple>
#include <vector>

using Message = NotePlayer::Message;
using Clock = NotePlayer::Clock;

static void notePlayer() {
    std::vector<Message> sent; // read only after the player is gone
    std::vector<Clock::time_point> times;
    const auto start = Clock::now();
    {
        NotePlayer player([&](const Message& m) { sent.push_back(m); times.push_back(Clock::now()); });
        player.play({0x93, 60, 100}, start);
        player.play({0xB0, 99, 0}, start); // NRPN and data entry never get through
        player.play({0xB0, 98, 45}, start);
        player.play({0xB0, 6, 0}, start);
        player.play({0xB0, 38, 0}, start);
        player.play({0xC0, 5, 0}, start); // nor do program changes
        player.play({0xB0, 64, 127}, start);
        player.play({0x90, 62, 90}, start + 50ms);
        player.play({0x80, 60, 0}, start + 50ms);
        std::this_thread::sleep_for(150ms);
    }
    const std::vector<Message> expected = {
        {0x93, 60, 100}, {0xB0, 64, 127}, {0x90, 62, 90}, {0x80, 60, 0}, {0x80, 62, 0}, {0xB0, 64, 0}};
    check(sent == expected, "only playing messages pass, and held notes are released at the end");
    check(times.size() > 2 && times[2] - start >= 50ms, "a note waits for its time");

    times.clear();
    std::vector<Clock::time_point> played;
    {
        NotePlayer player([&](const Message&) { times.push_back(Clock::now()); });
        for (int i = 0; i < 15; ++i) {
            std::this_thread::sleep_for(100ms);
            played.push_back(Clock::now());
            player.play({static_cast<std::uint8_t>(i % 2 ? 0x80 : 0x90), 60, 1}, played.back());
        }
        std::this_thread::sleep_for(100ms);
    }
    std::vector<Clock::duration> delays; // the last key is released at the end, which does not count
    for (std::size_t i = 0; i < std::min(times.size(), played.size()); ++i) delays.push_back(times[i] - played[i]);
    std::sort(delays.begin(), delays.end());
    check(delays.size() == 15 && delays[7] < 5ms, "a note after a short silence is not late"); // the middle one, as a busy computer delays some

    sent.clear();
    {
        NotePlayer player([&](const Message& m) { sent.push_back(m); });
        player.play({0x90, 10, 1}, Clock::now() + 50ms); // keeps the sender waiting
        for (int i = 0; i < 3000; ++i) player.play({static_cast<std::uint8_t>(i % 2 ? 0x80 : 0x90), 20, 1}, Clock::now());
        std::this_thread::sleep_for(150ms);
        player.play({0x90, 30, 1}, Clock::now());
        std::this_thread::sleep_for(50ms);
    }
    const Message on30 = {0x90, 30, 1};
    const auto later = std::find(sent.begin(), sent.end(), on30);
    check(later != sent.end(), "playing goes on after too many notes at once");
    bool hangs = false; // key 20, when key 30 is played
    for (auto m = sent.begin(); m != later; ++m)
        if ((*m)[1] == 20) hangs = (*m)[0] == 0x90;
    check(!hangs, "  and none of them hangs");

    sent.clear();
    {
        NotePlayer player([&](const Message& m) { sent.push_back(m); });
        player.play({0x90, 40, 1}, Clock::now() + 5s);
        std::this_thread::sleep_for(20ms);
    }
    check(sent.empty(), "nothing starts to play once the plugin is being removed");
}

// A host and the clock following it, in simulated time.
struct ClockRun {
    struct Sent { double time; std::uint8_t status; }; // seconds
    ClockSource clock;
    std::vector<Sent> sent;
    double now = 0, beat = 0;

    static ClockSource::Time at(double t) { return ClockSource::Time{} + std::chrono::duration_cast<ClockSource::Time::duration>(std::chrono::duration<double>(t + 100)); }

    // `early` blocks are asked for at once, as hosts with large audio buffers do.
    void run(double length, double tempo, bool playing, double block = 0.0107, int early = 1, double jitter = 0) {
        const double end = now + length;
        for (int i = 0; now < end; ++i) {
            if (i % early == 0) advance(static_cast<double>(i % 3) * jitter / 2);
            clock.follow({tempo, playing, playing ? std::optional(beat) : std::nullopt}, at(now));
            if (playing) beat += block * tempo / 60;
            if (i % early == early - 1) advance(block * early - static_cast<double>((i - early + 1) % 3) * jitter / 2);
        }
    }
    void advance(double length) {
        for (const double end = now + length; now < end - 1e-9;) {
            now = std::min(end, now + 0.0005);
            for (const auto status : clock.due(at(now))) sent.push_back({now, status});
        }
    }
    long count(std::uint8_t status) const { return std::count_if(sent.begin(), sent.end(), [&](const Sent& s) { return s.status == status; }); }
    double worst(double interval, double after) const { // difference to an even clock, in milliseconds
        double last = -1, result = 0;
        for (const auto& s : sent) {
            if (s.status != ClockSource::kTick || s.time < after) continue;
            if (last >= 0) result = std::max(result, std::abs(s.time - last - interval) * 1000);
            last = s.time;
        }
        return result;
    }
};

static void clockTimes() {
    const auto start = ClockSource::kStart, stop = ClockSource::kStop, tick = ClockSource::kTick;
    {
        ClockRun r;
        r.run(10, 120, false);
        check(std::abs(r.count(tick) - 480) <= 2 && r.count(start) == 0, "clock runs while the host is stopped");
        r.sent.clear();
        r.run(10, 120, true);
        check(r.sent[0].status == start && r.sent[1].status == tick && r.count(start) == 1, "start comes with the first beat");
        check(std::abs(r.count(tick) - 480) <= 1 && r.worst(1.0 / 48, 0) < 1.1, "  and an even clock follows");
        r.sent.clear();
        const double from = r.beat;
        for (double tempo = 60; tempo < 200; tempo += 7.3) r.run(1, tempo, true); // the host ends exactly here:
        check(std::abs(static_cast<double>(r.count(tick)) - (r.beat - from) * 24) < 2 && r.count(start) == 0, "tempo changes lose and double nothing");
        r.sent.clear();
        const double before = r.beat;
        r.run(4, 120, true);
        r.beat -= 8;
        r.run(4, 120, true);
        check(r.count(start) == 0 && std::abs(static_cast<double>(r.count(tick)) - (r.beat + 8 - before) * 24) < 2 && r.worst(1.0 / 48, 0) < 1.6, "a loop goes on evenly, without a new start");
        r.beat += 0.4;
        r.sent.clear();
        r.run(2, 120, true);
        check(r.count(start) == 1, "a jump to another place starts the pattern again");
        r.sent.clear();
        r.clock.follow({0, false, {}}, ClockRun::at(r.now)); // some hosts tell no tempo while stopped
        r.advance(1);
        check(r.sent[0].status == stop && r.count(stop) == 1 && r.count(tick) > 40, "stop comes once, and the clock goes on");
    }
    {
        ClockRun r;
        r.beat = 4.0000242; // beat 4 at 128 bpm, rounded to a whole sample
        r.run(0.1, 128, true);
        check(r.count(start) == 1 && r.sent[0].status == start, "a start rounded to the next sample is on the beat");
    }
    {
        ClockRun r;
        r.beat = 2.3;
        r.run(0.1, 60, true);
        r.run(0.1, 60, false);
        check(r.count(start) == 0 && r.count(stop) == 0, "from within a beat start waits for the next one, and needs no stop before");
    }
    {
        ClockRun r;
        r.run(0.7, 128, true);
        r.sent.clear();
        r.beat = 8.0000242; // the same after a jump
        r.run(0.1, 128, true);
        check(r.count(start) == 1 && r.sent[0].status == start, "  and so is a jump rounded to the next sample");
        r.sent.clear();
        r.advance(0.305); // nobody reports for a while
        r.beat += 0.305 * 128 / 60 + 0.2;
        r.run(1, 128, true);
        double closest = 1;
        for (std::size_t i = 1; i < r.sent.size(); ++i) closest = std::min(closest, r.sent[i].time - r.sent[i - 1].time);
        check(closest > 0.007, "a gap does not end in many ticks at once");
    }
    for (const auto& [block, early, jitter, what] : {std::tuple{0.01, 1, 0.006, "uneven calls"}, std::tuple{0.00133, 8, 0.0, "eight blocks at once"},
                                                     std::tuple{0.0464, 2, 0.004, "two very large blocks at once"}}) {
        ClockRun r;
        r.run(20, 125, true, block, early, jitter);
        check(r.worst(0.02, 5) < 1.6 && r.count(start) == 1 && std::abs(r.count(tick) - 1000) <= 8, (std::string(what) + " still give an even clock").c_str());
    }
    ClockRun none;
    none.run(1, 0, true);
    check(none.sent.empty(), "no tempo, no clock");
}

static void clockLeader() {
    std::mutex mutex;
    std::vector<std::uint8_t> sent;
    const auto count = [&](std::uint8_t status) { const std::lock_guard lock(mutex); return std::count(sent.begin(), sent.end(), status); };
    ClockSender sender([&](std::uint8_t s) { const std::lock_guard lock(mutex); sent.push_back(s); });
    const int a = 0, b = 0; // two instances
    const auto begin = Clock::now();
    const auto report = [&](bool first, bool second, std::chrono::milliseconds length) {
        for (const auto end = Clock::now() + length; Clock::now() < end; std::this_thread::sleep_for(5ms)) {
            const double beat = std::chrono::duration<double>(Clock::now() - begin).count() * 2.5;
            if (first) sender.report(&a, {150, true, beat});
            if (second) sender.report(&b, {30, true, beat / 5}); // recognizable by its tempo
        }
    };
    report(true, true, 100ms);
    check(count(ClockSource::kTick) == 0, "no clock while it is off");
    sender.turn(true);
    report(true, true, 1000ms);
    const auto ticks = count(ClockSource::kTick); // 60 a second from the first instance, 12 from the second
    check(ticks >= 50 && ticks <= 64, "only one instance leads the clock");
    report(false, true, 1000ms); // the first falls silent without leaving
    const auto after = count(ClockSource::kTick) - ticks;
    check(after >= 15 && after <= 40, "the other takes over when it falls silent");
    std::this_thread::sleep_for(800ms);
    check(count(ClockSource::kStop) == 1, "stop is sent when all fall silent");
    const auto silent = count(ClockSource::kTick);
    std::this_thread::sleep_for(100ms);
    check(count(ClockSource::kTick) == silent, "  and the clock ends");
}

static void clockSwitch() {
    std::mutex mutex;
    std::vector<std::uint8_t> sent;
    const auto all = [&] { const std::lock_guard lock(mutex); return sent; };
    const auto sender = std::make_unique<ClockSender>([&](std::uint8_t s) { const std::lock_guard lock(mutex); sent.push_back(s); });
    const int instance = 0;
    int wrong = 0;
    for (int i = 0; i < 100; ++i) { // several blocks at once when playing begins
        sender->turn(true);
        sender->report(&instance, {125, false, {}});
        std::this_thread::sleep_for(10ms);
        { const std::lock_guard lock(mutex); sent.clear(); }
        const auto begin = Clock::now();
        const auto passed = [&] { return std::to_string(std::chrono::duration<double, std::milli>(Clock::now() - begin).count()); };
        for (int block = 0; block < 4; ++block) sender->report(&instance, {125, true, block * 0.0967});
        const auto reported = passed();
        const auto starts = [&] { const auto now = all(); return std::count(now.begin(), now.end(), ClockSource::kStart); };
        const bool inTime = soon([&] { return starts() > 0; }, 250ms); // a missed one would come after 480 ms
        const auto seen = passed();
        const bool late = !inTime && soon([&] { return starts() > 0; }, 1000ms);
        if (!inTime || starts() != 1) { // the times tell a slow computer from a missed start
            ++wrong;
            std::cout << "round " << i << ": reported after " << reported << " ms, " << (inTime ? "started" : "no start") << " after " << seen
                      << " ms, " << (late ? "late start after " + passed() + " ms" : "") << ", starts " << starts() << ", sent " << all().size() << std::endl;
        }
        sender->turn(false);
        std::this_thread::sleep_for(5ms);
    }
    check(wrong == 0, "start is not missed when the host asks for several blocks at once");

    { // other instances report from their own threads all the time, once this one leads
        std::atomic<bool> join{false}, done{false};
        const std::array<int, 2> names{};
        std::vector<std::thread> others;
        for (const int& name : names)
            others.emplace_back([&] {
                while (!done) {
                    if (join) sender->report(&name, {125, false, {}});
                    std::this_thread::sleep_for(20us);
                }
            });
        int missed = 0;
        for (int i = 0; i < 50; ++i) {
            sender->turn(true);
            sender->report(&instance, {125, false, {}});
            std::this_thread::sleep_for(5ms);
            join = true;
            std::this_thread::sleep_for(5ms);
            { const std::lock_guard lock(mutex); sent.clear(); }
            for (int block = 0; block < 4; ++block) sender->report(&instance, {125, true, block * 0.0967});
            missed += !soon([&] { const auto now = all(); return std::count(now.begin(), now.end(), ClockSource::kStart) > 0; }, 250ms);
            join = false;
            sender->turn(false);
            std::this_thread::sleep_for(5ms);
        }
        done = true;
        for (auto& other : others) other.join();
        check(missed == 0, "  nor when other instances report at the same time");
    }

    {
        std::atomic<int> starts{0}, ticks{0}, stallOn{0};
        ClockSender slow([&](std::uint8_t s) { // sending takes long now and then, so the clock looks late
            if (s == ClockSource::kStart) ++starts;
            if (s == ClockSource::kTick) ++ticks;
            int expected = s;
            if (stallOn.compare_exchange_strong(expected, 0)) std::this_thread::sleep_for(60ms);
        });
        slow.turn(true);
        slow.report(&instance, {125, true, 0.0});
        check(soon([&] { return starts == 1; }, 250ms), "a slow computer: start");
        stallOn = ClockSource::kTick;
        soon([&] { return stallOn == 0; }, 250ms);
        slow.report(&instance, {125, false, {}}); // both during the delay
        slow.report(&instance, {125, true, 0.0});
        check(soon([&] { return starts == 2; }, 250ms), "  a quick stop and start is not overlooked");
        stallOn = ClockSource::kStop;
        slow.turn(false);
        soon([&] { return stallOn == 0; }, 250ms);
        slow.turn(true);
        slow.report(&instance, {125, true, 0.0});
        check(soon([&] { return starts == 3; }, 250ms), "  nor a start right after switching on");
        stallOn = ClockSource::kTick;
        soon([&] { return stallOn == 0; }, 250ms);
        slow.turn(false); // both during the delay
        slow.turn(true);
        std::this_thread::sleep_for(100ms);
        const int before = ticks;
        std::this_thread::sleep_for(200ms);
        check(ticks == before, "  nor a quick switch off and on");
    }

    bool quiet = true;
    for (int i = 0; i < 20; ++i) { // off right after a report, which must not be used later
        sender->turn(true);
        std::this_thread::sleep_for(3ms);
        sender->report(&instance, {125, true, 0.0});
        sender->turn(false);
        std::this_thread::sleep_for(5ms);
        { const std::lock_guard lock(mutex); sent.clear(); }
        sender->turn(true);
        std::this_thread::sleep_for(10ms);
        quiet = quiet && all().empty();
        sender->turn(false);
        std::this_thread::sleep_for(3ms);
    }
    check(quiet, "nothing from before is sent when the clock is switched on again");
}

// The smallest possible host.
struct Host {
    Host() {
        host = {CLAP_VERSION, this, "test", "", "", "1", [](const clap_host*, const char*) -> const void* { return nullptr; },
                [](const clap_host*) {}, [](const clap_host*) {}, [](const clap_host*) {}};
        const auto* factory = static_cast<const clap_plugin_factory*>(p6plugin::factory(CLAP_PLUGIN_FACTORY_ID));
        plugin = factory->create_plugin(factory, &host, factory->get_plugin_descriptor(factory, 0)->id);
        check(plugin != nullptr && plugin->init(plugin), "plugin created");
    }
    ~Host() { plugin->destroy(plugin); }
    void start() {
        check(plugin->activate(plugin, 48000, 32, 512) && plugin->start_processing(plugin), "plugin started");
    }
    void stop() {
        plugin->stop_processing(plugin);
        plugin->deactivate(plugin);
    }
    template <typename Event>
    bool process(const std::vector<Event>& list, const clap_event_transport* transport = nullptr) {
        float left[64], right[64];
        std::fill_n(left, 64, 1.0f);
        std::fill_n(right, 64, 1.0f);
        float* channels[] = {left, right};
        clap_audio_buffer output{};
        output.data32 = channels;
        output.channel_count = 2;
        const clap_input_events in = {const_cast<std::vector<Event>*>(&list),
            [](const clap_input_events* e) { return static_cast<std::uint32_t>(static_cast<const std::vector<Event>*>(e->ctx)->size()); },
            [](const clap_input_events* e, std::uint32_t i) { return &(*static_cast<const std::vector<Event>*>(e->ctx))[i].header; }};
        const clap_output_events out = {nullptr, [](const clap_output_events*, const clap_event_header*) { return true; }};
        clap_process p{};
        p.frames_count = 64;
        p.audio_outputs = &output;
        p.audio_outputs_count = 1;
        p.in_events = &in;
        p.transport = transport;
        p.out_events = &out;
        return plugin->process(plugin, &p) == CLAP_PROCESS_CONTINUE && left[0] == 0 && right[63] == 0;
    }
    std::string save() const {
        std::string text;
        const clap_ostream stream = {&text, [](const clap_ostream* s, const void* data, std::uint64_t) -> std::int64_t {
            static_cast<std::string*>(s->ctx)->append(static_cast<const char*>(data), 1); // hosts may take less than offered
            return 1; }};
        return state()->save(plugin, &stream) ? text : "failed";
    }
    bool load(std::string text) const {
        const clap_istream stream = {&text, [](const clap_istream* s, void* data, std::uint64_t) -> std::int64_t {
            auto& rest = *static_cast<std::string*>(s->ctx);
            if (rest.empty()) return 0;
            std::memcpy(data, rest.data(), 1);
            rest.erase(0, 1);
            return 1; }};
        return state()->load(plugin, &stream);
    }
    const clap_plugin_state* state() const {
        return static_cast<const clap_plugin_state*>(plugin->get_extension(plugin, CLAP_EXT_STATE));
    }
    clap_host host;
    const clap_plugin* plugin;
};

static clap_event_note note(std::uint16_t type, std::int16_t key, double velocity) {
    return {{sizeof(clap_event_note), 0, CLAP_CORE_EVENT_SPACE_ID, type, 0}, -1, 0, 0, key, velocity};
}

static void lifeInAHost() {
    Host host;
    check(host.save() == "Prophet-6 Editor 1\n\n\nclock off\n", "an unused plugin remembers no ports");
    check(!host.load("something else"), "foreign settings are refused");
    check(host.load(host.save()), "its own are accepted");
    host.start();
    check(host.process<clap_event_note>({note(CLAP_EVENT_NOTE_ON, 60, 1)}), "it is silent and does not mind a missing synth");
    host.stop();
}

#ifdef __APPLE__
static void withSynth() {
    Session s(realLayout());
    s.device.synth.channel = 4;
    const auto played = [&] { const std::lock_guard lock(s.device.mutex); return s.device.played; };
    const std::string settings = "Prophet-6 Editor 1\n" + s.port + "\n" + s.port + "\nclock off\n";
    std::string saved;
    {
        Host first, second;
        check(first.load(settings) && second.load(settings), "a project with two instances opens");
        first.start();
        second.start();
        const auto heard = [&](const p6::Bytes& m) { const auto all = played(); return std::count(all.begin(), all.end(), m); };
        check(soon([&] { // until the connection is up, notes go nowhere
            first.process<clap_event_note>({note(CLAP_EVENT_NOTE_ON, 60, 1)});
            std::this_thread::sleep_for(20ms);
            return heard({0x94, 60, 127}) > 0; }), "notes reach the synth on its channel");
        // The lower key: if stopping the first released everything, this one would go first.
        second.process<clap_event_note>({note(CLAP_EVENT_NOTE_ON, 50, 0.5)});
        check(soon([&] { return heard({0x94, 50, 64}) == 1; }), "from the second instance too");
        const clap_event_midi nrpn = {{sizeof(clap_event_midi), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0}, 0, {0xB0, 6, 0}};
        const clap_event_midi pressure = {nrpn.header, 0, {0xD0, 33, 0}};
        first.process<clap_event_midi>({nrpn, pressure});
        check(soon([&] { return heard({0xD4, 33}) == 1; }) && heard({0xB4, 6, 0}) == 0, "aftertouch passes, data entry does not");
        first.stop();
        check(soon([&] { return heard({0x84, 60, 0}) == 1; }) && heard({0x84, 50, 0}) == 0, "stopping one releases its notes only");
        saved = second.save();
    }
    check(soon([&] { const auto all = played(); return std::count(all.begin(), all.end(), p6::Bytes{0x84, 50, 0}) == 1; }),
          "removing the other releases its note");
    check(saved == settings, "the ports are remembered");
    {
        Host only;
        only.load(settings);
        check(only.save() == settings, "  even if the project is saved right after opening it");
        only.start();
        const auto on = [&] { const auto all = played(); return std::count(all.begin(), all.end(), p6::Bytes{0x94, 70, 127}); };
        check(soon([&] { only.process<clap_event_note>({note(CLAP_EVENT_NOTE_ON, 70, 1)}); std::this_thread::sleep_for(20ms); return on() > 0; }), "a single instance plays");
    }
    check(soon([&] { const auto all = played(); return !all.empty() && all.back() == p6::Bytes{0x84, 70, 0}; }),
          "removing the last instance releases its note");
}

static void clockToSynth() {
    Session s(realLayout());
    s.device.synth.channel = 4;
    Host first, second;
    first.load("Prophet-6 Editor 1\n" + s.port + "\n" + s.port + "\nclock on\n");
    first.start();
    second.start();
    check(second.save().find("clock on") != std::string::npos, "the clock switch is shared and remembered");
    clap_event_transport transport{};
    transport.header = {sizeof transport, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0};
    transport.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE;
    transport.tempo = 150; // 60 ticks a second
    const auto count = [&](std::uint8_t status) { const std::lock_guard lock(s.device.mutex); return std::count(s.device.clock.begin(), s.device.clock.end(), status); };
    std::int64_t frames = 0;
    const auto run = [&](std::chrono::milliseconds length, bool both = true) {
        const auto begin = Clock::now();
        for (std::int64_t done = 0; done * 1000 < length.count() * 48000; done += 64) {
            transport.song_pos_beats = static_cast<std::int64_t>(static_cast<double>(frames) / 48000 * 2.5 * static_cast<double>(CLAP_BEATTIME_FACTOR));
            if (both) first.process<clap_event_note>({}, &transport);
            second.process<clap_event_note>({}, &transport);
            if (transport.flags & CLAP_TRANSPORT_IS_PLAYING) frames += 64;
            std::this_thread::sleep_until(begin + std::chrono::microseconds((done + 64) * 1000000 / 48000));
        }
    };
    check(soon([&] { run(20ms); return count(0xF8) > 0; }), "clock reaches the synth");
    const auto before = count(0xF8);
    const auto began = Clock::now();
    run(1000ms);
    const auto ticks = count(0xF8) - before;
    const double due = std::chrono::duration<double>(Clock::now() - began).count() * 60; // a busy computer takes longer than asked
    check(std::abs(static_cast<double>(ticks) - due) <= 4, "at the right speed, although there are two instances");
    transport.flags |= CLAP_TRANSPORT_IS_PLAYING;
    run(200ms);
    check(soon([&] { return count(0xFA) == 1; }) && count(0xFC) == 0, "start is sent once");
    first.stop();
    const auto then = count(0xF8);
    run(500ms, false);
    check(soon([&] { return count(0xF8) > then + 25; }) && count(0xFA) == 1 && count(0xFC) == 0, "the other instance goes on without a break");
    transport.flags &= ~static_cast<std::uint32_t>(CLAP_TRANSPORT_IS_PLAYING);
    run(100ms, false);
    check(soon([&] { return count(0xFC) == 1; }), "stop is sent when the host stops");
    second.stop();
    std::this_thread::sleep_for(800ms);
    const auto end = count(0xF8);
    std::this_thread::sleep_for(100ms);
    check(count(0xF8) == end, "no clock without an instance");
}
#endif

int main() {
    notePlayer();
    clockTimes();
    clockLeader();
    clockSwitch();
    lifeInAHost();
#ifdef __APPLE__
    withSynth();
    clockToSynth();
#endif
    return failures ? 1 : 0;
}
