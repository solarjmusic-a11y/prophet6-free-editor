# Prophet-6 protocol notes

Sources: Operation Manual DSI-10079R 06-15 (Appendix C) and Sequential's v1.01 factory bank.

## Confirmed in the factory bank (500 programs)

- A program is 1024 bytes, sent as 1171 packed MIDI bytes.
- The name is at bytes 107-126.

## Documented, not yet tried on hardware

- All request and dump messages, and the parameter numbers and ranges.
- NRPN 127 is printed as "FX 1 Select". We treat it as FX 2 Type because of its position and range.
- A globals dump holds 25 parameters. OS 1.6.7 added more globals, so the count may have grown.

## Unknown

- Which byte holds which parameter. `mapParameters` finds this from a connected synth.
- Sequencer data appears to start at byte 128. Some note bytes exceed the documented 108, up to 188. The high bit may mark ties or rests.
- Whether the synth ignores writes to the factory banks (5-9), and how fast it accepts messages.
