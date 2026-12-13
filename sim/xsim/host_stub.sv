// NEXTOric xsim bench: a stand-in for host_soc.v (the control CPU and its
// firmware).  It starts the core with the settings in +cfg=, "loads" a tape
// already in the SRAM model (+tape=<bytes>), and serves the WD1793's sector
// requests from a list made by fw/disks.c itself (mkdisk.cpp):
// (+disk=<name> in drive A, +diskb=<name> in drive B)
//   <disk>.res  [side*90+track][sector]: the result word, 0 = not found
//   <disk>.dat  the sectors' 256 bytes each, the same order
//   <disk>.ids  [side*90+track][n]: the n-th ID's result word
`timescale 1ns/1ps
module host_soc #(
	parameter RAM_WORDS = 0, MS_DIV = 0, UART_DIV = 0, STACK = 0
)(
	input clk, input reset,
	output reg io_osd = 0, output reg io_strobe = 0, output reg [15:0] io_din = 0,
	output reg sd_cs_n = 1, output reg sd_card = 0, output reg sd_flash = 0, output reg sd_sclk = 0, output reg sd_mosi = 1, input sd_miso,
	input [1:0] i2c_in, output reg [1:0] i2c_low = 0,
	input [1:0] ps2_clk_in, input [1:0] ps2_dat_in, output reg [1:0] ps2_clk_low = 0, output reg [1:0] ps2_dat_low = 0,
	input [55:0] keyb_matrix, input [5:0] joy_l, input [5:0] joy_r, input [2:0] buttons, input [23:0] joy_raw,
	output reg uart_tx = 1, output reg [7:0] post_code = 0, output trap, output reg [7:0] misc = 0,
	output reg [15:0] video_cfg = 0, output reg [31:0] core_cfg = 0,
	input [31:0] core_status, input [31:0] core_status2, input [31:0] core_status3,
	output reg dl_req_t = 0, input dl_ack_t, output reg dl_rd = 0, output reg [20:0] dl_addr = 0, output reg [15:0] dl_data = 0,
	input [15:0] dl_q, output reg [17:0] dl_last = 0, output reg [31:0] core_cfg2 = 1,
	output reg [10:0] key = 0,
	input [3:0] blk_rd, input [3:0] blk_wr, input [127:0] blk_lba, output reg [3:0] blk_ack = 0, output reg [31:0] blk_res = 0,
	output reg [8:0] buff_addr = 0, output reg [7:0] buff_dout = 0, output reg buff_wr = 0, input [31:0] buff_din,
	output reg [3:0] img_mounted = 0, output reg [31:0] img_size = 0, output reg img_readonly = 0
);
assign trap = 0;
reg [31:0] res [0:360*32-1];             // drive A's 180 tracks, then drive B's
reg [31:0] ids [0:360*32-1];
reg  [7:0] dat [0:360*32*256-1];
integer cfg, tape, reads = 0, writes = 0, misses = 0;
string disk, diskb;
initial begin
	for (i = 0; i < 360*32; i = i + 1) begin res[i] = 0; ids[i] = 0; end
	if (!$value$plusargs("cfg=%h", cfg)) cfg = 1;
	repeat (200) @(posedge clk);
	core_cfg <= cfg & ~1;
	if ($value$plusargs("disk=%s", disk)) begin
		$readmemh({disk, ".res"}, res); $readmemh({disk, ".ids"}, ids); $readmemh({disk, ".dat"}, dat);
		img_size <= 32'd400000; @(posedge clk); img_mounted <= 1; @(posedge clk); img_mounted <= 0;
		repeat (10) @(posedge clk);
	end
	if ($value$plusargs("diskb=%s", diskb)) begin
		$readmemh({diskb, ".res"}, res, 180*32); $readmemh({diskb, ".ids"}, ids, 180*32); $readmemh({diskb, ".dat"}, dat, 180*32*256);
		img_size <= 32'd400000; @(posedge clk); img_mounted <= 2; @(posedge clk); img_mounted <= 0;
		repeat (10) @(posedge clk);
	end
	core_cfg <= cfg | 1;
	if ($value$plusargs("tape=%d", tape)) begin
		repeat (70000) @(posedge clk);
		dl_last <= tape - 1; core_cfg <= cfg | 1 | (1 << 15);
		repeat (1000) @(posedge clk);
		core_cfg <= cfg | 1;
	end
end
integer d, t, i, n; reg [31:0] lba;
always @(posedge clk) if (|blk_rd || |blk_wr) begin
	d = (blk_rd[0] | blk_wr[0]) ? 0 : 1;
	lba = blk_lba[d * 32 +: 32];
	t = (d * 180 + lba[16] * 90 + lba[15:8]) * 32 + (lba[7:0] & 31);
	if (blk_rd[d]) begin
		repeat (6000) @(posedge clk);              // (a quarter of a millisecond)
		blk_res <= (lba[15:8] >= 90) ? 0 : lba[18] ? ids[(d * 180 + lba[16] * 90 + lba[15:8]) * 32 + (lba[7:0] % 17)] : lba[7:0] > 31 ? 0 : res[t];
		@(posedge clk); blk_ack[d] <= 1; buff_addr <= 0;
		reads = reads + 1;
		if (!blk_res[31]) misses = misses + 1;
		if (reads <= 40 || !blk_res[31]) $display("%0t disk %0d read t%0d s%0d r%0d%s: %08x", $time / 1000000, d, lba[15:8], lba[16], lba[7:0], lba[18] ? " (id)" : "", blk_res);
		if (blk_res[31] && !lba[18]) for (i = 0; i < 256; i = i + 1) begin
			buff_dout <= dat[t * 256 + i]; buff_addr <= i; buff_wr <= 1; @(posedge clk); buff_wr <= 0; repeat (3) @(posedge clk);
		end
		else repeat (100) @(posedge clk);
	end
	else begin
		repeat (3000) @(posedge clk);
		blk_ack[d] <= 1; n = 0;
		for (i = 0; i < 256; i = i + 1) begin
			buff_addr <= i; repeat (4) @(posedge clk);
			if (dat[t * 256 + i] !== buff_din[d * 8 +: 8]) n = n + 1;
			dat[t * 256 + i] = buff_din[d * 8 +: 8];
		end
		writes = writes + 1;
		$display("%0t disk %0d write t%0d s%0d r%0d: %0d bytes changed", $time / 1000000, d, lba[15:8], lba[16], lba[7:0], n);
	end
	blk_ack <= 0;
	repeat (200) @(posedge clk);
end
endmodule