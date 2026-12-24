# NEXTOric benches

- `harness.cpp`: Verilator bench of `next/oricnext_core.v` with a zero-delay
  SRAM model, the Atmos ROM preloaded at word 0x20000 and the core's settings
  forced (build with `-DSIM_CFG=...` after replacing `status <= core_cfg`).
  The VHDL is converted with the GHDL Yosys plugin first, the SystemVerilog
  with sv2v.  0.1: boots to "ORIC EXTENDED BASIC V1.1 / 37631 BYTES FREE"
  after about 200 frames, with no SRAM bus contention.
- `xsim/`: the same core in Vivado's simulator (no conversion), with
  `host_stub.sv` in place of the control CPU: it loads a tape and serves the
  disks' sectors.  `build.ps1` compiles it, `mkhex.py` makes the ROM, tape
  and disk files, `run.ps1` runs one case and leaves the Oric's screen as text.
  `mksave.py` makes ROMs that save two programs to tape and load them back
  (`+savetape +check`), in a few minutes instead of a whole session in BASIC.
- `tape_test.c`: `fw/tape.c` (what is saved becomes a `.tap`) on the PC, with
  the real FatFs on a disk in memory; how to build it is at its top.
- `keys_test.py`, `keys_test.c`: every key of the Next's keyboard with each
  shift, through the real `fw/input.c`, the matrix in `rtl/keyboard.sv` and the
  ROMs' key tables, for the three models.
- `pads_test.py`, `pads_test.c`: the pads' buttons and directions as keys: learnt
  from either keyboard, pressed, let go and named, and every key the core knows
  accepted by the menu.
- `padmenu_test.py`, `padmenu_test.c`: the real menu worked through the Controls
  and Pad buttons pages, with the settings file (`show` prints the pages).
- `tbv.v`, `hdmi_stub.v`: Icarus bench of `next/video_oric.v` with a test
  pattern, checking the 480p scaling.
