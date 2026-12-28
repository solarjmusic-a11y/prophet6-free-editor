# Prophet-6 Editor

A free and open source editor and librarian for the Sequential Prophet-6, for macOS and Windows.
Planned formats: VST3, AU (macOS) and standalone.

**Status: early development.** Only the protocol library exists so far. There is no app or plugin to install yet.

## Build and test

You need CMake 3.22 or newer and a C++17 compiler.

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

`p6info file.syx` lists the programs in a Prophet-6 SysEx file and checks it for damage.

## Layout

- `core/`: SysEx, NRPN and program handling, a simulated synth, and the tool that finds where each parameter is stored
- `tests/`: automated tests, which need no hardware
- `tools/`: command-line tools
- `docs/protocol.md`: what we know about the Prophet-6 format, and what is still unconfirmed

## Licence

MIT. See [LICENSE](LICENSE).

This is an independent project, not affiliated with or endorsed by Sequential. Prophet-6 is a trademark of its owner.
