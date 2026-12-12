// NEXTOric clock generation for the ZX Spectrum Next (Artix-7)
//
// NEXTMacPlus's clocks_mac.v with the Oric's clocks in place of the Mac's.
// The output side is the same: integer HDMI clocks off the oscillator.
//
//   pllv: 50 MHz x 27 = 1350 MHz VCO
//     clk_pix  = 1350 / 50 = 27.000 MHz   720x480p pixel clock (CEA exact)
//     clk_pix5 = 1350 / 10 = 135.00 MHz   480p HDMI serialiser
//     clk_ph   = clk_pix, +27 deg (2.8 ns) VGA DAC data
//   mmcm: 27 MHz x 32 = 864 MHz VCO
//     clk_sys  = 864 / 36 = 24.000 MHz    MiSTer's Oric clock: the Oric, the
//                control CPU
//     clk_mem  = 864 / 9  = 96.000 MHz    the SRAM's sequencer: four steps
//                to each clk_sys clock, in phase with it (both integer
//                divides of the same VCO)
//   pll:  27 MHz x 55 = 1485 MHz VCO
//     clk_hd   = 1485 / 20 = 74.250 MHz   1280x720p pixel clock (CEA exact)
//     clk_hd5  = 1485 / 4  = 371.25 MHz   720p HDMI serialiser
//
// The Oric's picture goes through a frame buffer (video_oric.v), so its
// 50 Hz and the output's 60 Hz need no relation.
//
// clk_vid / clk_vid5 are the output's pixel and serialiser clocks: the 480p
// pair, or the 720p pair when sel720 (BUFGMUX_CTRL, glitch free).
//
// GPL-3.0

module clocks_oric
(
	input  clk_50,
	input  sel720,
	output clk_sys,
	output clk_mem,
	output clk_pix,
	output clk_ph,
	output clk_vid,
	output clk_vid5,
	output locked
);

wire clk_50b;
BUFG b50 (.I(clk_50), .O(clk_50b));

// ---- 480p clocks: integer PLL off the oscillator
wire vfb, vfb_buf, v0, v1, v2, locked_v;
PLLE2_BASE #(
	.BANDWIDTH      ("OPTIMIZED"),
	.CLKIN1_PERIOD  (20.0),
	.DIVCLK_DIVIDE  (1),
	.CLKFBOUT_MULT  (27),        // VCO 1350 MHz
	.CLKOUT0_DIVIDE (50),        // 27.000 MHz
	.CLKOUT1_DIVIDE (10),        // 135.00 MHz
	.CLKOUT2_DIVIDE (50),        // 27.000 MHz, delayed
	.CLKOUT2_PHASE  (27.0),
	.STARTUP_WAIT   ("FALSE")
) pllv (
	.CLKIN1  (clk_50b),
	.CLKFBIN (vfb_buf),
	.CLKFBOUT(vfb),
	.CLKOUT0 (v0),
	.CLKOUT1 (v1),
	.CLKOUT2 (v2),
	.CLKOUT3 (), .CLKOUT4 (), .CLKOUT5 (),
	.LOCKED  (locked_v),
	.PWRDWN  (1'b0),
	.RST     (1'b0)
);
BUFG bvfb (.I(vfb), .O(vfb_buf));
BUFG b1   (.I(v0), .O(clk_pix));
BUFG b3   (.I(v2), .O(clk_ph));

// ---- the Oric's clock and the SRAM's, from clk_pix
wire clkfb, clkfb_buf, c0, c1, locked_m;
MMCME2_BASE #(
	.BANDWIDTH        ("OPTIMIZED"),
	.CLKIN1_PERIOD    (37.037),
	.DIVCLK_DIVIDE    (1),
	.CLKFBOUT_MULT_F  (32.0),    // VCO 864 MHz
	.CLKFBOUT_PHASE   (0.0),
	.CLKOUT0_DIVIDE_F (36.0),    // 24.000 MHz: clk_sys
	.CLKOUT0_PHASE    (0.0),
	.CLKOUT1_DIVIDE   (9),       // 96.000 MHz: clk_mem
	.CLKOUT1_PHASE    (0.0),
	.STARTUP_WAIT     ("FALSE")
) mmcm (
	.CLKIN1   (clk_pix),
	.CLKFBIN  (clkfb_buf),
	.CLKFBOUT (clkfb),
	.CLKFBOUTB(),
	.CLKOUT0  (c0),
	.CLKOUT0B (),
	.CLKOUT1  (c1),
	.CLKOUT1B (), .CLKOUT2 (), .CLKOUT2B (), .CLKOUT3 (), .CLKOUT3B (),
	.CLKOUT4 (), .CLKOUT5 (), .CLKOUT6 (),
	.LOCKED   (locked_m),
	.PWRDWN   (1'b0),
	.RST      (~locked_v)
);
BUFG bfb (.I(clkfb), .O(clkfb_buf));
BUFG b0  (.I(c0), .O(clk_sys));
BUFG bm  (.I(c1), .O(clk_mem));

// ---- 720p: 74.25 MHz and five times it, in phase, from clk_pix
wire pfb, pfb_buf, p0, p1, locked_p;
PLLE2_BASE #(
	.BANDWIDTH      ("OPTIMIZED"),
	.CLKIN1_PERIOD  (37.037),
	.DIVCLK_DIVIDE  (1),
	.CLKFBOUT_MULT  (55),        // VCO 1485 MHz
	.CLKOUT0_DIVIDE (20),        // 74.250 MHz
	.CLKOUT1_DIVIDE (4),         // 371.25 MHz
	.STARTUP_WAIT   ("FALSE")
) pll (
	.CLKIN1  (clk_pix),
	.CLKFBIN (pfb_buf),
	.CLKFBOUT(pfb),
	.CLKOUT0 (p0),
	.CLKOUT1 (p1),
	.CLKOUT2 (), .CLKOUT3 (), .CLKOUT4 (), .CLKOUT5 (),
	.LOCKED  (locked_p),
	.PWRDWN  (1'b0),
	.RST     (~locked_v)
);
BUFG bpfb (.I(pfb), .O(pfb_buf));

// the output clocks: 480p or 720p
BUFGMUX_CTRL mvid  (.I0(v0), .I1(p0), .S(sel720), .O(clk_vid));
BUFGMUX_CTRL mvid5 (.I0(v1), .I1(p1), .S(sel720), .O(clk_vid5));

assign locked = locked_v & locked_m & locked_p;

endmodule
