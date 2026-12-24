// NEXTOric core: MiSTer's Oric (Oric-1 and Oric Atmos by rampa; MiSTer port
// by Sorgelig; tape, snapshot and save state work by the Oric_MiSTer
// team) with the Next's I/O.  Oric.sv's emu module, made over for the Next:
// the same Oric, wired the same way, with these differences:
//
//   - the BASIC ROMs (Atmos, Oric-1, Pravetz 8D) are in the SRAM, loaded by
//     the firmware from the SD card, and read at the CPU's address in a
//     spare slot of the SRAM's sequencer (oricatmos.vhd's ROM entities are
//     gone; the Microdisc's ROM stays in block RAM).  No loadable BIOS.
//   - the 192 KB file cache (tapes and snapshots) is in the SRAM, read and
//     written once in every clock with the block RAM's timing (below)
//   - the save state slots are in the SRAM too, in place of MiSTer's DDR3
//     (the firmware keeps them on the SD card)
//   - MiSTer's ARM side (hps_io: the OSD's settings, the file downloads,
//     the disk images' blocks, the keyboard) is the control CPU,
//     host_soc.v, and its firmware (fw/)
//   - no tape input from a real cassette (MiSTer's ADC)
//
// Clock: clk_sys is MiSTer's 24 MHz (clocks_oric.v); clk_mem, four times
// it and in phase with it, runs the SRAM.
//
// core_cfg (control CPU register 0x1C):
//   [0]     run (0 holds the Oric in reset, and clears its RAM)
//   [2:1]   model: 0 Oric Atmos, 1 Oric-1, 2 Pravetz 8D (taken at reset)
//   [4:3]   tape loading: 0 fast, 1 ultra, 2 off (the real cassette signal)
//   [5]     tape autorun off
//   [6]     named CLOAD rewind off
//   [8:7]   joystick interface: 0 none, 1 PASE, 2 IJK
//   [10:9]  disk controller: 0 auto, 1 off, 2 on
//   [12:11] sound: 0 mono, 1 ABC stereo, 2 ACB stereo
//   [14:13] the tape's sound: 0 off, 1 low, 2 high
//   [15]    a file is being downloaded into the file cache
//   [16]    ... and it is a snapshot (else a tape)
//   [17]    Mega Drive pads (else Atari sticks)
//   [18]    player 1 on the right-hand port
//   [20:19] low-pass: 0 off, 1 light, 2 strong
//   [21]    the disks are write protected
//   [22]    rewind the tape (held: the firmware sets it, then clears it)
//   [23]    the joysticks held off (the menu is open)
//   [24]    with [15]: the tape in the file cache has got longer (a program
//           was saved on it): only its end changes, nothing is rewound
// core_cfg2 (register 0x2D): [7:0] the pad buttons that are Fire, a bit
//   each: B, C, Z, Y, X, A, Start, Mode; [11:8] (0.8) the directions that
//   give a key, so aren't the joystick's: right, left, down, up
//
// core_status (register 0x1D): [7:0] the save state message (MiSTer's
//   info: 1..4 saved, 5..8 restored, 9 empty), [8] toggles with each,
//   [9] a tape is loaded, [10] the disk light, [11] the cassette motor,
//   [12] the save state hot keys are allowed
// core_status2 (0x1E): [8:0] the picture's lines a frame
// core_status3 (0x28): [17:0] how many bytes the Oric's ROM has saved to tape
//   (CSAVE, STORE), counting round: the last 256 K of them are in the SRAM
//
// SRAM map (bytes; a 16-bit word holds an even byte in its low half):
//   0x000000  the file cache, 192 KB
//   0x040000  the BASIC ROMs: Atmos, Oric-1, Pravetz 8D, 16 KB each
//   0x080000  the save state slots, 128 KB each (MiSTer's 2 MB DDR slots)
//   0x100000  the bytes saved to tape, 256 KB, round and round
//
// GPL-3.0 (Oric.sv: GPL-2.0 or later)

module oricnext_core
(
	input         clk_sys,       // 24 MHz
	input         clk_mem,       // 96 MHz, in phase
	input         reset,

	// SRAM
	output reg [20:0] sram_a = 0,
	output reg [15:0] sram_dout = 0,
	(* dont_touch = "true" *)
	output reg [15:0] sram_dout_en = 0,   // (a copy for each pin: each goes in its I/O block)
	input  [15:0] sram_din,
	output        sram_ce_n,
	output reg    sram_oe_n = 1,
	output reg    sram_we_n = 1,
	output reg    sram_ub_n = 0,
	output reg    sram_lb_n = 0,

	// SD card
	output        sd_cs_n,
	output        sd_cs1_n,
	output        sd_sclk,
	output        sd_mosi,
	input         sd_miso,

	// PS/2
	input   [1:0] ps2_clk_in,
	input   [1:0] ps2_dat_in,
	output  [1:0] ps2_clk_low,
	output  [1:0] ps2_dat_low,

	// Next keyboard, joysticks, buttons
	output  [7:0] keyb_row_n,
	input   [6:0] keyb_col_n,
	input   [5:0] joy_pins,
	output        joy_sel,
	input   [2:0] buttons_n,
	output        uart_tx,

	// video (to video_oric, clk_sys)
	output        vid_pix_en,
	output  [2:0] vid_rgb,
	output        vid_hblank,
	output        vid_vblank,
	output        io_osd,
	output        io_strobe,
	output [15:0] io_din,
	input   [8:0] vid_lines,

	// audio
	output        audio_l,
	output        audio_r,
	output [15:0] pcm_l,
	output [15:0] pcm_r,
	output        pcm_ce,

	output  [7:0] misc,
	output [15:0] video_cfg
);

assign sram_ce_n = 1'b0;

// ------------------------------------------------------------------ control CPU
wire [55:0] keyb_matrix;
wire  [5:0] joy_l, joy_r, ext_l, ext_r;
wire [31:0] core_cfg, core_cfg2;
wire        soc_uart_tx;
wire  [7:0] post_code;
wire        dl_req_t;
reg         dl_ack_t = 0;
wire        dl_rd;
wire [20:0] dl_addr;
wire [15:0] dl_data;
reg  [15:0] dl_q = 0;
wire [17:0] dl_last;
wire [10:0] ps2_key;

wire [31:0] sd_lba[4];
wire  [3:0] sd_rd;
wire  [3:0] sd_wr;
wire  [3:0] sd_ack;
wire [31:0] sd_res;                    // a sector request's result (rtl/wd1793.sv)
wire  [8:0] sd_buff_addr;
wire  [7:0] sd_buff_dout;
wire  [7:0] sd_buff_din[4];
wire        sd_buff_wr;
wire  [3:0] img_mounted;
wire [31:0] img_size;
wire        img_readonly;

reg [2:0] btn_s1 = 0, btn_s2 = 0;
always @(posedge clk_sys) begin btn_s1 <= ~buttons_n; btn_s2 <= btn_s1; end

wire soc_sd_cs_n, soc_sd_card, soc_flash;
assign sd_cs_n  = soc_sd_cs_n |  soc_sd_card | soc_flash;
assign sd_cs1_n = soc_sd_cs_n | ~soc_sd_card | soc_flash;

wire [31:0] core_status, core_status2, core_status3;

localparam FW_WORDS = 14336;    // 56 KB, 14 block RAMs (fw_a.hex ... fw_n.hex)
host_soc #(
	.RAM_WORDS(FW_WORDS),
	.MS_DIV   (23999),          // 24 MHz: 24000 clocks a ms
	.UART_DIV (207),            // 208 clocks a bit: 115200 baud
	.STACK    (FW_WORDS * 4)
) soc (
	.clk          (clk_sys),
	.reset        (reset),
	.io_osd       (io_osd),
	.io_strobe    (io_strobe),
	.io_din       (io_din),
	.sd_cs_n      (soc_sd_cs_n),
	.sd_card      (soc_sd_card),
	.sd_flash     (soc_flash),
	.sd_sclk      (sd_sclk),
	.sd_mosi      (sd_mosi),
	.sd_miso      (sd_miso),
	.ps2_clk_in   (ps2_clk_in),
	.ps2_dat_in   (ps2_dat_in),
	.ps2_clk_low  (ps2_clk_low),
	.ps2_dat_low  (ps2_dat_low),
	.keyb_matrix  (keyb_matrix),
	.joy_l        (joy_l),
	.joy_r        (joy_r),
	.buttons      (btn_s2),
	.joy_raw      ({ext_r[5], ext_l[5], ext_r[4:0], joy_r, ext_l[4:0], joy_l}),
	.uart_tx      (soc_uart_tx),
	.i2c_in       (2'b11),
	.i2c_low      (),
	.post_code    (post_code),
	.trap         (),
	.misc         (misc),
	.video_cfg    (video_cfg),
	.core_cfg     (core_cfg),
	.core_status  (core_status),
	.core_status2 (core_status2),
	.core_status3 (core_status3),
	.dl_req_t     (dl_req_t),
	.dl_ack_t     (dl_ack_t),
	.dl_rd        (dl_rd),
	.dl_addr      (dl_addr),
	.dl_data      (dl_data),
	.dl_q         (dl_q),
	.dl_last      (dl_last),
	.core_cfg2    (core_cfg2),
	.key          (ps2_key),
	.blk_rd       (sd_rd),
	.blk_wr       (sd_wr),
	.blk_lba      ({sd_lba[3], sd_lba[2], sd_lba[1], sd_lba[0]}),
	.blk_ack      (sd_ack),
	.blk_res      (sd_res),
	.buff_addr    (sd_buff_addr),
	.buff_dout    (sd_buff_dout),
	.buff_wr      (sd_buff_wr),
	.buff_din     ({sd_buff_din[3], sd_buff_din[2], sd_buff_din[1], sd_buff_din[0]}),
	.img_mounted  (img_mounted),
	.img_size     (img_size),
	.img_readonly (img_readonly)
);

next_keyb keyb (.clk(clk_sys), .row_n(keyb_row_n), .col_n(keyb_col_n), .matrix(keyb_matrix));

wire md_en = core_cfg[17];
wire joy_p7;
next_joystick #(.SLOT(47999), .STEP(287), .MID(254)) joy   // 2 ms, 12 us at 24 MHz
(
	.clk  (clk_sys),
	.p1(joy_pins[0]), .p2(joy_pins[1]), .p3(joy_pins[2]), .p4(joy_pins[3]), .p6(joy_pins[4]), .p9(joy_pins[5]),
	.md_en(md_en),
	.sel  (joy_sel),
	.p7   (joy_p7),
	.joy_l(joy_l),
	.joy_r(joy_r),
	.ext_l(ext_l),
	.ext_r(ext_r)
);
// (pin 7 is the pads' select line with Mega Drive pads, else the debug UART)
assign uart_tx = md_en ? joy_p7 : soc_uart_tx;

// ------------------------------------------------------------------ settings
reg [31:0] status = 0;
reg  [7:0] fire_mask = 8'h01;
reg  [3:0] dir_keys = 0;
always @(posedge clk_sys) begin status <= core_cfg; fire_mask <= core_cfg2[7:0]; dir_keys <= core_cfg2[11:8]; end
wire [1:0] rom_sel;
wire       run              = status[0];
wire [1:0] model            = status[2:1];
wire [1:0] tape_load_mode   = status[4:3];
wire       tap_autorun_en   = ~status[5];
wire       named_cload_rewind_en = ~status[6];
wire [1:0] joystick_adapter = status[8:7];
wire [1:0] fdc_mode         = status[10:9];
wire [1:0] stereo           = status[12:11];
wire [1:0] tapeVolume       = status[14:13];
wire       dl_on            = status[15];
wire       dl_sna           = status[16];
wire       joyswap          = status[18];
wire [1:0] lp_mode          = status[20:19];
wire       disks_wp         = status[21];
wire       tapeRewind       = status[22];
wire       joy_off          = status[23];
wire       dl_grow          = status[24];
wire       tapeUseADC       = 1'b0;
wire       oric1            = (rom_sel == 2'd1);
// (Ultra's patches are for the Atmos's ROM: the Oric-1 loads Fast instead)
wire       tape_mode_fast   = (tape_load_mode == 2'd0) | (tape_load_mode == 2'd1 & oric1);
wire       tape_mode_ultra  = (tape_load_mode == 2'd1) & ~oric1;
wire       tape_mode_off    = (tape_load_mode >= 2'd2);

// the joysticks as MiSTer's: [0] right, [1] left, [2] down, [3] up, [4] fire
function [7:0] mister_joy(input [5:0] j, input [5:0] e, input [7:0] mask, input [3:0] keys);
	mister_joy = {3'd0, |({e[5], e[4], e[3], e[2], e[1], e[0], j[5], j[4]} & mask), j[3:0] & ~keys};
endfunction
wire [7:0] joystick_0 = joy_off ? 8'd0 : joyswap ? mister_joy(joy_r, ext_r, fire_mask, dir_keys) : mister_joy(joy_l, ext_l, fire_mask, dir_keys);
wire [7:0] joystick_1 = joy_off ? 8'd0 : joyswap ? mister_joy(joy_l, ext_l, fire_mask, dir_keys) : mister_joy(joy_r, ext_r, fire_mask, dir_keys);

// ------------------------------------------------------------------ downloads (MiSTer's ioctl)
// The firmware writes a tape or snapshot file straight into the file cache
// in the SRAM (the host port), with core_cfg's download bit up; the core
// sees MiSTer's download: its index, and the last address for the file's
// end.  No ioctl_wr: the bytes are already in place.
wire        ioctl_download = dl_on;
wire  [7:0] ioctl_index    = dl_sna ? 8'd4 : 8'd1;
wire [24:0] ioctl_addr     = {7'd0, dl_last};
wire  [7:0] ioctl_dout     = 8'd0;
wire        ioctl_wr       = 1'b0;
wire        load_tape = ioctl_index==1;
wire        load_sna  = ioctl_index==4;
reg         ioctl_downlD;

// ------------------------------------------------------------------ disks
reg    [3:0] img_mountedD;
reg    [3:0] img_wp;

always @(posedge clk_sys)
begin
	img_mountedD <= img_mounted;
	if(~|img_mountedD && |img_mounted) begin
		if(img_mounted[0]) img_wp[0] <= img_readonly & |img_size;
		else if(img_mounted[1]) img_wp[1] <= img_readonly & |img_size;
		else if(img_mounted[2]) img_wp[2] <= img_readonly & |img_size;
		else if(img_mounted[3]) img_wp[3] <= img_readonly & |img_size;
	end
end

// ------------------------------------------------------------------ reset
reg        reset_o = 0;
reg [16:0] clr_addr = 0;
wire       tap_autorun_reset_req;
wire       manual_reset_req = reset | ~run;
always @(posedge clk_sys) begin
	if(~&clr_addr) clr_addr <= clr_addr + 1'd1;
	else reset_o <= 0;

	if(manual_reset_req | tap_autorun_reset_req) begin
		clr_addr <= 0;
		reset_o <= 1;
	end
end

// ------------------------------------------------------------------ the Oric (Oric.sv)
wire        tap_load_pulse = ioctl_downlD && ~ioctl_download && load_tape && ~dl_grow;
wire        tap_autorun_active;
wire [10:0] tap_autorun_ps2_key;
wire [10:0] kbd_ps2_key = tap_autorun_active ? tap_autorun_ps2_key : ps2_key;
wire        hps_key_strobe;
wire        tap_autorun_key_strobe;
wire        pravetz_layout;

tap_autorun_keys tap_autorun_keys (
	.clk_sys    (clk_sys),
	.hard_reset (manual_reset_req),
	.start      (tap_load_pulse && tap_autorun_en),
	.oric_reset (reset_o),
	.pravetz_layout (pravetz_layout),
	.reset_req  (tap_autorun_reset_req),
	.active     (tap_autorun_active),
	.ps2_key    (tap_autorun_ps2_key)
);

reg  tap_start_rewind = 1'b0;
wire tap_start_rewind_ack;
reg  tape_loaded = 1'b0;
always @(posedge clk_sys) begin
	if (tap_load_pulse || ((manual_reset_req || tap_autorun_reset_req) && tape_loaded))
		tap_start_rewind <= 1'b1;
	else if (tap_start_rewind_ack)
		tap_start_rewind <= 1'b0;
end

wire key_strobe = tap_autorun_active ? tap_autorun_key_strobe : hps_key_strobe;
reg old_keystb = 0;
reg old_tap_autorun_keystb = 0;
always @(posedge clk_sys) begin
	old_keystb <= ps2_key[10];
	old_tap_autorun_keystb <= tap_autorun_ps2_key[10];
end
assign hps_key_strobe = old_keystb ^ ps2_key[10];
assign tap_autorun_key_strobe = old_tap_autorun_keystb ^ tap_autorun_ps2_key[10];

wire  [11:0] psg_a;
wire  [11:0] psg_b;
wire  [11:0] psg_c;
wire  [13:0] psg_out;

wire        r, g, b;
wire        hs, vs, HBlank, VBlank;
wire        clk_pix;
wire        tape_in, tape_out;
localparam FILE_CACHE_ADDR_WIDTH = 18;
localparam FILE_CACHE_NUMWORDS   = 196608; // 192 KiB, shared by TAP and SNA loads.
localparam TAP_CACHE_NUMWORDS    = 163840; // 160 KiB TAP limit.
localparam [FILE_CACHE_ADDR_WIDTH-1:0] FILE_CACHE_LAST = FILE_CACHE_NUMWORDS - 1;
localparam [FILE_CACHE_ADDR_WIDTH-1:0] TAP_CACHE_LAST  = TAP_CACHE_NUMWORDS - 1;

wire        tap_byte_consume;
wire        tap_byte_active;
wire [FILE_CACHE_ADDR_WIDTH-1:0] tap_byte_cache_addr;
wire  [7:0] tap_byte_data;

wire        snap_active;
wire [FILE_CACHE_ADDR_WIDTH-1:0] snap_cache_addr;

wire [15:0] ram_ad;
reg  [15:0] spram_addr;
wire  [7:0] ram_d;
reg   [7:0] spram_d;
wire        ram_we;
reg         spram_we;
wire  [7:0] ram_q;

wire        tap_active;
wire [15:0] tap_ram_addr;
wire  [7:0] tap_ram_data;
wire        tap_ram_we;
wire [15:0] snap_ram_addr;
wire  [7:0] snap_ram_data;
wire        snap_ram_we;
wire        ss_save_active;
wire [15:0] ss_save_ram_addr;

always @(posedge clk_sys) begin
	if(reset_o) begin
		spram_d <= 1;
		spram_addr <= clr_addr[15:0];
		spram_we <= 1'b1;
	end
	else if (snap_active) begin
		spram_d <= snap_ram_data;
		spram_addr <= snap_ram_addr;
		spram_we <= snap_ram_we;
	end
	else if (ss_save_active) begin
		// savestate SAVE: read-only RAM dump (CPU is halted)
		spram_d <= 8'h00;
		spram_addr <= ss_save_ram_addr;
		spram_we <= 1'b0;
	end
	else if (tap_active) begin
		spram_d <= tap_ram_data;
		spram_addr <= tap_ram_addr;
		spram_we <= tap_ram_we;
	end
	else begin
		spram_d <= ram_d;
		spram_addr <= ram_ad;
		spram_we <= ram_we;
	end
end

// the Oric's 64 KB: block RAM, as on MiSTer
spram #(.address_width(16)) ram (
	.clock(clk_sys),
	.address(spram_addr),
	.data(spram_d),
	.wren(spram_we),
	.q(ram_q)
);

wire        led_disk;
wire        fdd_busy;
reg   [3:0] drv_in = 0;                   // the drives with a disk in them
wire        fdd_ready = |drv_in;
wire [13:0] bios_addr;
reg   [7:0] bios_din = 8'hFF;
wire        cas_relay;

wire [63:0] cpu_regs_set;
wire        cpu_regs_set_we;
wire        via_snap_we;
wire  [3:0] via_snap_addr;
wire  [7:0] via_snap_data;
wire        via_snap_t1c_we;
wire [15:0] via_snap_t1c_data;
wire        via_snap_t2c_we;
wire [15:0] via_snap_t2c_data;
wire        via_snap_t_active_we;
wire        via_snap_t1_active;
wire        via_snap_t2_active;
wire        via_snap_ifr_we;
wire  [6:0] via_snap_ifr_data;
wire        ay_snap_we;
wire  [3:0] ay_snap_addr;
wire  [7:0] ay_snap_data;
wire        ay_snap_creg_we;
wire  [3:0] ay_snap_creg;
wire        ula_snap_mode_we;
wire  [2:0] ula_snap_mode;
wire         ss_save_halt, ss_save_halted;
wire  [63:0] cpu_regs_q;
wire [136:0] via_snap_q;
wire   [3:0] ay_snap_rd_addr;
wire   [7:0] ay_snap_rd_q;
wire   [3:0] ay_snap_creg_q;
wire   [3:0] ay_snap_env_q;
wire   [2:0] ula_snap_mode_q;
wire         ss_ula_mode_we;
wire   [2:0] ss_ula_mode;
wire        cload_patch_active;
wire  [7:0] cload_patch_data;
wire        c000_we;
wire  [7:0] c000_data;
wire        named_cload_we;
wire        tap_sync_request;
wire        tap_put;
wire  [7:0] tap_put_data;

oricatmos oricatmos
(
	.CLK_IN           (clk_sys),
	.RESET            (reset_o),
	.key_pressed      (kbd_ps2_key[9]),
	.key_code         (kbd_ps2_key[7:0]),
	.key_extended     (kbd_ps2_key[8]),
	.key_strobe       (key_strobe),
	.pravetz_layout   (pravetz_layout),
	.PSG_OUT_A        (psg_a),
	.PSG_OUT_B        (psg_b),
	.PSG_OUT_C        (psg_c),
	.PSG_OUT          (psg_out),
	.VIDEO_CLK        (clk_pix),
	.VIDEO_R          (r),
	.VIDEO_G          (g),
	.VIDEO_B          (b),
	.VIDEO_HSYNC      (hs),
	.VIDEO_VSYNC      (vs),
	.VIDEO_HBLANK     (HBlank),
	.VIDEO_VBLANK     (VBlank),
	.K7_TAPEIN        (tape_in),
	.K7_TAPEOUT       (tape_out),
	.K7_REMOTE        (cas_relay),
	.ram_ad           (ram_ad),
	.ram_d            (ram_d),
	.ram_q            (ram_q),
	.ram_oe           (),
	.ram_we           (ram_we),
	.joystick_adapter (joystick_adapter),
	.joystick_0       (joystick_0),
	.joystick_1       (joystick_1),
	.fd_led           (led_disk),
	.fdd_ready        (fdd_ready),
	.fdd_busy         (fdd_busy),
	.fdd_reset        (1'b0),
	.fdd_layout       (1'b0),
	.phi2             (),
	.pll_locked       (~reset),         // (the ULA is reset only by this: MiSTer's PLL lock; tied high its state counter never starts)
	.disk_enable      ((!fdc_mode) ? ~fdd_ready : fdc_mode[0]),
	.rom              (rom_sel),
	.bios_addr        (bios_addr),
	.bios_din         (bios_din),

	.img_mounted      (img_mounted),
	.img_size         (img_size),

	.img_wp           ({4{disks_wp}} | img_wp),
	.sd_lba_fd0       (sd_lba[0]),
	.sd_lba_fd1       (sd_lba[1]),
	.sd_lba_fd2       (sd_lba[2]),
	.sd_lba_fd3       (sd_lba[3]),
	.sd_rd            (sd_rd),
	.sd_wr            (sd_wr),
	.sd_ack           (sd_ack),
	.sd_res           (sd_res),
	.sd_buff_addr     (sd_buff_addr),
	.sd_dout          (sd_buff_dout),
	.sd_din_fd0       (sd_buff_din[0]),
	.sd_din_fd1       (sd_buff_din[1]),
	.sd_din_fd2       (sd_buff_din[2]),
	.sd_din_fd3       (sd_buff_din[3]),
	.sd_dout_strobe   (sd_buff_wr),
	.sd_din_strobe    (1'b0),
	.cpu_halt         (snap_active | tap_active | tap_byte_active),
	.cpu_regs_set     (cpu_regs_set),
	.cpu_regs_set_we  (cpu_regs_set_we),
	.via_snap_we      (via_snap_we),
	.via_snap_addr    (via_snap_addr),
	.via_snap_data    (via_snap_data),
	.via_snap_t1c_we      (via_snap_t1c_we),
	.via_snap_t1c_data    (via_snap_t1c_data),
	.via_snap_t2c_we      (via_snap_t2c_we),
	.via_snap_t2c_data    (via_snap_t2c_data),
	.via_snap_t_active_we (via_snap_t_active_we),
	.via_snap_t1_active   (via_snap_t1_active),
	.via_snap_t2_active   (via_snap_t2_active),
	.via_snap_ifr_we      (via_snap_ifr_we),
	.via_snap_ifr_data    (via_snap_ifr_data),
	.ay_snap_we       (ay_snap_we),
	.ay_snap_addr     (ay_snap_addr),
	.ay_snap_data     (ay_snap_data),
	.ay_snap_creg_we  (ay_snap_creg_we),
	.ay_snap_creg     (ay_snap_creg),
	// mode write-back is shared by the loader (after restore) and the
	// save engine (after the RAM dump) - never active simultaneously
	.ula_snap_mode_we (ula_snap_mode_we | ss_ula_mode_we),
	.ula_snap_mode    (ula_snap_mode_we ? ula_snap_mode : ss_ula_mode),
	.save_halt        (ss_save_halt),
	.save_halted      (ss_save_halted),
	.cpu_regs_q       (cpu_regs_q),
	.via_snap_q       (via_snap_q),
	.ay_snap_rd_addr  (ay_snap_rd_addr),
	.ay_snap_rd_q     (ay_snap_rd_q),
	.ay_snap_creg_q   (ay_snap_creg_q),
	.ay_snap_env_q    (ay_snap_env_q),
	.ula_snap_mode_q  (ula_snap_mode_q),
	.patch_active     (cload_patch_active),
	.patch_data       (cload_patch_data),
	.c000_we          (c000_we),
	.c000_data        (c000_data),
	.named_cload_we   (named_cload_we),
	.tape_byte_enable (tape_mode_fast),
	.tap_sync_request (tap_sync_request),
	.tap_byte_consume (tap_byte_consume),
	.tap_put          (tap_put),
	.tap_put_data     (tap_put_data)
);

// the model (MiSTer's rom_sel: 0 Atmos, 1 Oric-1, 2 Pravetz 8D), taken at reset
reg [1:0] rom = 0;
always @(posedge clk_sys) if(reset_o) rom <= (model == 2'd3) ? 2'd0 : model;
assign rom_sel = rom;
assign pravetz_layout = (rom_sel == 2'd2);

integer di;
always @(posedge clk_sys) for (di = 0; di < 4; di = di + 1) if (img_mounted[di]) drv_in[di] <= |img_size;

// ------------------------------------------------------------------ video out
reg clk_pix2 = 0, old_clk = 0, ce_pix = 0;
always @(posedge clk_sys) begin
	clk_pix2 <= clk_pix;
	old_clk  <= clk_pix2;
	ce_pix   <= ~old_clk & clk_pix2;
end
assign vid_pix_en = ce_pix;
assign vid_rgb    = {r, g, b};
assign vid_hblank = HBlank;
assign vid_vblank = VBlank;

// ------------------------------------------------------------------ tape ROM patches
cload_patch_rom cload_patch_rom (
	.ultra_enable(tape_mode_ultra),
	.fast_enable (tape_mode_fast),
	.oric1       (oric1),
	.fast_byte_data(tap_byte_data),
	.rom_addr    (bios_addr[13:0]),
	.patch_active(cload_patch_active),
	.patch_data  (cload_patch_data)
);

// ------------------------------------------------------------------ sound
wire [10:0] tapeAudio = {|tapeVolume ? (tapeVolume == 2'd1 ? {1'b0,tape_in} : {tape_in,1'b0} ) : 2'b00,9'b00};

wire [15:0] psg_ab = {2'b0,psg_a+psg_b+tapeAudio,1'b0};
wire [15:0] psg_ac = {2'b0,psg_a+psg_c+tapeAudio,1'b0};
wire [15:0] psg_bc = {2'b0,psg_b+psg_c+tapeAudio,1'b0};

wire [15:0] AUDIO_L = (stereo == 2'b00) ? {1'b0,psg_out+tapeAudio,1'b0} : (stereo == 2'b01) ? psg_ab: psg_ac;
wire [15:0] AUDIO_R = (stereo == 2'b00) ? {1'b0,psg_out+tapeAudio,1'b0} : (stereo == 2'b01) ? psg_bc: psg_bc;

// MiSTer's unsigned samples (silence at 0) made signed about the middle
reg signed [15:0] s_l = 0, s_r = 0;
always @(posedge clk_sys) begin
	s_l <= $signed(AUDIO_L) - 16'sd16384;
	s_r <= $signed(AUDIO_R) - 16'sd16384;
end
lowpass1 lp_l (.clk(clk_sys), .mode(lp_mode), .x(s_l), .y(pcm_l));
lowpass1 lp_r (.clk(clk_sys), .mode(lp_mode), .x(s_r), .y(pcm_r));
sigma_delta2 dac_l (.clk(clk_sys), .din(pcm_l), .dout(audio_l));
sigma_delta2 dac_r (.clk(clk_sys), .din(pcm_r), .dout(audio_r));

// a sample for HDMI at 48 kHz
reg [8:0] snd_div = 0;
reg       snd_ce = 0;
always @(posedge clk_sys) begin
	snd_ce <= snd_div == 9'd499;
	snd_div <= (snd_div == 9'd499) ? 9'd0 : snd_div + 1'd1;
end
assign pcm_ce = snd_ce;

// ------------------------------------------------------------------ tape and snapshot files
reg  [FILE_CACHE_ADDR_WIDTH-1:0] tape_end;
reg  [FILE_CACHE_ADDR_WIDTH-1:0] snap_end;

wire [FILE_CACHE_ADDR_WIDTH-1:0] tape_addr;
wire [7:0]  filecache_q;
wire [7:0]  tape_data = filecache_q;
wire [7:0]  snap_cache_q = filecache_q;

wire file_download_active   = ioctl_download && (load_tape || load_sna) && ~dl_grow;
wire file_download_in_range = load_tape ? (ioctl_addr < TAP_CACHE_NUMWORDS) :
                              load_sna  ? (ioctl_addr < FILE_CACHE_NUMWORDS) :
                                          1'b0;
wire [FILE_CACHE_ADDR_WIDTH-1:0] file_download_last =
  load_tape ? TAP_CACHE_LAST : FILE_CACHE_LAST;
wire [FILE_CACHE_ADDR_WIDTH-1:0] file_download_addr =
  file_download_in_range ? ioctl_addr[FILE_CACHE_ADDR_WIDTH-1:0] : file_download_last;

wire         ss_load_active;
wire  [17:0] ss_fc_addr;
wire   [7:0] ss_fc_data;
wire         ss_fc_we;
wire  [17:0] ss_snap_end_set;
wire         ss_snap_end_we;
wire         ss_loader_start;
wire [FILE_CACHE_ADDR_WIDTH-1:0] tap_cache_addr;

wire [FILE_CACHE_ADDR_WIDTH-1:0] file_selected_addr =
  file_download_active ? file_download_addr :
  ss_load_active       ? ss_fc_addr :
  snap_active          ? snap_cache_addr :
  tap_active           ? tap_cache_addr :
  tap_byte_active      ? tap_byte_cache_addr :
                         tape_addr;
wire [FILE_CACHE_ADDR_WIDTH-1:0] filecache_addr =
  (file_selected_addr > FILE_CACHE_LAST) ? FILE_CACHE_LAST : file_selected_addr;

// Savestate LOAD DMAs the slot into this cache before retriggering
// snap_loader - same clobber semantics as an OSD .sna load.
wire [7:0] filecache_write_data = ss_load_active ? ss_fc_data : ioctl_dout;
wire       filecache_write_we   = (ioctl_wr && (load_tape || load_sna) && file_download_in_range)
                                | ss_fc_we;

reg sna_loaded = 1'b0;
always @(posedge clk_sys) begin
	if (load_tape && ioctl_download) tape_end <= file_download_addr;
	if (load_sna && ioctl_download) snap_end <= file_download_addr;
	else if (ss_snap_end_we) snap_end <= ss_snap_end_set;
end

always @(posedge clk_sys) begin
	ioctl_downlD <= ioctl_download;
	if(ioctl_downlD && ~ioctl_download && load_tape) tape_loaded <= 1'b1;
	if(ioctl_downlD && ~ioctl_download && load_sna) sna_loaded <= 1'b1;
end

// a program is being saved: the motor is on, but the tape isn't played
reg tape_saving = 1'b0;
always @(posedge clk_sys)
	if (reset_o | ~cas_relay) tape_saving <= 1'b0;
	else if (tap_put)         tape_saving <= 1'b1;

wire casdout;
cassette cassette (
	.clk(clk_sys),
	.reset(reset_o),
	.rewind(tapeRewind | (load_tape && ioctl_download && ~dl_grow)),
	.en(cas_relay && tape_loaded && ~tapeUseADC && tape_mode_off && ~tape_saving),
	.grow(load_tape && ioctl_download && dl_grow),
	.tape_addr(tape_addr),
	.tape_data(tape_data),
	.tape_end(tape_end),
	.data(casdout)
);

tap_segment_loader tap_seg (
	.clk_sys        (clk_sys),
	.reset          (reset_o),
	.trigger        (c000_we && c000_data == 8'd1 && tape_mode_ultra && tape_loaded),
	.tape_load_pulse(tap_load_pulse),
	.tape_end       (tape_end),
	.tape_data      (tape_data),
	.cache_addr     (tap_cache_addr),
	.active         (tap_active),
	.ram_addr       (tap_ram_addr),
	.ram_data       (tap_ram_data),
	.ram_we         (tap_ram_we)
);

// (the Oric-1 keeps the name in its input line's buffer, not at $027F: no rewind there)
wire named_cload_rewind = named_cload_we && tape_mode_fast && ~oric1 &&
                          tape_loaded && named_cload_rewind_en;
tap_byte_streamer tap_byte_streamer (
	.clk_sys        (clk_sys),
	.reset          (reset_o),
	.consume        (tap_byte_consume && tape_mode_fast && tape_loaded),
	.sync_request   (tap_sync_request && tape_mode_fast && tape_loaded),
	.named_rewind   (named_cload_rewind),
	.saving         (tap_put),
	.start_rewind   (tap_start_rewind && tape_mode_fast && tape_loaded),
	.tape_load_pulse(tap_load_pulse),
	.rewind         (tapeRewind),
	.tape_end       (tape_end),
	.tape_data      (tape_data),
	.cache_addr     (tap_byte_cache_addr),
	.active         (tap_byte_active),
	.start_rewind_ack(tap_start_rewind_ack),
	.byte_data      (tap_byte_data)
);

snap_loader snap_loader (
	.clk_sys         (clk_sys),
	.reset           (reset_o),
	.ioctl_download  (ioctl_download),
	.ioctl_downlD    (ioctl_downlD),
	.load_sna        (load_sna),
	.start           (ss_loader_start),
	.snap_end        (snap_end),
	.snap_cache_addr (snap_cache_addr),
	.snap_cache_q    (snap_cache_q),
	.active          (snap_active),
	.ram_addr        (snap_ram_addr),
	.ram_data        (snap_ram_data),
	.ram_we          (snap_ram_we),
	.cpu_regs_set    (cpu_regs_set),
	.cpu_regs_set_we (cpu_regs_set_we),
	.via_snap_we     (via_snap_we),
	.via_snap_addr   (via_snap_addr),
	.via_snap_data   (via_snap_data),
	.via_snap_t1c_we      (via_snap_t1c_we),
	.via_snap_t1c_data    (via_snap_t1c_data),
	.via_snap_t2c_we      (via_snap_t2c_we),
	.via_snap_t2c_data    (via_snap_t2c_data),
	.via_snap_t_active_we (via_snap_t_active_we),
	.via_snap_t1_active   (via_snap_t1_active),
	.via_snap_t2_active   (via_snap_t2_active),
	.via_snap_ifr_we      (via_snap_ifr_we),
	.via_snap_ifr_data    (via_snap_ifr_data),
	.ay_snap_we      (ay_snap_we),
	.ay_snap_addr    (ay_snap_addr),
	.ay_snap_data    (ay_snap_data),
	.ay_snap_creg_we (ay_snap_creg_we),
	.ay_snap_creg    (ay_snap_creg),
	.ula_snap_mode_we (ula_snap_mode_we),
	.ula_snap_mode   (ula_snap_mode)
);

assign tape_in = casdout;

// ------------------------------------------------------------------ save states (snap_ss.v)
// F1-F4 save to, F5-F8 restore from, the four slots (the firmware sends the
// same keys from its menu).  Main_MiSTer's part, keeping the slots in
// files, is the firmware's: it watches the info messages.
wire         allow_ss = (tape_loaded | sna_loaded | fdd_ready)
                      & ~ioctl_download & ~reset_o
                      & ~snap_active & ~tap_active & ~tap_byte_active;

wire         ss_save_key, ss_load_key;
wire   [1:0] ss_slot;
wire  [27:1] ss_ddr_addr;
wire  [63:0] ss_ddr_din;
reg   [63:0] ss_ddr_dout = 0;
wire         ss_ddr_req, ss_ddr_rnw;
reg          ss_ddr_ready = 0;
wire   [7:0] ss_ddr_be;
wire   [7:0] ss_info;
wire         ss_info_req;

savestate_hotkeys savestate_hotkeys (
	.clk     (clk_sys),
	.ps2_key (ps2_key),
	.allow   (allow_ss),
	.ss_save (ss_save_key),
	.ss_load (ss_load_key),
	.ss_slot (ss_slot)
);

snap_ss snap_ss (
	.clk_sys       (clk_sys),
	.reset         (reset_o),
	.save_req      (ss_save_key),
	.load_req      (ss_load_key),
	.req_slot      (ss_slot),
	.allow         (allow_ss),
	.save_halt     (ss_save_halt),
	.cpu_halted    (ss_save_halted),
	.cpu_regs      (cpu_regs_q),
	.via_q         (via_snap_q),
	.ay_rd_addr    (ay_snap_rd_addr),
	.ay_rd_q       (ay_snap_rd_q),
	.ay_creg_q     (ay_snap_creg_q),
	.ay_env_q      (ay_snap_env_q),
	.ula_mode_q    (ula_snap_mode_q),
	.rom_sel_q     (rom_sel),
	.ula_mode_we   (ss_ula_mode_we),
	.ula_mode      (ss_ula_mode),
	.save_active   (ss_save_active),
	.save_ram_addr (ss_save_ram_addr),
	.ram_q         (ram_q),
	.load_active   (ss_load_active),
	.fc_addr       (ss_fc_addr),
	.fc_data       (ss_fc_data),
	.fc_we         (ss_fc_we),
	.snap_end_set  (ss_snap_end_set),
	.snap_end_we   (ss_snap_end_we),
	.loader_start  (ss_loader_start),
	.ddr_addr      (ss_ddr_addr),
	.ddr_din       (ss_ddr_din),
	.ddr_dout      (ss_ddr_dout),
	.ddr_req       (ss_ddr_req),
	.ddr_rnw       (ss_ddr_rnw),
	.ddr_be        (ss_ddr_be),
	.ddr_ready     (ss_ddr_ready),
	.ss_info       (ss_info),
	.ss_info_req   (ss_info_req)
);

reg ss_info_t = 0;
reg [7:0] ss_msg = 0;
always @(posedge clk_sys) if (ss_info_req) begin ss_msg <= ss_info; ss_info_t <= ~ss_info_t; end

assign core_status  = {19'd0, allow_ss, cas_relay, led_disk, tape_loaded, ss_info_t, ss_msg};
assign core_status2 = {23'd0, vid_lines};

// ------------------------------------------------------------------ saving to tape
// Each byte the ROM saves goes into the SRAM in slot B (below); the firmware
// makes the .tap file from them when the motor stops.
reg  [17:0] sav_cnt = 0;
reg   [7:0] sav_data = 0;
reg         sav_pend = 0;
assign core_status3 = {14'd0, sav_cnt};

// ------------------------------------------------------------------ SRAM
// Two accesses in every clk_sys clock, sequenced by clk_mem (four steps a
// clock, in phase with it):
//   slot A, steps 1-3: the file cache, read or written for the address the
//     Oric's side gives in this clock; a read is there at the next clk_sys
//     edge: the block RAM's timing (spram.v), so the tape and snapshot
//     loaders, which stream a byte every clock, work unchanged.
//   slot B, steps 3-1: the ROM at the CPU's address; or, when they ask, a
//     word for the save state engine (its "DDR") or the control CPU (the
//     host port).  The word is there two clk_sys edges on.  The ROM is read
//     again in every slot B that nothing else wants, so a new CPU address
//     has its byte within two or three clocks: well inside the 12 clocks of
//     the CPU's half of the 1 MHz cycle.
// Each access has its address for two steps (20.8 ns); a write's WE is low
// from the middle of the first step to the middle of the second (10.4 ns),
// so the address and data are steady around it; OE (a read) goes low half a
// step after the address and the data is taken at the end of the second
// step, by registers in the I/O blocks (the address and control registers
// are in them too, so only the pads and the SRAM are in the 20.8 ns).  The
// bus is let go half a step before the next slot's OE.

// ---- slot B's requests (clk_sys): the save state engine's 64-bit words
// (four SRAM words each), the host port's words, else the ROM
localparam [20:0] ROM_W  = 21'h020000;    // word address of 0x040000
localparam [20:0] SS_W   = 21'h040000;    // word address of 0x080000
localparam [20:0] SAVE_W = 21'h080000;    // word address of 0x100000

reg         b_we = 0;
reg  [20:0] b_addr = 0;
reg  [15:0] b_data = 0;
reg   [1:0] b_be = 2'b11;
reg   [1:0] b_kind = 0, b_kind1 = 0;      // 0 ROM, 1 save state, 2 host, 3 a byte saved to tape
reg         b_odd = 0, b_odd1 = 0;        // the ROM byte is the word's high half
wire [15:0] b_q;

// the save state engine: one 64-bit request at a time
reg         ddr_busy = 0;
reg   [1:0] ddr_w = 0;                    // the word being sent
reg   [2:0] ddr_got = 0;                  // words back
reg         ddr_rnw = 0;
reg  [20:0] ddr_base = 0;
reg  [63:0] ddr_wdat = 0;
reg   [7:0] ddr_wbe = 0;
reg         ddr_sent = 0;
// the slot's byte address: 0x0E000000 + slot * 0x200000 + offset -> 0x080000 + slot * 0x20000 + offset
wire [27:0] ddr_byte = {ss_ddr_addr, 1'b0};
wire  [1:0] ddr_slot = ddr_byte[22:21];
wire [16:0] ddr_off  = ddr_byte[16:0];

reg         host_pend = 0;
reg         dl_req_d = 0;
reg         host_rd = 0;

wire [20:0] rom_w = ROM_W + {6'd0, rom_sel, bios_addr[13:1]};

always @(posedge clk_sys) begin
	ss_ddr_ready <= 0;
	dl_req_d <= dl_req_t;
	if (dl_req_t != dl_req_d) begin host_pend <= 1; host_rd <= dl_rd; end

	// a new 64-bit request
	if (ss_ddr_req && !ddr_busy) begin
		ddr_busy <= 1; ddr_w <= 0; ddr_got <= 0; ddr_sent <= 0;
		ddr_rnw  <= ss_ddr_rnw;
		ddr_base <= SS_W + {2'd0, ddr_slot, ddr_off[16:1]};
		ddr_wdat <= ss_ddr_din;
		ddr_wbe  <= ss_ddr_be;
	end

	if (tap_put) begin sav_pend <= 1; sav_data <= tap_put_data; end

	// this clock's slot B
	b_kind1 <= b_kind;
	b_odd1  <= b_odd;
	if (sav_pend) begin
		b_kind <= 2'd3;
		b_we   <= 1;
		b_addr <= SAVE_W + {4'd0, sav_cnt[17:1]};
		b_data <= {sav_data, sav_data};
		b_be   <= {sav_cnt[0], ~sav_cnt[0]};
		sav_cnt  <= sav_cnt + 1'd1;
		sav_pend <= 0;
	end
	else if (ddr_busy && !ddr_sent) begin
		b_kind <= 2'd1;
		b_we   <= ~ddr_rnw;
		b_addr <= ddr_base + {19'd0, ddr_w};
		b_data <= ddr_wdat[ddr_w * 16 +: 16];
		b_be   <= ddr_rnw ? 2'b11 : ddr_wbe[ddr_w * 2 +: 2];
		ddr_w  <= ddr_w + 1'd1;
		if (ddr_w == 2'd3) ddr_sent <= 1;
	end
	else if (host_pend) begin
		b_kind <= 2'd2;
		b_we   <= ~host_rd;
		b_addr <= dl_addr;
		b_data <= dl_data;
		b_be   <= 2'b11;
		host_pend <= 0;
	end
	else begin
		b_kind <= 2'd0;
		b_we   <= 0;
		b_addr <= rom_w;
		b_odd  <= bios_addr[0];
		b_be   <= 2'b11;
	end

	// slot B's results, two clocks after the request
	case (b_kind1)
		2'd0: bios_din <= b_odd1 ? b_q[15:8] : b_q[7:0];
		2'd1: begin
		          if (ddr_busy) begin
		              ss_ddr_dout[ddr_got[1:0] * 16 +: 16] <= b_q;
		              ddr_got <= ddr_got + 1'd1;
		              if (ddr_got == 3'd3) begin ddr_busy <= 0; ss_ddr_ready <= 1; end
		          end
		      end
		2'd2: begin dl_q <= b_q; dl_ack_t <= ~dl_ack_t; end
		default: ;
	endcase
end

// ---- the sequencer (clk_mem)
reg        tog = 0;
always @(posedge clk_sys) tog <= ~tog;

reg        tog_m = 0, tog_md = 0;
reg  [1:0] ph = 0;                        // after an edge: which step it began (1: the clk_sys clock's second)
always @(posedge clk_mem) begin
	tog_m  <= tog;
	tog_md <= tog_m;
	ph     <= (tog_m != tog_md) ? 2'd2 : ph + 1'd1;
end
wire [1:0] e = ph + 1'd1;                 // the step this edge begins

reg        a_we = 0, a_hi = 0;
reg        sb_we = 0, sb_rd = 0;
// the data pins are taken at every step, in the I/O blocks: slot A's read
// is what they hold at step 3, slot B's at step 1
(* IOB = "TRUE" *) reg [15:0] din_r = 0;
reg [15:0] b_qm = 0;
always @(posedge clk_mem) begin
	din_r <= sram_din;
	case (e)
		2'd1: begin
			// slot A starts
			sram_a    <= {4'd0, filecache_addr[17:1]};
			a_hi      <= filecache_addr[0];
			a_we      <= filecache_write_we;
			sram_ub_n <= ~( filecache_addr[0] | ~filecache_write_we);
			sram_lb_n <= ~(~filecache_addr[0] | ~filecache_write_we);
			sram_dout <= {filecache_write_data, filecache_write_data};
			sram_dout_en <= {16{filecache_write_we}};
		end
		2'd2: begin
			// slot B's read, taken at step 1
			if (sb_rd) b_qm <= din_r;
			sb_rd <= 0;
		end
		2'd3: begin
			// slot B starts
			sram_a    <= b_addr;
			sb_we     <= b_we;
			sb_rd     <= ~b_we;
			sram_ub_n <= b_we ? ~b_be[1] : 1'b0;
			sram_lb_n <= b_we ? ~b_be[0] : 1'b0;
			sram_dout <= b_data;
			sram_dout_en <= {16{b_we}};
		end
		default: ;
	endcase
end
// WE and OE on the falling edges: after step 1 (slot A) or step 3 (slot B)
// begins, WE low for a step; OE low half a step after the address, until
// the next slot's address
always @(negedge clk_mem) begin
	case (ph)
		2'd1: begin sram_we_n <= ~a_we;  sram_oe_n <= a_we; end
		2'd2: sram_we_n <= 1'b1;
		2'd3: begin sram_we_n <= ~sb_we; sram_oe_n <= sb_we; end
		2'd0: sram_we_n <= 1'b1;
	endcase
end

// into clk_sys: the file cache's byte at the next edge (the pins as taken
// at step 3: din_r takes the next ones on the same edge), slot B's word at
// the one after
reg [7:0] fc_q = 0;
always @(posedge clk_sys) fc_q <= a_hi ? din_r[15:8] : din_r[7:0];
assign filecache_q = fc_q;
assign b_q = b_qm;

endmodule
