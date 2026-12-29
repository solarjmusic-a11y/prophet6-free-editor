// Drives the plugin like a host does, without opening its window.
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
    bool process(const std::vector<Event>& list) {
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
    check(host.save() == "Prophet-6 Editor 1\n\n\n", "an unused plugin remembers no ports");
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
    const std::string settings = "Prophet-6 Editor 1\n" + s.port + "\n" + s.port + "\n";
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
#endif

int main() {
    notePlayer();
    lifeInAHost();
#ifdef __APPLE__
    withSynth();
#endif
    return failures ? 1 : 0;
}
