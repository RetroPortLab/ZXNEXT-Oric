`timescale 1ns/1ps
module tbv;
reg clk_sys = 0, clk_vid = 0;
always #20.833 clk_sys = ~clk_sys;
always #18.518 clk_vid = ~clk_vid;     // 27 MHz
// an Oric-like raster: 64 us lines (1536 clocks), 240 pixels (one every 4
// clocks) from clock 100, 312 lines, 224 visible
integer hc = 0, vc = 0;
reg pix_en = 0, hb = 1, vb = 1; reg [2:0] rgb = 0;
always @(posedge clk_sys) begin
	hc <= (hc == 1535) ? 0 : hc + 1;
	if (hc == 1535) vc <= (vc == 311) ? 0 : vc + 1;
	pix_en <= (hc % 4) == 0;
	hb <= !(hc >= 100 && hc < 100 + 960);
	vb <= !(vc < 224);
	rgb <= (((hc - 100) / 4) ^ vc) & 7;
end
wire [7:0] r, g, b; wire hs, vs;
video_oric v(.clk_sys(clk_sys), .pix_en(pix_en), .rgb_in(rgb), .hblank(hb), .vblank(vb), .pcm_l(16'd0), .pcm_r(16'd0), .pcm_ce(1'b0),
 .scanlines(2'd0), .aspect43(1'b0), .dvi_mode(1'b0), .mode720(1'b0), .rgb15k(1'b0), .io_osd(1'b0), .io_strobe(1'b0), .io_din(16'd0),
 .clk_vid(clk_vid), .clk_x5(1'b0), .rst(1'b0), .vga_r(r), .vga_g(g), .vga_b(b), .vga_hs(hs), .vga_vs(vs), .tmds_p(), .tmds_n(), .dbg_lines());
// capture one frame from the OSD's output (de2, rgb2), after the 8th vsync
integer x = 0, y = 0, nvs = 0, f; reg de_d = 0, vs_d = 0;
reg [2:0] img [0:719][0:1279];
integer i, j;
always @(posedge clk_vid) begin
	de_d <= v.de2; vs_d <= v.vs2;
	if (!vs_d && v.vs2) begin nvs = nvs + 1; y = 0; end
	if (v.de2) begin if (nvs == 8) img[y][x] = {v.rgb2[23], v.rgb2[15], v.rgb2[7]}; x = x + 1; end
	if (de_d && !v.de2) begin x = 0; y = y + 1; end
	if (nvs == 9) begin
		f = $fopen(`OUT, "w"); $fwrite(f, "P3\n%0d %0d\n1\n", `W, `H);
		for (i = 0; i < `H; i = i + 1) for (j = 0; j < `W; j = j + 1) $fwrite(f, "%0d %0d %0d\n", img[i][j][2], img[i][j][1], img[i][j][0]);
		$fclose(f); $finish;
	end
end
endmodule
