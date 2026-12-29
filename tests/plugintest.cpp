// Drives the plugin like a host does, without opening its window.
#include "ClockSource.h"
#include "NotePlayer.h"
#include "Plugin.h"
#ifdef __APPLE__
#include "VirtualSynth.h"
#else
#include <algorithm>
#include <iostream>
using namespace std::chrono_literals;
static int failures = 0;
static void check(bool ok, const char* what) {
    std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl;
    if (!ok) ++failures;
}
#endif
#include <cstring>
#include <mutex>
#include <string>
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
        player.play({0x90, 40, 1}, Clock::now() + 100ms);
        std::this_thread::sleep_for(20ms);
    }
    check(sent.empty(), "nothing starts to play once the plugin is being removed");
}

static void clockTimes() {
    struct Tick { double beat; std::uint8_t status; };
    std::vector<Tick> all;
    ClockSource clock;
    double beat = 0; // where the host is
    const auto run = [&](double length, double tempo, bool playing, double block = 0.0107) { // seconds
        all.clear();
        for (double t = 0; t < length; t += block) {
            clock.advance({tempo, playing, playing ? std::optional(beat) : std::nullopt}, block,
                          [&](double at, std::uint8_t status) { all.push_back({beat + at * tempo / 60, status}); });
            if (playing) beat += block * tempo / 60;
        }
    };
    const auto count = [&](std::uint8_t status) { return std::count_if(all.begin(), all.end(), [&](const Tick& t) { return t.status == status; }); };
    const auto onGrid = [&] { // every tick once, none missing
        std::vector<long> ticks;
        for (const auto& t : all) if (t.status == ClockSource::kTick) {
            if (std::abs(t.beat * 24 - std::round(t.beat * 24)) > 0.01) return false;
            ticks.push_back(std::lround(t.beat * 24));
        }
        for (std::size_t i = 1; i < ticks.size(); ++i) if (ticks[i] != ticks[i - 1] + 1) return false;
        return !ticks.empty();
    };

    run(10, 120, false);
    check(std::abs(count(ClockSource::kTick) - 480) <= 2 && count(ClockSource::kStart) == 0, "clock runs while the host is stopped");
    beat = 4;
    run(10, 120, true);
    check(all.size() > 1 && all[0].status == ClockSource::kStart && all[0].beat == 4 && count(ClockSource::kStart) == 1, "start comes with the first beat");
    check(onGrid() && std::abs(count(ClockSource::kTick) - 480) <= 1, "  and every tick follows once");
    bool steady = true;
    for (double tempo = 60; tempo < 200; tempo += 7.3) { run(1, tempo, true); steady = steady && onGrid() && count(ClockSource::kStart) == 0; }
    check(steady, "tempo changes lose and double nothing");
    run(1, 133, true, 0.2);
    check(onGrid(), "nor do long blocks");
    beat = std::round(beat * 1000) / 1000 - 8;
    run(1, 133, true);
    check(count(ClockSource::kStart) == 0, "a loop does not start the pattern again");
    beat += 0.4;
    run(2, 133, true);
    const auto start = std::find_if(all.begin(), all.end(), [](const Tick& t) { return t.status == ClockSource::kStart; });
    check(start != all.end() && std::abs(start->beat - std::round(start->beat)) < 0.001, "a jump to another place starts it on the next beat");
    run(1, 133, false);
    check(all[0].status == ClockSource::kStop && count(ClockSource::kStop) == 1 && count(ClockSource::kTick) > 50, "stop comes once, and the clock goes on");
    beat = 2.3;
    run(0.1, 60, true);
    check(count(ClockSource::kStart) == 0, "playing from within a beat waits for the next one");
    run(0.1, 60, false);
    check(count(ClockSource::kStop) == 0, "  and needs no stop before that");
    run(1, 0, true);
    check(all.empty(), "no tempo, no clock");

    BlockTimer timer;
    const auto begin = Clock::now();
    auto last = timer.start(begin, 0.01);
    double worst = 0;
    for (int i = 1; i < 500; ++i) {
        const auto t = timer.start(begin + i * 10ms + (i % 3) * 3ms, 0.01); // called up to 6 ms late
        if (i > 100) worst = std::max(worst, std::abs(std::chrono::duration<double, std::milli>(t - last).count() - 10));
        last = t;
    }
    check(worst < 0.7 && last - (begin + 4990ms) < 7ms, "uneven calls become even times");
    check(timer.start(begin + 20s, 0.01) == begin + 20s, "a pause is not caught up");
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
    const auto run = [&](std::chrono::milliseconds length) {
        const auto begin = Clock::now();
        for (std::int64_t done = 0; done * 1000 < length.count() * 48000; done += 64) {
            transport.song_pos_beats = static_cast<std::int64_t>(static_cast<double>(frames) / 48000 * 2.5 * static_cast<double>(CLAP_BEATTIME_FACTOR));
            first.process<clap_event_note>({}, &transport);
            second.process<clap_event_note>({}, &transport);
            if (transport.flags & CLAP_TRANSPORT_IS_PLAYING) frames += 64;
            std::this_thread::sleep_until(begin + std::chrono::microseconds((done + 64) * 1000000 / 48000));
        }
    };
    check(soon([&] { run(20ms); return count(0xF8) > 0; }), "clock reaches the synth");
    const auto before = count(0xF8);
    run(1000ms);
    std::this_thread::sleep_for(50ms);
    const auto ticks = count(0xF8) - before;
    check(ticks >= 57 && ticks <= 63, "at the right speed, although there are two instances");
    transport.flags |= CLAP_TRANSPORT_IS_PLAYING;
    run(200ms);
    check(soon([&] { return count(0xFA) == 1; }) && count(0xFC) == 0, "start is sent once");
    first.stop();
    check(soon([&] { return count(0xFC) == 1; }), "stop is sent when the instance ends");
    const auto then = count(0xF8);
    run(200ms);
    check(soon([&] { return count(0xF8) > then + 5; }), "the other instance takes over");
    second.stop();
}
#endif

int main() {
    notePlayer();
    clockTimes();
    lifeInAHost();
#ifdef __APPLE__
    withSynth();
    clockToSynth();
#endif
    return failures ? 1 : 0;
}
