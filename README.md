# Prophet-6 Editor

A free and open source editor and librarian for the Sequential Prophet-6, for macOS and Windows.
Planned formats: VST3, AU (macOS) and standalone.

**Status: early development.** The standalone app can connect to a synth, back up all programs and find where each
parameter is stored. It also follows the current sound live and has
the first controls to edit it: the low-pass filter and its envelope. There is no plugin so far.
Connecting, backing up and following changes made on the synth work on a real synth. Editing from the app is not checked on one yet.

Drag a knob up or right, with Shift for fine steps. The mouse wheel moves one step, a double-click resets,
and a click on the number lets you type a value.

## Using it next to Ableton Live

Live must not send the synth's own messages or clock back to it. In Live's MIDI settings:

| Prophet-6 port | Track | Sync | Remote |
|---|---|---|---|
| Input | off | off | off |
| Output | on | off | off |

Track on the output lets a MIDI track play the synth. Close other Prophet-6 editors.
On Windows, a MIDI port can often be used by only one program at a time, so Live and the editor may not be able to share it.

## Build and test

You need CMake 3.22 or newer and a C++17 compiler. The first run downloads the libraries below.
You do not need the full Xcode; Apple's Command Line Tools are enough.
Add `-DP6_BUILD_APP=OFF` to build only the protocol library and its tests.

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --parallel 4 --output-on-failure
```

`p6info file.syx` lists the programs in a Prophet-6 SysEx file and checks it for damage.

## Layout

- `core/`: SysEx, NRPN and program handling, a simulated synth, the rules for live sync, and the tool that finds where each parameter is stored
- `app/`: the MIDI connection, the jobs that use it, and the standalone app
- `tests/`: automated tests, which need no hardware. The MIDI test runs on macOS only
- `tools/`: command-line tools
- `docs/protocol.md`: what we know about the Prophet-6 format, and what is still unconfirmed

## Libraries

- [libremidi](https://github.com/celtera/libremidi): MIDI input and output
- [Visage](https://github.com/VitalAudio/visage): window and controls
- [CLAP](https://github.com/free-audio/clap) and [clap-wrapper](https://github.com/free-audio/clap-wrapper): planned for the VST3 and AU versions

## Licence

MIT. See [LICENSE](LICENSE).

This is an independent project, not affiliated with or endorsed by Sequential. Prophet-6 is a trademark of its owner.
