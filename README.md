# Prophet-6 Editor

A free and open source editor and librarian for the Sequential Prophet-6, for macOS and Windows.
Formats: VST3, AU (macOS), CLAP and standalone.

**Status: early development.** The editor can connect to a synth, back up all programs, follow the current sound live, and
has controls to edit oscillators, mixer, slop, glide, filters, amplifier, envelopes, LFO, Poly Mod, aftertouch, unison, key mode, pitch bend range, arpeggiator and BPM. The filters and live sync work on a Prophet-6 Module, also as a plugin in
Ableton Live on a Mac. The other sections and the library have not been tried on a real synth yet. Nobody has tried it on Windows yet.

Drag a knob up or right, with Shift for fine steps. The mouse wheel moves one step, a double-click resets,
and a click on the number lets you type a value.

## Library

Press Library to see the programs in your newest backup. Choose another backup from the menu, or drop a `.syx` file onto the
list. Search by name or number.

Click a program to try it, or step through the list with the arrow keys. Two boxes show which sound is which:

- **My sound** is the one you had before, with its unsaved changes. "Back to my sound" returns to it and to its number.
- **Trying** is the program you hear now. "Keep this one" makes it your sound, and the old one is let go.

Trying changes no stored program. If the synth still holds the program under that number, the synth selects it. Otherwise only its
sound is sent. If you have edited the program you are trying, the first click on another one asks before the edits are dropped.
Going back drops them. Choosing a program on the synth ends the trial, and then your old sound cannot be put back.

FX 2 reverbs in banks from 2015 may sound wrong for now
(see `docs/protocol.md`).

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
  synth set MIDI Clock to In and Clock Port to USB. Keep Sync off for the synth in the DAW, or it gets two clocks.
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
