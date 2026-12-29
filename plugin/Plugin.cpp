#include "Plugin.h"
#include "ClockSource.h"
#include "MainView.h"
#include "NotePlayer.h"
#include <algorithm>
#include <clap/helpers/host-proxy.hh>
#include <clap/helpers/host-proxy.hxx>
#include <clap/helpers/plugin.hh>
#include <clap/helpers/plugin.hxx>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <sstream>
#include <visage/app.h>

namespace {
using Base = clap::helpers::Plugin<clap::helpers::MisbehaviourHandler::Ignore, clap::helpers::CheckingLevel::Minimal>;

constexpr const char* kStateHeader = "Prophet-6 Editor 1";
constexpr const char* kClockOn = "clock on";
constexpr int kWidth = 760, kHeight = 700;

const char* const features[] = {CLAP_PLUGIN_FEATURE_INSTRUMENT, nullptr};
// Projects find the plugin by its id, so the id must never change.
const clap_plugin_descriptor descriptor = {
    CLAP_VERSION, "org.prophet6editor.plugin", "Prophet-6 FREE Editor", "Prophet-6 Editor project",
    "https://github.com/solarjmusic-a11y/prophet6-free-editor", "", "", P6_VERSION,
    "Editor for the Sequential Prophet-6", features};

// All instances in one host share one connection, because the synth has only one
// sound to edit and Windows lets a port be opened only once.
std::shared_ptr<SynthTasks> sharedTasks() {
    static std::mutex mutex;
    static std::weak_ptr<SynthTasks> shared;
    const std::lock_guard lock(mutex);
    auto tasks = shared.lock();
    if (!tasks) {
        tasks = std::make_shared<SynthTasks>(defaultBackupFolder());
        sayFirstSteps(*tasks);
        shared = tasks;
    }
    return tasks;
}

struct Editor {
    explicit Editor(SynthTasks& tasks) : view(tasks, true) {
        window.setWindowDimensions(kWidth, kHeight);
        window.addChild(view);
        window.onResize() += [this] { view.setBounds(0, 0, window.width(), window.height()); };
        view.setBounds(0, 0, window.width(), window.height());
    }
    ~Editor() { window.close(); }
    visage::ApplicationWindow window;
    MainView view;
};

class Plugin : public Base {
public:
    explicit Plugin(const clap_host* host) : Base(&descriptor, host) {}
    ~Plugin() override { tasks->releaseClock(this); }

private:
    using Clock = NotePlayer::Clock;

    bool activate(double rate, std::uint32_t, std::uint32_t) noexcept override {
        sampleRate = rate;
        return true;
    }
    void deactivate() noexcept override {
        notes.releaseNow();
        tasks->releaseClock(this);
    }
    void stopProcessing() noexcept override {
        stopClock();
        notes.release(Clock::now());
    }
    void reset() noexcept override { notes.release(Clock::now()); }

    clap_process_status process(const clap_process* p) noexcept override {
        for (std::uint32_t o = 0; o < p->audio_outputs_count; ++o) { // the sound comes from the synth itself
            auto& output = p->audio_outputs[o];
            for (std::uint32_t c = 0; c < output.channel_count; ++c) {
                if (output.data32) std::fill_n(output.data32[c], p->frames_count, 0.0f);
                else if (output.data64) std::fill_n(output.data64[c], p->frames_count, 0.0);
            }
            output.constant_mask = ~std::uint64_t{0};
        }
        const double seconds = p->frames_count / sampleRate;
        const auto start = timer.start(Clock::now(), seconds);
        const auto* events = p->in_events;
        const std::uint32_t count = events->size(events);
        std::uint32_t next = 0;
        const auto handleUntil = [&](double offset) { // the sender needs everything in order of time
            for (; next < count && events->get(events, next)->time / sampleRate < offset; ++next) handle(*events->get(events, next), start);
        };
        if (tasks->clockOn() && tasks->claimClock(this)) {
            clock.advance(transportOf(p->transport), seconds, [&](double offset, std::uint8_t status) {
                handleUntil(offset);
                notes.clock(status, later(start, offset));
            });
        } else {
            stopClock();
        }
        handleUntil(std::numeric_limits<double>::infinity());
        return CLAP_PROCESS_CONTINUE;
    }

    static Clock::time_point later(Clock::time_point start, double seconds) {
        return start + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
    }

    static ClockSource::Host transportOf(const clap_event_transport* t) {
        ClockSource::Host host;
        if (t == nullptr || (t->flags & CLAP_TRANSPORT_HAS_TEMPO) == 0) return host;
        host.tempo = t->tempo;
        host.playing = (t->flags & CLAP_TRANSPORT_IS_PLAYING) != 0;
        if (t->flags & CLAP_TRANSPORT_HAS_BEATS_TIMELINE)
            host.beat = static_cast<double>(t->song_pos_beats) / static_cast<double>(CLAP_BEATTIME_FACTOR);
        return host;
    }

    void stopClock() {
        if (clock.stop()) notes.clock(ClockSource::kStop, Clock::now());
        tasks->releaseClock(this);
    }

    void handle(const clap_event_header& event, Clock::time_point blockStart) noexcept {
        if (event.space_id != CLAP_CORE_EVENT_SPACE_ID) return;
        // Keeps the distance between notes of one block, which would otherwise all start together.
        const auto when = later(blockStart, event.time / sampleRate);
        if (event.type == CLAP_EVENT_MIDI) {
            const auto& midi = reinterpret_cast<const clap_event_midi&>(event);
            notes.play({midi.data[0], midi.data[1], midi.data[2]}, when);
        } else if (event.type == CLAP_EVENT_NOTE_ON || event.type == CLAP_EVENT_NOTE_OFF || event.type == CLAP_EVENT_NOTE_CHOKE) {
            const auto& note = reinterpret_cast<const clap_event_note&>(event);
            const bool on = event.type == CLAP_EVENT_NOTE_ON;
            if (note.key == -1 && !on) return notes.release(when); // every key
            if (note.key < 0 || note.key > 127) return;
            const auto velocity = std::clamp(std::lround(note.velocity * 127), on ? 1L : 0L, 127L);
            notes.play({static_cast<std::uint8_t>(on ? 0x90 : 0x80), static_cast<std::uint8_t>(note.key),
                        static_cast<std::uint8_t>(velocity)}, when);
        }
    }

    bool implementsAudioPorts() const noexcept override { return true; }
    std::uint32_t audioPortsCount(bool input) const noexcept override { return input ? 0 : 1; }
    bool audioPortsInfo(std::uint32_t index, bool input, clap_audio_port_info* info) const noexcept override {
        if (input || index != 0) return false;
        *info = {};
        std::strcpy(info->name, "Silent output"); // hosts expect an instrument to have one
        info->flags = CLAP_AUDIO_PORT_IS_MAIN;
        info->channel_count = 2;
        info->port_type = CLAP_PORT_STEREO;
        info->in_place_pair = CLAP_INVALID_ID;
        return true;
    }

    bool implementsNotePorts() const noexcept override { return true; }
    std::uint32_t notePortsCount(bool input) const noexcept override { return input ? 1 : 0; }
    bool notePortsInfo(std::uint32_t index, bool input, clap_note_port_info* info) const noexcept override {
        if (!input || index != 0) return false;
        *info = {};
        info->supported_dialects = CLAP_NOTE_DIALECT_MIDI | CLAP_NOTE_DIALECT_CLAP;
        info->preferred_dialect = CLAP_NOTE_DIALECT_MIDI;
        std::strcpy(info->name, "Notes");
        return true;
    }

    // A project remembers the ports and the clock switch, and connects again when it is opened. It does not change the sound.
    bool implementsState() const noexcept override { return true; }
    bool stateSave(const clap_ostream* stream) noexcept override {
        const auto [input, output] = tasks->ports();
        const std::string text = std::string(kStateHeader) + "\n" + input + "\n" + output + "\n" + (tasks->clockOn() ? kClockOn : "clock off") + "\n";
        for (std::size_t done = 0; done < text.size();) {
            const auto n = stream->write(stream, text.data() + done, text.size() - done);
            if (n <= 0) return false;
            done += static_cast<std::size_t>(n);
        }
        return true;
    }
    bool stateLoad(const clap_istream* stream) noexcept override {
        std::string text;
        char part[256];
        for (;;) {
            const auto n = stream->read(stream, part, sizeof part);
            if (n < 0 || text.size() > 10000) return false;
            if (n == 0) break;
            text.append(part, static_cast<std::size_t>(n));
        }
        std::istringstream lines(text);
        std::string header, input, output, clockLine; // the last one is missing in old projects
        std::getline(lines, header);
        std::getline(lines, input);
        std::getline(lines, output);
        std::getline(lines, clockLine);
        if (header != kStateHeader) return false;
        if (clockLine == kClockOn) tasks->setClock(true);
        // Another instance may have connected already.
        if (!input.empty() && !output.empty() && !tasks->state().connected) tasks->connect(input, output);
        return true;
    }

    bool implementsGui() const noexcept override { return true; }
    bool guiIsApiSupported(const char* api, bool floating) noexcept override {
#ifdef _WIN32
        return !floating && std::strcmp(api, CLAP_WINDOW_API_WIN32) == 0;
#else
        return !floating && std::strcmp(api, CLAP_WINDOW_API_COCOA) == 0;
#endif
    }
    bool guiCreate(const char* api, bool floating) noexcept override {
        if (api == nullptr || !guiIsApiSupported(api, floating)) return false;
        if (!editor) editor = std::make_unique<Editor>(*tasks);
        return true;
    }
    void guiDestroy() noexcept override { editor.reset(); }
    bool guiSetParent(const clap_window* parent) noexcept override {
        if (!editor || parent == nullptr || parent->ptr == nullptr) return false;
        std::uint32_t oldWidth = 0, oldHeight = 0, width = 0, height = 0;
        guiGetSize(&oldWidth, &oldHeight);
        editor->window.show(parent->ptr);
        guiGetSize(&width, &height); // differs if this screen has another scale than expected
        if ((width != oldWidth || height != oldHeight) && _host.canUseGui()) _host.guiRequestResize(width, height);
        return true;
    }
    bool guiShow() noexcept override { return editor != nullptr; }
    bool guiHide() noexcept override { return false; } // hosts then hide or close their own window
    bool guiSetScale(double) noexcept override { return false; } // the window finds out by itself
    bool guiCanResize() const noexcept override { return true; }
    bool guiGetResizeHints(clap_gui_resize_hints_t* hints) noexcept override {
        *hints = {};
        hints->can_resize_horizontally = hints->can_resize_vertically = true;
        return true;
    }
    bool guiAdjustSize(std::uint32_t*, std::uint32_t*) noexcept override { return editor != nullptr; } // any size will do
    // Hosts count in points on a Mac and in pixels on Windows.
    bool guiSetSize(std::uint32_t width, std::uint32_t height) noexcept override {
        if (!editor) return false;
        const int w = static_cast<int>(width), h = static_cast<int>(height);
#ifdef __APPLE__
        editor->window.setWindowDimensionsFromHost(w, h);
#else
        editor->window.setNativeWindowDimensionsFromHost(w, h);
#endif
        return true;
    }
    bool guiGetSize(std::uint32_t* width, std::uint32_t* height) noexcept override {
        if (!editor) return false;
#ifdef __APPLE__
        *width = static_cast<std::uint32_t>(editor->window.width());
        *height = static_cast<std::uint32_t>(editor->window.height());
#else
        *width = static_cast<std::uint32_t>(editor->window.nativeWidth());
        *height = static_cast<std::uint32_t>(editor->window.nativeHeight());
#endif
        return true;
    }

    const std::shared_ptr<SynthTasks> tasks = sharedTasks();
    NotePlayer notes{[this](const NotePlayer::Message& m) { tasks->play(m); }}; // goes before the tasks it uses
    std::unique_ptr<Editor> editor;
    double sampleRate = 44100;
    BlockTimer timer; // this and the clock on the audio thread only
    ClockSource clock;
};

std::uint32_t pluginCount(const clap_plugin_factory*) { return 1; }
const clap_plugin_descriptor* pluginDescriptor(const clap_plugin_factory*, std::uint32_t index) {
    return index == 0 ? &descriptor : nullptr;
}
const clap_plugin* createPlugin(const clap_plugin_factory*, const clap_host* host, const char* id) {
    return std::strcmp(id, descriptor.id) == 0 ? (new Plugin(host))->clapPlugin() : nullptr; // the host destroys it
}
const clap_plugin_factory pluginFactory = {pluginCount, pluginDescriptor, createPlugin};
} // namespace

namespace p6plugin {
bool init(const char*) { return true; }
void deinit() {}
const void* factory(const char* id) { return std::strcmp(id, CLAP_PLUGIN_FACTORY_ID) == 0 ? &pluginFactory : nullptr; }
} // namespace p6plugin
