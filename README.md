# Prophet-6 Editor

A free and open source editor and librarian for the Sequential Prophet-6, for macOS and Windows.
Formats: VST3, AU (macOS), CLAP and standalone.

**Status: early development.** The standalone app can connect to a synth, back up all programs and find where each
parameter is stored. It also follows the current sound live and has
the first controls to edit it: the low-pass and high-pass filters and their envelope. The plugin versions are new and have not been tried in a DAW yet.
Connecting, backing up and following changes made on the synth work on a real synth. Editing from the app is not checked on one yet.

Drag a knob up or right, with Shift for fine steps. The mouse wheel moves one step, a double-click resets,
and a click on the number lets you type a value.

## In a DAW

Use the plugin, called Prophet-6 FREE Editor, rather than the standalone app next to a DAW. Put it on a MIDI track as an instrument: it plays the synth
with the notes of that track, and edits it over the same connection. The sound itself comes from the synth, so record it
from your audio interface. The plugin's own output is silent.

The plugin should be the only program that talks to the synth. In Ableton Live's MIDI settings, turn everything off for the synth:

| Prophet-6 port | Track | Sync | Remote |
|---|---|---|---|
| Input | off | off | off |
| Output | off | off | off |

- Notes, pitch bend, aftertouch, mod wheel, foot controller, brightness and the damper pedal are passed on. Other controllers
  and program changes are not, because they could change the sound without the editor noticing.
- For the synth's arpeggiator, sequencer and synced effects to follow the DAW's tempo, switch on Clock in the plugin, and on the
  synth set MIDI Clock to In and Clock Port to USB. Keep Sync off for the synth in the DAW, or it gets two clocks. This is new
  and has not been tried on a real synth yet.
- The project remembers the MIDI ports and the clock switch, not the sound.
- Several instances in one DAW share the connection, and one of them leads the clock. No clock is sent while exporting. Do not run the standalone app at the same time.

To use the standalone app next to Live instead, turn on Track for the output, so that a MIDI track can play the synth.
On Windows, a MIDI port can often be used by only one program at a time, so this may not work there.

## Build and test

You need CMake 3.22 or newer and a C++20 compiler. The first run downloads the libraries below.
You do not need the full Xcode; Apple's Command Line Tools are enough.
The plugins end up in `build/plugins`. Add `-DP6_INSTALL_PLUGINS=ON` to copy them to your plugin folders as well,
or `-DP6_BUILD_PLUGINS=OFF` to leave them out.
Add `-DP6_BUILD_APP=OFF` to build only the protocol library and its tests, for which C++17 is enough.

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --parallel 4 --output-on-failure
```

`p6info file.syx` lists the programs in a Prophet-6 SysEx file and checks it for damage.

## Layout

- `core/`: SysEx, NRPN and program handling, a simulated synth, the rules for live sync, and the tool that finds where each parameter is stored
- `app/`: the MIDI connection, the jobs that use it, and the standalone app
- `plugin/`: the CLAP plugin, which clap-wrapper turns into VST3 and AU
- `tests/`: automated tests, which need no hardware. The MIDI test runs on macOS only
- `tools/`: command-line tools
- `docs/protocol.md`: what we know about the Prophet-6 format, and what is still unconfirmed

## Libraries

- [libremidi](https://github.com/celtera/libremidi): MIDI input and output
- [Visage](https://github.com/VitalAudio/visage): window and controls
- [CLAP](https://github.com/free-audio/clap) and [clap-wrapper](https://github.com/free-audio/clap-wrapper): the plugin versions

## Licence

MIT. See [LICENSE](LICENSE).

This is an independent project, not affiliated with or endorsed by Sequential. Prophet-6 is a trademark of its owner.
