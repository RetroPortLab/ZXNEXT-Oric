// NEXTOric video: the Oric's 240 x 224 picture to 1280x720p or 720x480p
// 60 Hz for HDMI and VGA, or 15 kHz RGB (240p, 60 Hz) for VGA, with the OSD.
// (NEXTMacPlus's video_mac.v, made over for the Oric's eight colours.)
//
// The Oric's raster (15.6 kHz, 50 Hz; 60 Hz when a program asks the ULA for
// it) has nothing in common with an HDMI mode, so its picture goes into a
// frame buffer: 256 x 256 places of 3-bit colour in block RAM (6 tiles), of
// which 240 x 224 are used, written as the ULA draws it and read by the
// output.  At 50 Hz in and 60 Hz out, one frame in six is shown twice: the
// small judder of any 50 Hz machine on a 60 Hz screen.
//
// 720p: each Oric pixel 3 x 3 (720 x 672, "sharp") or 4 x 3 (960 x 672,
//       about the shape a PAL television gives it), in the middle of
//       1280 x 720.  Scanlines darken the third line of each three.
// 480p: 2 x 2, 480 x 448 in the middle of 720 x 480 (VGA works in this mode).
// 15 kHz RGB: 240 progressive lines at 15.7 kHz, 60 Hz (the 480p clock, two
//       clocks a 13.5 MHz pixel), each Oric pixel five clocks wide; HDMI
//       then keeps the 480p picture, without the menu.  The frame buffer's
//       first port (the Oric's writing side, which writes one clock in four)
//       reads the line each 15 kHz line needs into a line buffer, one line
//       ahead.
//
// video_cfg (control CPU register 0x1B): [1:0] scanlines (720p), [3] 4:3
// (720p), [14] 720p
//
// GPL-3.0

module video_oric
(
	// Oric side (clk_sys)
	input         clk_sys,
	input         pix_en,       // one Oric pixel (6 MHz)
	input   [2:0] rgb_in,       // {R, G, B}
	input         hblank,
	input         vblank,
	input  [15:0] pcm_l,
	input  [15:0] pcm_r,
	input         pcm_ce,

	// options (any clock, quasi-static)
	input   [1:0] scanlines,    // 0 off, 1 25 %, 2 50 %, 3 75 %
	input         aspect43,     // 720p: 4 x 3 pixels instead of 3 x 3
	input         dvi_mode,
	input         mode720,      // HDMI as 1280x720p (clk_vid then 74.25 MHz) instead of 720x480p
	input         rgb15k,       // VGA as 15 kHz RGB (not with mode720: clk_vid is 27 MHz)

	// OSD (clk_sys port, from the control CPU)
	input         io_osd,
	input         io_strobe,
	input  [15:0] io_din,

	// clk_vid: the output pixel clock, 27 MHz or 74.25 MHz (720p); clk_x5
	// five times it
	input         clk_vid,
	input         clk_x5,
	input         rst,

	output reg [7:0] vga_r, vga_g, vga_b,
	output reg    vga_hs, vga_vs,

	output  [3:0] tmds_p,
	output  [3:0] tmds_n,

	output reg [8:0] dbg_lines = 0    // the Oric's picture lines a frame (224), for the menu
);

// ------------------------------------------------------------------ frame buffer
(* ram_style = "block", no_rw_check *) reg [2:0] fb [0:65535];

// writing (clk_sys): each line's pixels at {row, x}; rows counted from the
// end of the vertical blank
reg  [7:0] wx = 0, wy = 0;
reg  [8:0] rows = 0;
reg        de_d = 0, vb_d = 1;
wire       de_in = ~hblank & ~vblank;
always @(posedge clk_sys) if (pix_en) begin
	de_d <= de_in;
	vb_d <= vblank;
	wx   <= de_in ? wx + 1'd1 : 8'd0;
	if (de_d && !de_in) begin wy <= wy + 1'd1; rows <= rows + 1'd1; end
	if (vb_d && !vblank) begin wy <= 0; dbg_lines <= rows; rows <= 0; end
end

// the 15 kHz line buffer's filling (below) reads on this port when the
// Oric isn't writing (a read only when not writing: the block RAMs'
// NO_CHANGE mode, as NEXTMacPlus 0.7.10)
wire        fb_we = pix_en && de_in;
wire [15:0] fb_ra;
wire [15:0] fb_aa = fb_we ? {wy, wx} : fb_ra;
reg   [2:0] fb_qa = 0;
always @(posedge clk_sys) begin
	if (fb_we) fb[fb_aa] <= rgb_in;
	else fb_qa <= fb[fb_aa];
end

// ------------------------------------------------------------------ output timing (clk_vid)
reg        m720 = 0, a43 = 0;
reg  [1:0] m720_s = 0, a43_s = 0;
wire [10:0] H_ACT = m720 ? 11'd1280 : 11'd720;
wire [10:0] H_SS  = m720 ? 11'd1390 : 11'd736;
wire [10:0] H_SE  = m720 ? 11'd1430 : 11'd798;
wire [10:0] H_TOT = m720 ? 11'd1650 : 11'd858;
wire  [9:0] V_ACT = m720 ? 10'd720  : 10'd480;
wire  [9:0] V_SS  = m720 ? 10'd725  : 10'd489;
wire  [9:0] V_SE  = m720 ? 10'd730  : 10'd495;
wire  [9:0] V_TOT = m720 ? 10'd750  : 10'd525;
// the picture: 720p 960 x 672 from (160, 24) or 720 x 672 from (280, 24);
// 480p 480 x 448 from (120, 16)
wire [10:0] X0 = m720 ? (a43 ? 11'd160 : 11'd280) : 11'd120;
wire [10:0] XW = m720 ? (a43 ? 11'd960 : 11'd720) : 11'd480;
wire  [9:0] Y0 = m720 ? 10'd24 : 10'd16;
wire  [9:0] YH = m720 ? 10'd672 : 10'd448;
wire  [2:0] HN = m720 ? (a43 ? 3'd4 : 3'd3) : 3'd2;   // clocks an Oric pixel
wire  [1:0] VN = m720 ? 2'd3 : 2'd2;                   // lines an Oric line

reg [10:0] h = 0;
reg  [9:0] v = 0;
always @(posedge clk_vid) begin
	m720_s <= {m720_s[0], mode720}; m720 <= m720_s[1];
	a43_s  <= {a43_s[0], aspect43}; a43  <= a43_s[1];
	if (h == H_TOT - 1'd1) begin
		h <= 0;
		v <= (v == V_TOT - 1'd1) ? 10'd0 : v + 1'd1;
	end
	else h <= h + 1'd1;
end

// the source pixel: counted along, sx every HN clocks, sy every VN lines
reg  [7:0] sx = 0, sy = 0;
reg  [2:0] hs_n = 0;
reg  [1:0] vs_n = 0;
always @(posedge clk_vid) begin
	if (h == X0 - 1'd1) begin sx <= 0; hs_n <= 0; end
	else if (hs_n == HN - 1'd1) begin hs_n <= 0; sx <= sx + 1'd1; end
	else hs_n <= hs_n + 1'd1;
	if (h == H_TOT - 1'd1) begin
		if (v == Y0 - 1'd1) begin sy <= 0; vs_n <= 0; end
		else if (vs_n == VN - 1'd1) begin vs_n <= 0; sy <= sy + 1'd1; end
		else vs_n <= vs_n + 1'd1;
	end
end

// stage 0: the frame buffer's colour; stage 1: the 24-bit colour
wire        in_pic = (h >= X0) && (h < X0 + XW) && (v >= Y0) && (v < Y0 + YH);
reg   [2:0] q = 0;
reg         pic0 = 0, pic1 = 0, de0 = 0, de1 = 0, hs0 = 0, hs1 = 0, vs0 = 0, vs1 = 0, dark0 = 0, dark1 = 0;
always @(posedge clk_vid) begin
	q     <= fb[{sy, sx}];
	pic0  <= in_pic;
	de0   <= (h < H_ACT) && (v < V_ACT);
	hs0   <= (h >= H_SS) && (h < H_SE);
	// (CEA-861: the vsync edges coincide with an hsync's leading edge)
	if (h == H_SS) vs0 <= (v >= V_SS) && (v < V_SE);
	dark0 <= m720 && vs_n == 2'd2;
	pic1 <= pic0; de1 <= de0; hs1 <= hs0; vs1 <= vs0; dark1 <= dark0;
end

reg [1:0] sl_s = 0;
always @(posedge clk_vid) sl_s <= scanlines;
function [7:0] dim(input [7:0] c, input [1:0] s);
	case (s)
		2'd1: dim = c - {2'b00, c[7:2]};
		2'd2: dim = {1'b0, c[7:1]};
		2'd3: dim = {2'b00, c[7:2]};
		default: dim = c;
	endcase
endfunction
function [23:0] colour(input [2:0] c);
	colour = {{8{c[2]}}, {8{c[1]}}, {8{c[0]}}};
endfunction
wire [23:0] c = colour(q);
reg  [23:0] rgb1 = 0;
reg         de2_ = 0, hs2_ = 0, vs2_ = 0;
always @(posedge clk_vid) begin
	rgb1 <= !(de1 && pic1) ? 24'd0 : dark1 ? {dim(c[23:16], sl_s), dim(c[15:8], sl_s), dim(c[7:0], sl_s)} : c;
	de2_ <= de1; hs2_ <= hs1; vs2_ <= vs1;
end

// ------------------------------------------------------------------ 15 kHz RGB
// timing (clk_vid, 27 MHz in this mode): 1716 clocks a line, 262 lines, not
// interlaced; the picture at lines 8..231, clocks 120..1319 (five a pixel)
reg        sel15 = 0, lcb = 0;
reg  [1:0] sel15_s = 0;
reg [10:0] h15 = 0;
reg  [8:0] v15 = 0;
// the line buffer request for the next line: its Oric row (line - 8)
wire [8:0] nl = (v15 == 9'd261) ? 9'd0 : v15 + 1'd1;
reg        rq_t = 0, rq_buf = 0;
reg  [8:0] rq_row = 0;
always @(posedge clk_vid) begin
	sel15_s <= {sel15_s[0], rgb15k & ~mode720}; sel15 <= sel15_s[1];
	if (h15 >= 11'd1715) begin
		h15 <= 0;
		v15 <= (v15 == 9'd261) ? 9'd0 : v15 + 1'd1;
	end
	else h15 <= h15 + 1'd1;
	// at a line's start: show the buffer just filled, fill the other with
	// the next line's Oric row
	if (h15 == 0) begin
		lcb    <= ~lcb;
		rq_buf <= lcb;
		rq_row <= nl - 9'd8;
		rq_t   <= ~rq_t;
	end
end

// filling (clk_sys): the request's 240 pixels, in the clocks the Oric
// leaves free (at least 3 in 4)
reg  [2:0] rq_s = 0;
reg        f_busy = 0, f_buf = 0;
reg  [7:0] f_row = 0, f_x = 0;
reg        rd_v = 0;
reg  [7:0] rd_x = 0;
(* ram_style = "distributed" *) reg [2:0] lb [0:511];
assign fb_ra = {f_row, f_x};
always @(posedge clk_sys) begin
	rq_s <= {rq_s[1:0], rq_t};
	rd_v <= 0;
	if (rq_s[2] != rq_s[1]) begin
		f_busy <= 1; f_buf <= rq_buf; f_row <= rq_row[7:0]; f_x <= 0;
	end
	else if (f_busy && !fb_we) begin
		// a read now: fb_qa has it next clock
		rd_v <= 1; rd_x <= f_x;
		f_x <= f_x + 1'd1;
		if (f_x == 8'd239) f_busy <= 0;
	end
	if (rd_v) lb[{f_buf, rd_x}] <= fb_qa;
end

// showing
reg  [7:0] x15 = 0;
reg  [2:0] n15 = 0;
always @(posedge clk_vid) begin
	if (h15 == 11'd119) begin x15 <= 0; n15 <= 0; end
	else if (n15 == 3'd4) begin n15 <= 0; x15 <= x15 + 1'd1; end
	else n15 <= n15 + 1'd1;
end
reg   [2:0] lq = 0;
reg         p15_0 = 0, p15_1 = 0, de15_0 = 0, de15_1 = 0, hs15_0 = 0, hs15_1 = 0, vs15_0 = 0, vs15_1 = 0;
reg  [23:0] rgb15 = 0;
reg         de15 = 0, hs15 = 0, vs15 = 0;
always @(posedge clk_vid) begin
	lq     <= lb[{lcb, x15}];
	p15_0  <= (h15 >= 11'd120) && (h15 < 11'd1320) && (v15 >= 9'd8) && (v15 < 9'd232);
	de15_0 <= (h15 < 11'd1440) && (v15 < 9'd240);
	hs15_0 <= (h15 >= 11'd1478) && (h15 < 11'd1602);
	if (h15 == 11'd1478) vs15_0 <= (v15 >= 9'd244) && (v15 < 9'd247);
	p15_1 <= p15_0; de15_1 <= de15_0; hs15_1 <= hs15_0; vs15_1 <= vs15_0;
	// (black outside the picture: a TV takes its black level from the back porch)
	rgb15 <= !(de15_1 && p15_1) ? 24'd0 : colour(lq);
	de15 <= de15_1; hs15 <= hs15_1; vs15 <= vs15_1;
end

// the menu's input: the HDMI/VGA picture, or the 15 kHz one
reg  [23:0] rgb_o = 0;
reg         de_o = 0, hs_o = 0, vs_o = 0;
always @(posedge clk_vid) begin
	rgb_o <= sel15 ? rgb15 : rgb1;
	de_o  <= sel15 ? de15  : de2_;
	hs_o  <= sel15 ? hs15  : hs2_;
	vs_o  <= sel15 ? vs15  : vs2_;
end

// ------------------------------------------------------------------ OSD
wire [23:0] rgb2;
wire        de2, hs2, vs2;
osd osd
(
	.clk_sys   (clk_sys),
	.io_osd    (io_osd),
	.io_strobe (io_strobe),
	.io_din    (io_din),
	.clk_video (clk_vid),
	.din       (rgb_o),
	.de_in     (de_o),
	.vs_in     (vs_o),
	.hs_in     (hs_o),
	.dout      (rgb2),
	.de_out    (de2),
	.vs_out    (vs2),
	.hs_out    (hs2),
	.osd_status()
);

// VGA: the 480p signal, syncs negative; or 15 kHz RGB with composite sync
// on HSYNC (inverted in the vsync, so its serrations keep the line timing)
// and VSYNC high, as the Next does in RGB mode.  In 720p mode the VGA
// connector is off (the Next's VGA DAC path is made for clocks around 27 MHz).
always @(posedge clk_vid) begin
	{vga_r, vga_g, vga_b} <= (de2 && !m720) ? rgb2 : 24'd0;
	vga_hs <= m720 ? 1'b1 : sel15 ? ~(hs2 ^ vs2) : ~hs2;
	vga_vs <= (m720 | sel15) ? 1'b1 : ~vs2;
end

// ------------------------------------------------------------------ audio into clk_vid
reg        smp_t = 0;
reg [31:0] smp = 0;
always @(posedge clk_sys) if (pcm_ce) begin smp <= {pcm_l, pcm_r}; smp_t <= ~smp_t; end

reg  [2:0] smp_s = 0;
reg [31:0] smp_pix = 0;
always @(posedge clk_vid) begin
	smp_s <= {smp_s[1:0], smp_t};
	if (smp_s[2] ^ smp_s[1]) smp_pix <= smp;
end

// 48 kHz from 27.000 MHz: add 16, wrap at 9000; from 74.250 MHz (720p):
// wrap at 24750 (both exactly 48000 Hz)
reg [14:0] acc = 0;
reg        audio_ce = 0;
wire [14:0] acc_wrap = m720 ? 15'd24750 : 15'd9000;
always @(posedge clk_vid) begin
	audio_ce <= 0;
	if (acc >= acc_wrap - 15'd16) begin acc <= acc + 15'd16 - acc_wrap; audio_ce <= 1; end
	else acc <= acc + 15'd16;
end

// ------------------------------------------------------------------ TMDS
reg [3:0] rst_pix = 4'hF;
reg       m720_q = 0;
always @(posedge clk_vid or posedge rst)
	if (rst) begin rst_pix <= 4'hF; m720_q <= 0; end
	else begin
		m720_q <= m720;
		// a change of mode resets the transmitter and the serialisers too
		rst_pix <= (m720_q != m720) ? 4'hF : {rst_pix[2:0], 1'b0};
	end

reg [23:0] h_rgb = 0;
reg        h_de = 0, h_hs = 0, h_vs = 0;
always @(posedge clk_vid) begin
	// (15 kHz mode: HDMI keeps the 480p picture, without the menu)
	h_rgb <= sel15 ? (de2_ ? rgb1 : 24'd0) : de2 ? rgb2 : 24'd0;
	h_de  <= sel15 ? de2_ : de2;
	// (wire level: 480p syncs negative, 720p positive)
	h_hs  <= m720 ? hs2 : sel15 ? ~hs2_ : ~hs2;
	h_vs  <= m720 ? vs2 : sel15 ? ~vs2_ : ~vs2;
end

wire [9:0] tmds0, tmds1, tmds2;
// (VIDEO_RATE sizes the audio clock counter: the faster of the two)
hdmi_tx #(.VIDEO_RATE(74.25E6), .VIDEO_RATE_HZ(74250000), .AUDIO_RATE(48000), .VIC(2)) tx
(
	.clk     (clk_vid),
	.vic     (m720 ? 7'd4 : 7'd2),
	.reset   (rst_pix[3]),
	.rgb_in  (h_rgb),
	.de_in   (h_de),
	.hs_in   (h_hs),
	.vs_in   (h_vs),
	.audio_ce(audio_ce),
	.audio_l (smp_pix[31:16]),
	.audio_r (smp_pix[15:0]),
	.dvi_mode(dvi_mode),
	.tmds0   (tmds0),
	.tmds1   (tmds1),
	.tmds2   (tmds2)
);

// serialiser: NEXTMacPlus's (NEXTMegaCD's, SNESNext 0.29's), the Next
// core's own scheme: the 5x clock shifts two bits a clock into ODDRs.  A
// change between 480p and 720p takes the signal away (and the HDMI sound
// with it) for 2.3 s, so a monitor settled on one mode looks again (a KOORUI
// otherwise stays black); the word is taken into the shift register at a
// fixed place, three fast clocks after the pixel clock's edge.
reg  [1:0] mq_s = 0;
reg        mq_q = 0, mute = 0;
reg [26:0] mute_c = 0;
always @(posedge clk_sys) begin
	mq_s <= {mq_s[0], mode720};
	mq_q <= mq_s[1];
	if (mq_q != mq_s[1]) begin mute <= 1; mute_c <= 0; end
	else if (mute) begin mute_c <= mute_c + 1'd1; if (mute_c == 27'd55200000) mute <= 0; end   // 2.3 s at 24 MHz
end
reg ph_t = 0;
always @(posedge clk_vid) ph_t <= ~ph_t;
`ifndef SIM
(* ASYNC_REG = "TRUE" *) reg [1:0] mute_x = 0;
always @(posedge clk_x5) mute_x <= {mute_x[0], mute};
reg       ph_a = 0, ph_b = 0;
reg [2:0] mod5 = 0;
reg [9:0] sh_r = 0, sh_g = 0, sh_b = 0, sh_c = 0;
always @(posedge clk_x5) begin
	ph_a <= ph_t;
	ph_b <= ph_a;
	if (mod5[2]) begin
		mod5 <= 0;
		sh_r <= mute_x[1] ? 10'd0 : tmds2;
		sh_g <= mute_x[1] ? 10'd0 : tmds1;
		sh_b <= mute_x[1] ? 10'd0 : tmds0;
		sh_c <= mute_x[1] ? 10'd0 : 10'b0000011111;
	end
	else begin
		mod5 <= mod5 + 1'd1;
		sh_r <= {2'b00, sh_r[9:2]};
		sh_g <= {2'b00, sh_g[9:2]};
		sh_b <= {2'b00, sh_b[9:2]};
		sh_c <= {2'b00, sh_c[9:2]};
	end
	if (ph_a != ph_b) mod5 <= 3'd4;      // two clocks after the pixel clock's edge: the word is taken on the next
end

wire [1:0] bits [0:3];
assign bits[0] = sh_b[1:0];
assign bits[1] = sh_g[1:0];
assign bits[2] = sh_r[1:0];
assign bits[3] = sh_c[1:0];

genvar i;
generate for (i = 0; i < 4; i = i + 1) begin : ser
	wire qq;
	ODDR #(.DDR_CLK_EDGE("SAME_EDGE"), .INIT(1'b0), .SRTYPE("ASYNC")) oddr
		(.Q(qq), .C(clk_x5), .CE(1'b1), .D1(bits[i][0]), .D2(bits[i][1]), .R(1'b0), .S(1'b0));
	OBUFDS #(.IOSTANDARD("TMDS_33")) obuf (.I(qq), .O(tmds_p[i]), .OB(tmds_n[i]));
end endgenerate
`else
assign tmds_p = 4'd0;
assign tmds_n = 4'hF;
`endif

endmodule
