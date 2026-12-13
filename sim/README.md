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
- `tbv.v`, `hdmi_stub.v`: Icarus bench of `next/video_oric.v` with a test
  pattern, checking the 480p scaling.
