// NEXTOric xsim bench: next/oricnext_core.v with a model of the SRAM, the
// Oric's text screen printed as it changes, and the last frame as a PPM.
//   +rom=<hex> +cfg=<hex> +frames=<n> [+tapehex=<hex> +tape=<bytes>] [+disk=<name>]
//   [+keys=<hex>: PS/2 codes typed from frame +keyat=]
//   [+savetape: a blank tape is in, and what is saved goes on it, as fw/tape.c
//   does it (all the bytes to <out>.sav too); with +check, a mksave.py ROM]
`timescale 1ns/1ps
module tb;
reg clk_sys = 0, clk_mem = 0, reset = 1;
integer st = 0;
initial forever begin
	#5.208 clk_mem = ~clk_mem;
	if (clk_mem) begin if (st % 4 == 0) clk_sys = 1; if (st % 4 == 2) clk_sys = 0; st = st + 1; end
end
initial #3000 reset = 0;
wire [20:0] a; wire [15:0] dq_o, dq_oe; reg [15:0] dq_i = 0; wire oe_n, we_n, ub_n, lb_n;
reg [15:0] mem [0:(1<<20)-1];
always @* dq_i = (!oe_n && we_n) ? mem[a[19:0]] : 16'hDEAD;
always @(posedge we_n) begin if (!lb_n) mem[a[19:0]][7:0] = dq_o[7:0]; if (!ub_n) mem[a[19:0]][15:8] = dq_o[15:8]; end
wire pe, hb, vb; wire [2:0] rgb;
oricnext_core dut (
	.clk_sys(clk_sys), .clk_mem(clk_mem), .reset(reset),
	.sram_a(a), .sram_dout(dq_o), .sram_dout_en(dq_oe), .sram_din(dq_i), .sram_ce_n(), .sram_oe_n(oe_n), .sram_we_n(we_n), .sram_ub_n(ub_n), .sram_lb_n(lb_n),
	.sd_cs_n(), .sd_cs1_n(), .sd_sclk(), .sd_mosi(), .sd_miso(1'b1),
	.ps2_clk_in(2'b11), .ps2_dat_in(2'b11), .ps2_clk_low(), .ps2_dat_low(),
	.keyb_row_n(), .keyb_col_n(7'h7F), .joy_pins(6'h3F), .joy_sel(), .buttons_n(3'b111), .uart_tx(),
	.vid_pix_en(pe), .vid_rgb(rgb), .vid_hblank(hb), .vid_vblank(vb), .io_osd(), .io_strobe(), .io_din(), .vid_lines(9'd312),
	.audio_l(), .audio_r(), .pcm_l(), .pcm_r(), .pcm_ce(), .misc(), .video_cfg());
string rom, tapehex, out;
integer frames, fn = 0, x = 0, y = 0, i, j, f, sum, osum = 0, keyat;
reg hb_d = 1, vb_d = 1; reg [2:0] fr [0:255][0:255];
reg [255:0] line;
reg [7:0] keys [0:63]; string keyf;
initial begin
	for (i = 0; i < (1<<20); i = i + 1) mem[i] = 0;
	if ($value$plusargs("tapehex=%s", tapehex)) $readmemh(tapehex, mem, 0);
	if (!$value$plusargs("rom=%s", rom)) rom = "roms.hex"; $readmemh(rom, mem, 'h20000);
	if (!$value$plusargs("frames=%d", frames)) frames = 100;
	if (!$value$plusargs("out=%s", out)) out = "frame.ppm";
end
// the keys: each pressed for 3 frames, then let go for 3
initial if ($value$plusargs("keys=%s", keyf)) begin
	for (j = 0; j < 64; j = j + 1) keys[j] = 0;
	$readmemh(keyf, keys);
	if (!$value$plusargs("keyat=%d", keyat)) keyat = 100;
	wait (fn == keyat);
	for (j = 0; j < 64 && keys[j] != 0; j = j + 1) begin
		if (keys[j] == 8'hFF) repeat (50) @(posedge vb);         // (a pause; FE and FD: Shift down and up)
		else if (keys[j] >= 8'hFD) begin dut.soc.key = {~dut.soc.key[10], keys[j][1], 1'b0, 8'h12}; repeat (3) @(posedge vb); end
		else begin
			dut.soc.key = {~dut.soc.key[10], 2'b10, keys[j]}; repeat (3) @(posedge vb);
			dut.soc.key = {~dut.soc.key[10], 2'b00, keys[j]}; repeat (3) @(posedge vb);
		end
	end
end
// the firmware's part in saving
integer tlen = 0, tail = 0, cnt, sf, q, bad; reg lead; reg [7:0] sb; string sname;
task tape_end_set(input integer last, input integer how);       // (how: 24 grow, 5 no autorun)
	begin
		dut.soc.dl_last = last;
		dut.soc.core_cfg[how] = 1; repeat (4) @(posedge clk_sys);
		dut.soc.core_cfg[15] = 1; repeat (200) @(posedge clk_sys);
		dut.soc.core_cfg[15] = 0; repeat (200) @(posedge clk_sys);
		if (how == 24) dut.soc.core_cfg[how] = 0;
	end
endtask
initial if ($test$plusargs("savetape")) begin
	if (!$value$plusargs("out=%s", sname)) sname = "frame";
	sf = $fopen({sname, ".sav"}, "w");
	#1000000 tape_end_set(0, 5);
	forever begin
		repeat (2000) @(posedge clk_sys);
		cnt = dut.core_status3[17:0];
		if (cnt != tail && !dut.core_status[11]) begin
			$display("%0t saved %0d bytes (%0d on the tape before)", $time / 1000000, cnt - tail, tlen);
			lead = 1; q = 0;
			for (; tail < cnt; tail = tail + 1) begin
				sb = tail & 1 ? mem['h80000 + tail / 2][15:8] : mem['h80000 + tail / 2][7:0];
				$fwrite(sf, "%02x\n", sb);
				if (sb != 8'h16) lead = 0;
				q = q + 1;
				if (!lead || q <= 8) begin
					if (tlen & 1) mem[tlen / 2][15:8] = sb; else mem[tlen / 2][7:0] = sb;
					tlen = tlen + 1;
				end
			end
			$fflush(sf);
			tape_end_set(tlen - 1, 24);
		end
	end
end
initial if ($test$plusargs("check")) begin
	wait (dut.reset_o == 0 && dut.ram.mem['h610] == 8'hAA);
	bad = 0;
	for (q = 0; q < 64; q = q + 1) begin
		if (dut.ram.mem['h700 + q] !== (q ^ 8'h5A)) bad = bad + 1;
		if (dut.ram.mem['h740 + q] !== (q ^ 8'hA5)) bad = bad + 1;
	end
	$display("CHECK names %c %c, %0d bytes wrong, tape %0d bytes, frame %0d: %s", dut.ram.mem['h680], dut.ram.mem['h681], bad, tlen, fn, bad ? "FAILED" : "PASSED");
	$finish;
end
// (real time: most of the leader the cassette repeats, and its pauses, cut)
always @(posedge clk_sys) if ($test$plusargs("check")) begin
	if (dut.cassette.sync_count == 9'd4) dut.cassette.sync_count = 9'd490;
	if (dut.cassette.wait_counter > 24'd240000) dut.cassette.wait_counter = 24'd240000;
end
task show;
	integer r, c; reg [7:0] ch; string s;
	begin
		$display("---- frame %0d, PC %04x", fn, dut.oricatmos.cpu_ad);
		for (r = 0; r < 28; r = r + 1) begin
			s = "";
			for (c = 0; c < 40; c = c + 1) begin ch = dut.ram.mem['hBB80 + r * 40 + c] & 8'h7F; s = {s, string'((ch < 32 || ch == 127) ? 8'h20 : ch)}; end
			for (c = 39; c >= 0 && s.getc(c) == 8'h20; c = c - 1) ;
			if (c >= 0) $display("%2d|%s", r, s.substr(0, c));
		end
	end
endtask
always @(posedge clk_sys) if (pe) begin
	hb_d <= hb; vb_d <= vb;
	if (!hb && !vb) begin if (x < 256 && y < 256) fr[y][x] <= rgb; x <= x + 1; end else x <= 0;
	if (!hb_d && hb && !vb) y <= y + 1;
	if (vb_d && !vb) y <= 0;
	if (!vb_d && vb) begin
		fn = fn + 1;
		sum = 0; for (i = 'hBB80; i < 'hBFE0; i = i + 1) sum = sum * 31 + dut.ram.mem[i];
		if (fn % 10 == 0) begin if (sum != osum) show; else $display("frame %0d pc %04x reads %0d writes %0d", fn, dut.oricatmos.cpu_ad, dut.soc.reads, dut.soc.writes); osum = sum; end
		if (fn == frames) begin
			show;
			f = $fopen(out, "w"); $fwrite(f, "P3\n240 224\n1\n");
			for (i = 0; i < 224; i = i + 1) for (j = 0; j < 240; j = j + 1) $fwrite(f, "%0d %0d %0d\n", fr[i][j][2], fr[i][j][1], fr[i][j][0]);
			$fclose(f);
			f = $fopen({out, ".ram"}, "w"); for (i = 0; i < 65536; i = i + 1) $fwrite(f, "%02x\n", dut.ram.mem[i]); $fclose(f);
			$display("done: %0d reads, %0d misses, %0d writes", dut.soc.reads, dut.soc.misses, dut.soc.writes);
			$finish;
		end
	end
end
endmodule