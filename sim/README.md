# NEXTOric benches

- `harness.cpp`: Verilator bench of `next/oricnext_core.v` with a zero-delay
  SRAM model, the Atmos ROM preloaded at word 0x20000 and the core's settings
  forced (build with `-DSIM_CFG=...` after replacing `status <= core_cfg`).
  The VHDL is converted with the GHDL Yosys plugin first, the SystemVerilog
  with sv2v.  0.1: boots to "ORIC EXTENDED BASIC V1.1 / 37631 BYTES FREE"
  after about 200 frames, with no SRAM bus contention.
- `tbv.v`, `hdmi_stub.v`: Icarus bench of `next/video_oric.v` with a test
  pattern, checking the 480p scaling.
