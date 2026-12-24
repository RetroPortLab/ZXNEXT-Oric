# ZXNEXT-Oric v0.8

An Oric Atmos and Oric-1 (and the Pravetz 8D) for the ZX Spectrum Next (KS3, board Issue 5).

## Overview

- **Machines:** Oric Atmos (BASIC 1.1), Oric-1 (BASIC 1.0) and Pravetz 8D, each with 64 KB of memory.
- **Tapes (`.tap`):** loaded in a moment (fast or ultra fast), or in real time as from a cassette. `CLOAD""` is typed for you, and you can hear the tape if you like. `CSAVE` works too: programs are saved as `.tap` files on the SD card.
- **Disks (`.dsk`):** the Microdisc drive, with drives A and B. Both kinds of Oric disk image load as they are, including 80-track double-sided disks, and disks can be written to.
- **Snapshots and save states:** load `.sna` snapshots, and keep four save states for each game on the SD card.
- **Picture:** HDMI at 720p or 480p (TV 4:3 shape or sharp square pixels, with scanlines if you like), VGA, or 15 kHz RGB for a TV.
- **Sound:** mono or stereo, a low-pass filter for a softer sound, over HDMI and the Next's audio out.
- **Controls:** the Next's keyboard or a PS/2 keyboard; Atari joysticks or Mega Drive pads, working as the IJK or PASE joystick interface, with any button or direction on the pad able to press any Oric key.
- **Menu:** pick tapes, disks and snapshots from both SD cards, from folders of any size. Your settings and your last game are remembered.

## Installing

1. Copy the `machines` folder from this zip to the root of your Next's SD card, and make an `oric` folder there too.
2. Put the Oric's BASIC ROMs in the `oric` folder, each a 16 KB file: `atmos.rom` (Oric Atmos, BASIC 1.1), `oric1.rom` (Oric-1, BASIC 1.0) and `pravetz8d.rom` (Pravetz 8D). They aren't included. You only need the ones for the models you use; the menu says which file is missing.
3. Put your tapes, disks and snapshots anywhere on the card (an `oric` folder is a good place).
4. Choose **Oric** from the Next's cores menu.

SD cards can be FAT32 or exFAT. The menu's file list shows both cards, and any extra partitions on the first card, at the top of each card.

Both kinds of Oric `.dsk` file work: the newer ones (EDSK, the same as the MiSTer Oric core uses) and the older ones made for Oric emulators (MFM_DISK). Formatting a disk from the Oric isn't supported, so to make a new disk, copy an existing `.dsk` file.

Some disks don't hold the disk system (Sedoric) themselves, and starting from one shows `DOS is altered`. Start from a Sedoric disk in drive A and put the other disk in drive B, then use `DIR B` to see what is on it.

## Using it

**Open the menu:** F12 on a PS/2 keyboard, EXTEND + ENTER on the Next's keyboard (or CAPS SHIFT + SYMBOL SHIFT + ENTER), Start + Z on a Mega Drive pad, or the Drive button.

**Main menu:**
- **Tape:** choose a `.tap` file. The Oric resets and loads it. Press left to take the tape out. **New blank tape** in the list makes an empty tape in the folder you are in (`blank.tap`, then `blank_2.tap` and so on) and puts it in.
- **Disk A, Disk B:** choose a `.dsk` image. A disk in drive A starts the Oric again so it boots from it. Press left to eject.
- **Snapshot:** choose a `.sna` file to carry on from where it was saved.
- **Save state / Load state:** left and right choose the slot (1 to 4), Enter saves or loads it. A tape, disk or snapshot must be loaded first. The save states are kept in `\oric\saves` on the SD card.
- **Reset the Oric**
- **Machine:** the model (Oric Atmos, Oric-1, Pravetz 8D), how tapes load (fast, ultra fast or real time), tape autorun, the tape's sound, rewind the tape (the Oric-1 looks for a named program forwards only, so rewind first if it is earlier on the tape), the disk controller (automatic, off or on), and whether disks can be written to.
- **Controls:** the joystick interface (IJK, PASE or none), Mega Drive pads on or off, which port is player 1, how the Next's keyboard types (Spectrum or Oric, see below), the Fire button (press Enter, then the pad button you want; left for none), and **Pad buttons as keys** (see below). Default buttons puts everything back: the directions are the joystick, B is Fire, C is Space, A is Return.
- **Picture:** HDMI at 720p or 480p, the picture's shape at 720p (TV 4:3 or sharp, square pixels), scanlines, and the VGA connector (as the Next is set up, 31 kHz, or 15 kHz RGB).
- **Sound:** mono or stereo (ABC or ACB, how the three sound channels are spread), a low-pass filter for a softer sound, and HDMI sound on or off.
- **At start:** the last game (the core loads your last tape or snapshot, and your disks, when it starts) or BASIC.

The core remembers your settings, tapes and disks for next time.

**Playing keyboard games with a pad:** in **Controls > Pad buttons as keys**, any button and any direction (Up, Down, Left, Right, B, C, A, X, Y, Z, Start, Mode) can press any key of the Oric.
- Choose the button in the list, press Enter, then press the key you want on the keyboard. Symbols that need SHIFT work too.
- Left takes the key away again: a direction goes back to being the joystick, and a button does nothing.
- A direction with a key no longer moves the joystick, so a game sees only the key. Giving the Fire button a key makes it that key instead of Fire.
- For SHIFT or CTRL by itself on the Next's keyboard, press and let go of CAPS SHIFT or SYMBOL SHIFT.
- F1 to F8 on a PS/2 keyboard (EXTEND held + 1 to 8 on the Next's) put saving and loading states on a button.
- An Atari joystick has the directions and buttons B and C. Both ports use the same keys.

**Saving programs with `CSAVE`:**
- With no tape in, `CSAVE"HELLO"` makes a new tape, `HELLO.tap`, in the `oric` folder. If there already is one, the new one is `HELLO_2.tap`: nothing is written over. To load it again, choose it in the menu.
- With a tape in, the program is added at the end of that tape. If the tape is full (160 KB) or its file is read only, it goes into a new tape instead.
- Putting a blank tape in doesn't reset the Oric, so you can do it with your program already typed in. An empty `.tap` file made on a computer works as a blank tape too.
- Choosing a tape that has programs on it resets the Oric to load it. To add to one of those without losing what you have typed, turn **Tape autorun** off first (in the Machine page).
- The next time you open the menu, its bottom line says where the program was saved. Wait a second after `Ready` comes back before switching off.
- Saving is quick with fast and ultra fast tape loading, and takes as long as a real cassette in real time.

**Keys on the Next's keyboard:** it types the way a Spectrum does, so every key can also be reached on a keyboard with only the Spectrum's 40 keys.

| Press | For |
|---|---|
| CAPS SHIFT + a letter | that letter with SHIFT |
| CAPS SHIFT + 5, 6, 7, 8 (or the arrow keys) | the arrows |
| CAPS SHIFT + 0 (DELETE) | DEL |
| CAPS SHIFT + 1 (EDIT) | ESC |
| CAPS SHIFT + 2 (CAPS LOCK) | capitals on or off (the Oric's CTRL + T) |
| CAPS SHIFT + 3 (TRUE VIDEO) | SHIFT by itself |
| CAPS SHIFT + 4 (INV VIDEO) | FUNCT |
| CAPS SHIFT + 9 (GRAPH) | CTRL: hold it and press the other key, so GRAPH + C is CTRL + C |
| CAPS SHIFT + SPACE (BREAK) | the Oric's break (NMI) |
| SYMBOL SHIFT + a key | the symbol printed on it: 1 to 0 `! @ # $ % & ' ( ) _`, P `"`, O `;`, Z `:`, C `?`, V `/`, B `*`, N `,`, M `.`, H `^`, J `-`, K `+`, L `=`, R `<`, T `>`, X the pound sign |
| EXTEND, then a letter | S `\|`, D `\`, F `{`, G `}`, Y `[`, U `]` |
| EXTEND held, with 1 to 4 / 5 to 8 | save / load a state in slots 1 to 4 |
| EXTEND, then ENTER | the menu |

CAPS SHIFT and SYMBOL SHIFT together are EXTEND too. The Oric shows `_` as a pound sign. On the Pravetz 8D, `^`, `_`, `]`, `}` and the pound sign can't be typed.

Some games use SHIFT or CTRL as a button. For those, choose **Controls > Next keyboard: Oric**: CAPS SHIFT is then SHIFT, SYMBOL SHIFT is CTRL, GRAPH is FUNCT, EDIT is ESC, BREAK is the Oric's break, INV VIDEO is `-`, TRUE VIDEO is `=`, and EXTEND + V, B, N, M give `/`, `\`, `[` and `]`.

**On a PS/2 keyboard:** Alt is FUNCT, F10 is break (NMI), F11 resets the Oric. F1 to F4 save a state in slots 1 to 4 and F5 to F8 load it.

**The Next's buttons:** Drive opens the menu, NMI is the Oric's break, Reset resets the Oric (hold it for two seconds to go back to the Next).

## Credits

- Ported to the ZX Spectrum Next by **Tyke** (Retro Port Lab)
- Oric core for MiSTer by rampa, ported to MiSTer by Sorgelig, with tape, snapshot and save state work by the Oric_MiSTer team (Ron Rodritty, Fernando Mosquera, Subcritical, ManuFerHi, Chema Enguita, SiliceBit, ZXMarce, Ramon Martinez, Slingshot)
- 6502 CPU (T65) by Daniel Wallner and others
- FatFs by ChaN
- PicoRV32 by Claire Xenia Wolf
- HDMI transmitter from hdl-util/hdmi by Sameer Puri
- Cores-screen picture from a photo of a real Oric-1 supplied by Tyke

Licence: GPL v3.
