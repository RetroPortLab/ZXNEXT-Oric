// NEXTOric Verilator bench: the core with a zero-delay SRAM model, the
// Atmos ROM in it, run forced on (SIM_CFG); the picture as PPM frames.
#include "Voricnext_core.h"
#include "verilated.h"
#include <cstdio>
#include <cstdint>
#include <vector>
#include <cstring>
#include <map>
static std::map<uint32_t,uint64_t> HIST;
static uint16_t mem[1 << 21];
int main(int argc, char **argv) {
	Verilated::commandArgs(argc, argv);
	int frames = argc > 1 ? atoi(argv[1]) : 50;
	FILE *rf = fopen("/home/claude/oric/nextoric/sdcard/oric/atmos.rom", "rb");
	uint8_t rom[16384]; fread(rom, 1, 16384, rf); fclose(rf);
	for (int i = 0; i < 8192; i++) mem[0x20000 + i] = rom[2*i] | (rom[2*i+1] << 8);
	Voricnext_core *t = new Voricnext_core;
	t->clk_sys = 0; t->clk_mem = 0; t->reset = 1;
	t->sd_miso = 1; t->ps2_clk_in = 3; t->ps2_dat_in = 3; t->keyb_col_n = 0x7F; t->joy_pins = 0x3F; t->buttons_n = 7;
	t->vid_lines = 0;
	static uint8_t fr[256][256];
	int x = 0, y = 0, fn = 0, hb_d = 1, vb_d = 1;
	uint64_t step = 0;
	int we_prev = 1, contention = 0;
	while (fn < frames) {
		// clk_mem half period = one step; clk_sys toggles every 4 steps
		t->clk_mem = !t->clk_mem;
		if ((step & 3) == 0) t->clk_sys = !t->clk_sys;
		if (step == 2000) t->reset = 0;
		// the SRAM: reads combinational, writes on WE's rising edge
		for (int pass = 0; pass < 2; pass++) {
			uint32_t a = t->sram_a;
			if (!t->sram_oe_n && t->sram_we_n) t->sram_din = mem[a];
			t->eval();
		}
		if (!t->sram_oe_n && t->sram_we_n && t->sram_dout_en) contention++;
		if (!we_prev && t->sram_we_n) {}
		if (!t->sram_we_n) {
			uint32_t a = t->sram_a; uint16_t d = t->sram_dout;
			if (!t->sram_lb_n) mem[a] = (mem[a] & 0xFF00) | (d & 0xFF);
			if (!t->sram_ub_n) mem[a] = (mem[a] & 0x00FF) | (d & 0xFF00);
		}
		we_prev = t->sram_we_n;
		// the picture, on clk_sys's rising edge
		if ((step & 7) == 0 && t->vid_pix_en) {
			int hb = t->vid_hblank, vb = t->vid_vblank;
			if (!hb && !vb) { if (x < 256 && y < 256) fr[y][x] = t->vid_rgb; x++; } else x = 0;
			if (!hb_d && hb && !vb) y++;
			if (vb_d && !vb) y = 0;
			if (!vb_d && vb) {
				fn++;
				printf("frame %d: %d lines, step %llu, contention %d\n", fn, y, (unsigned long long)step, contention); fflush(stdout);
				if (fn % 10 == 0 || fn == frames) {
					char nm[32]; snprintf(nm, 32, "frame%03d.ppm", fn);
					FILE *f = fopen(nm, "wb"); fprintf(f, "P6\n240 224\n255\n");
					for (int yy = 0; yy < 224; yy++) for (int xx = 0; xx < 240; xx++) {
						uint8_t c = fr[yy][xx]; uint8_t p[3] = { (uint8_t)((c & 4) ? 255 : 0), (uint8_t)((c & 2) ? 255 : 0), (uint8_t)((c & 1) ? 255 : 0) };
						fwrite(p, 1, 3, f);
					}
					fclose(f);
				}
			}
			hb_d = hb; vb_d = vb;
		}
		{ static uint64_t pe = 0, hbt = 0, vbt = 0; static int hbp = 0, vbp = 0;
		  if ((step & 7) == 0) { pe += t->vid_pix_en; hbt += (t->vid_hblank != hbp); vbt += (t->vid_vblank != vbp); hbp = t->vid_hblank; vbp = t->vid_vblank; }
		  if (step % 4000000 == 0) { printf("step %llu: pix_en %llu hb %llu vb %llu oe %d we %d a %06x\n", (unsigned long long)step, (unsigned long long)pe, (unsigned long long)hbt, (unsigned long long)vbt, t->sram_oe_n, t->sram_we_n, t->sram_a); fflush(stdout); } }
		if (step > 300000000ull && (step & 7) == 7 && t->sram_a >= 0x20000 && t->sram_a < 0x22000) HIST[(t->sram_a - 0x20000) * 2]++;
		step++;
	}
	{ FILE *h = fopen("hist.txt","w"); for (auto &kv : HIST) fprintf(h, "%04x %llu\n", 0xC000 + kv.first, (unsigned long long)kv.second); fclose(h); }
	delete t;
	return 0;
}
