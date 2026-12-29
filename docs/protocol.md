# Prophet-6 protocol notes

Sources: Operation Manual DSI-10079R 06-15 (Appendix C) and Sequential's v1.01 factory bank.

## Confirmed in the factory bank (500 programs)

- A program is 1024 bytes, sent as 1171 packed MIDI bytes.
- The name is at bytes 107-126.

## Confirmed on a Prophet-6 Module

- Device inquiry, program requests for all 1000 slots, and edit buffer requests and dumps.
- The inquiry reply ends in three version bytes (01 07 05, read as OS 1.7.5), not the single byte in the 2015 manual.
- A globals dump has one byte per parameter (25 bytes), not nibbles. Byte 2 matches the MIDI channel from the inquiry reply.
  Coarse and fine tune appear to be swapped compared with the NRPN order. Byte 6 is Param Rcv: 1 = CC, 2 = NR,
  confirmed by changing it. The 2015 manual gives different numbers.
- 88 of the 89 parameters in `Parameters.cpp` have a known byte. No two share one.
- NRPN 127 is FX 2 Type. The manual prints it as "FX 1 Select".
- Pitch bend range is stored as 1-12, not 0-24: neither 0 nor 24 was accepted as sent.
- FX types go further than in the manual. Stored programs use 0-9 for FX 1 and 0-13 for FX 2.

## Documented, not yet tried on hardware

- Parameter numbers and ranges, and writing stored programs.

## MIDI port behaviour

On one macOS 13.7.8 machine, a virtual MIDI source silently stops delivering after about 130 program dumps sent 20 ms apart.
A program using only CoreMIDI shows the same thing, with any MIDI library. Reconnecting the receiver does not help, only recreating the source does.
`tests/miditest.cpp` therefore creates a fresh virtual synth for each phase. The USB port of a Prophet-6 Module is not affected: 1000 programs and 200 edit buffers came through without a gap.

## Unknown

- Where the sequencer length (NRPN 169) is stored. Changing it did not alter the edit buffer. Byte 94 is a guess: it sits between
  the other sequencer settings.
- Bytes 32-34, 47, 56, 57, 60, 88, 97-106 and 127. They are kept as they are.
- What the FX types missing from the 2015 manual are called.
- Sequencer data appears to start at byte 128. Some note bytes exceed the documented 108, up to 188. The high bit may mark ties or rests.
- Whether the synth ignores writes to the factory banks (5-9), and how fast it accepts messages.
