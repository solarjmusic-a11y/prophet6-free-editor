# Prophet-6 protocol notes

Sources: [Operation Manual 2.1](https://sequential.com/wp-content/uploads/2021/02/Prophet-6-Operation-Manual-2.1.pdf) (Appendix C),
the first edition from 2015, and Sequential's v1.01 factory bank from 2015. Both manuals give the same MIDI tables, apart from one typo,
so both are out of date where this page says the hardware differs.

## Confirmed in the factory bank (500 programs)

- A program is 1024 bytes, sent as 1171 packed MIDI bytes.
- The name is at bytes 107-126.

## Confirmed on a Prophet-6 Module

- Device inquiry, program requests for all 1000 slots, and edit buffer requests and dumps.
- The inquiry reply ends in three version bytes (01 07 05, read as OS 1.7.5), not the single byte in the manuals.
- A globals dump has one byte per parameter (25 bytes), not nibbles. Byte 2 matches the MIDI channel from the inquiry reply.
  Coarse and fine tune appear to be swapped compared with the NRPN order. Byte 6 is Param Rcv: 1 = CC, 2 = NR,
  confirmed by changing it. The manuals give different numbers.
- 88 of the 89 parameters in `Parameters.cpp` have a known byte. No two share one.
- Pitch bend range is stored as 1-12, not 0-24: neither 0 nor 24 was accepted as sent.
- FX types go further than in the MIDI tables: 0-9 for FX 1 and 0-13 for FX 2.
- **The FX 2 reverbs were renumbered.** In the 2015 bank they are 6-9, on OS 1.7.5 they are 10-13. We matched the 500 factory
  programs by their sound settings to see this. Programs from old banks therefore need converting, or they get the wrong effect.
- FX names: Off, BBD, DDL, CHO, PH1, PH2, PH3, RIN, FL1, FL2, and for FX 2 also HAL, ROO, PLA, SPR. The order of 6-9 follows the
  list in the manual and has not been checked against the display.

## Documented, not yet tried on hardware

- Parameter numbers and ranges, and writing stored programs.

## MIDI port behaviour

On one macOS 13.7.8 machine, a virtual MIDI source silently stops delivering after about 130 program dumps sent 20 ms apart.
A program using only CoreMIDI shows the same thing, with any MIDI library. Reconnecting the receiver does not help, only recreating the source does.
`tests/miditest.cpp` therefore creates a fresh virtual synth for each phase. The USB port of a Prophet-6 Module is not affected: 1000 programs and 200 edit buffers came through without a gap.

- **Asking for a stored program replaces the edit buffer**, so unsaved edits are lost. It does not switch the synth to that program:
  when the library relied on it, the display kept the old number, and trying programs worked worse than sending their sound. Bank Select (controller 32, 0-9) and a
  program change (0-99) should switch it, as the manual says; not yet confirmed on a real synth. `backupPrograms` reads the
  current sound first and puts it back.
- **Sometimes the module answers inquiries but sends no dumps at all**, neither edit buffer, globals nor programs, for minutes, and then
  works again without having been switched off. Seen only while Ableton Live was open with Track and Sync enabled for the synth's input
  and output. In the same sessions a note got stuck, the filter cutoff stayed at 0 and values jumped. With the synth's input disabled in
  Live, and only Track enabled for its output, the user reported a stable synth. The likely cause is a MIDI loop, clock, or
  both; we have not separated them. A MIDI SysEx setting other than USB also stops dumps.

## Live sync

While nobody changes anything, the editor sends nothing to the synth. It only looks at the computer's list of ports, four times a second.

- The sound is read after connecting, after a program change, and after a backup or mapping. It is not read after an edit.
- An edit is four separate messages, and losing one can leave a parameter at 0. The last value is therefore sent once more
  after 0.3 s without changes. An edit that the synth ignores or loses twice is not noticed.
- The MIDI channel is asked for when connecting. After that the synth is asked again only if a message arrives on another
  channel, or if it reports a new channel (NRPN 1026). Whether a real synth reports it is not known. If it does not, the new
  channel is found when a knob is turned or a program is chosen on the synth.
- A synth switched off behind a MIDI interface is noticed only at the next read, because the interface's port stays.

Assumptions, not all confirmed on a real synth:

- Knobs send complete NRPN messages when Param Xmit is NR. Param Xmit appears to be byte 5 of the globals dump, with the same values as Param Rcv.
- Choosing a program sends a program change (manual, Appendix C), and the edit buffer holds the new sound within 0.3 s.
- 20 ms between parameter changes is slow enough. Mapping a real synth worked at this pace.
- We do not know whether the synth echoes the NRPNs it receives. Echoes are ignored.
  If it does not, a knob turned back to a value we sent less than about 0.3 s earlier is mistaken for one, and our value is sent again.

## Unknown

- Where the sequencer length (NRPN 169) is stored. Changing it did not alter the edit buffer. Byte 94 is a guess: it sits between
  the other sequencer settings.
- Bytes 32-34, 47, 56, 57, 60, 88, 97-106 and 127. They are kept as they are.
- How to tell whether a program uses the old or the new FX 2 numbers, and whether the synth converts old programs itself.
- Sequencer data appears to start at byte 128. Some note bytes exceed the documented 108, up to 188. The high bit may mark ties or rests.
- Whether the synth ignores writes to the factory banks (5-9), and how fast it accepts messages.
