// NEXTOric control firmware: loads the Oric's BASIC ROMs from the SD card
// into the SRAM, starts the Oric, loads its tapes (.tap) and snapshots
// (.sna) into the file cache, serves the Microdisc's disk images (disks.c),
// keeps the save states on the card, and runs the OSD menu.  (NEXTMacPlus's
// firmware, made over for the Oric: its menu, settings file and file list
// are the same, with NEXTSNES's Controls, Picture and Sound pages.)
//
// GPL-3.0
#include "lib.h"
#include "hw.h"
#include "osd.h"
#include "icons.h"
#include "input.h"
#include "fatfs/ff.h"
#include "disks.h"
#include "tape.h"
#include "version.h"   // (0.7) made from ../VERSION by the Makefile

#define VERSION "NEXTOric " CORE_VERSION

// Drives: 0: and 1: are the first FAT32 or exFAT partition of SD0 (the card the
// Next boots from) and SD1; 2: and 3: are SD0's partitions 2 and 3
// (NEXTMacPlus's layout without SD1's further partitions: each drive costs
// 848 bytes of the control CPU's 56 KB).
PARTITION VolToPart[FF_VOLUMES] = { {0,0}, {1,0}, {0,2}, {0,3} };
static FATFS fs[FF_VOLUMES];
static int sd_mounted;
static int card_ok[FF_VOLUMES];   // per drive: mounted
static int home_card;            // the card with /oric: the default drive

// ------------------------------------------------------------ settings
enum { MODEL_ATMOS, MODEL_ORIC1, MODEL_PRAVETZ, MODELS };
static const char *const model_names[MODELS] = { "Oric Atmos", "Oric-1", "Pravetz 8D" };
static const char *const model_cfg[MODELS] = { "atmos", "oric1", "pravetz8d" };
static const char *const rom_file[MODELS] = { "atmos.rom", "oric1.rom", "pravetz8d.rom" };

// the things the menu loads: a tape, the two disks, a snapshot
enum { P_TAPE, P_DISKA, P_DISKB, P_SNA, PICKS };
static char path_[PICKS][PATH_LEN];
static const char *const pick_key[PICKS] = { "tape", "disk_a", "disk_b", "snapshot" };
static uint8_t last_kind = 0xFF;  // the last thing loaded (P_TAPE or P_SNA: what "the last game" reloads)

static uint8_t model;
static uint8_t tape_mode;        // 0 fast, 1 ultra, 2 real (the cassette signal)
static uint8_t autorun = 1;      // CLOAD"" typed after a tape is loaded
static uint8_t tape_vol;         // the tape's sound: 0 off, 1 low, 2 high
static uint8_t fdc;              // disk controller: 0 auto, 1 off, 2 on
static uint8_t disk_write = 1;
static uint8_t joyif = 2;        // joystick interface: 0 none, 1 PASE, 2 IJK
static uint8_t mdpad = 1;        // Mega Drive pads
static uint8_t joyswap;          // player 1 on the right-hand port
static uint8_t kb_oric;          // the Next's keyboard the Oric's way (as up to 0.5), not the Spectrum's
#define NO_FIRE 8
static uint8_t fire_btn;         // the pad button that is Fire: B C Z Y X A Start Mode, or NO_FIRE
static const uint16_t key_default[PAD_BTNS] = { [1] = 0x029, [5] = 0x05A };   // C Space, A Return
static uint16_t pad_key[PAD_BTNS] = { [1] = 0x029, [5] = 0x05A };   // (0.8: the directions too)
static uint8_t hdmi720 = 1;      // a new install starts at 720p
static uint8_t aspect43 = 1;     // 720p: 4 x 3 pixels (the shape a TV gave them) or 3 x 3
static uint8_t scanlines;
static uint8_t vga_mode;         // VGA connector: 0 as the Next is set up, 1 31 kHz, 2 15 kHz RGB
static int8_t  next_rgb = -1;    // the Next's config.ini: 1 scandoubler=0 (RGB), 0 VGA, -1 not found
static uint8_t stereo = 1;       // 0 mono, 1 ABC, 2 ACB
static uint8_t lowpass;          // 0 off, 1 light, 2 strong
static uint8_t hdmi_audio = 1;
static uint8_t autoload = 1;     // start the last game
static uint8_t ss_slot;          // the menu's save state slot

static uint8_t tape_quiet;       // a tape going in without CLOAD"" typed for it (a blank one)

static int running;
static char status_msg[34];

static const char *cfg_name(void) { return "/oric/nextoric.cfg"; }
static int atoi_(const char *v) { int n = 0; while (*v >= '0' && *v <= '9') n = n * 10 + *v++ - '0'; return n; }
static int hex_(const char *v) { int n = 0; for (;; v++) { int c = tolower(*v); if (c >= '0' && c <= '9') n = n * 16 + c - '0'; else if (c >= 'a' && c <= 'f') n = n * 16 + c - 'a' + 10; else return n; } }

static const struct { const char *key; uint8_t *v; uint8_t max; } cfg_num[] = {
	{ "tape_loading", &tape_mode, 2 }, { "tape_autorun", &autorun, 1 }, { "tape_sound", &tape_vol, 2 },
	{ "disk_controller", &fdc, 2 }, { "disk_writes", &disk_write, 1 }, { "joystick_interface", &joyif, 2 },
	{ "megadrive_pads", &mdpad, 1 }, { "swap_ports", &joyswap, 1 }, { "fire_button", &fire_btn, NO_FIRE },
	{ "aspect43", &aspect43, 1 }, { "scanlines", &scanlines, 3 }, { "sound", &stereo, 2 }, { "lowpass", &lowpass, 2 },
	{ "hdmi_audio", &hdmi_audio, 1 }, { "autoload", &autoload, 1 }, { "next_keyboard_oric", &kb_oric, 1 },
	{ "last", &last_kind, 255 },
};
#define CFG_NUMS (sizeof(cfg_num) / sizeof(cfg_num[0]))

static void cfg_save(void)
{
	FIL fl; UINT n; char *line = (char *)scratch;
	if (f_open(&fl, cfg_name(), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
	snprintf_(line, sizeof(scratch), "model=%s\nhdmi_video=%s\nvga=%s\npad_keys=", model_cfg[model], hdmi720 ? "720p" : "480p",
	          vga_mode == 1 ? "31k" : vga_mode == 2 ? "15k" : "auto");
	for (int i = 0; i < PAD_BTNS; i++) { int l = strlen(line); snprintf_(line + l, sizeof(scratch) - l, "%x%s", pad_key[i], i < PAD_BTNS - 1 ? "," : "\n"); }
	for (int s = 0; s < PICKS; s++) { int l = strlen(line); snprintf_(line + l, sizeof(scratch) - l, "%s=%s\n", pick_key[s], path_[s]); }
	for (unsigned i = 0; i < CFG_NUMS; i++) { int l = strlen(line); snprintf_(line + l, sizeof(scratch) - l, "%s=%u\n", cfg_num[i].key, *cfg_num[i].v); }
	f_write(&fl, line, strlen(line), &n);
	f_close(&fl);
}

// The Next's own video setting (NextZXOS keeps it): scandoubler=0 is 15 kHz
// RGB for SCART, 1 is 31 kHz VGA (NEXTMegaCD's)
static __attribute__((noinline)) void next_cfg_load(void)
{
	FIL f; UINT n;
	if (f_open(&f, "0:/machines/next/config.ini", FA_READ) != FR_OK &&
	    f_open(&f, "1:/machines/next/config.ini", FA_READ) != FR_OK) return;
	char *data = (char *)scratch;
	f_read(&f, data, sizeof(scratch) - 1, &n);
	data[n] = 0;
	f_close(&f);
	for (char *l = data; *l; ) {
		char *e = strchr(l, '\n'); if (e) *e = 0;
		char *c = strchr(l, ';'); if (c) *c = 0;
		while (*l == ' ' || *l == '\t') l++;
		if (!memcmp(l, "scandoubler", 11)) {
			char *v = strchr(l, '=');
			if (v) { v++; while (*v == ' ') v++; next_rgb = *v == '0'; }
		}
		if (!e) break;
		l = e + 1;
	}
}

static __attribute__((noinline)) void cfg_load(void)
{
	FIL fl; UINT n;
	if (f_open(&fl, cfg_name(), FA_READ) != FR_OK) return;
	char *data = (char *)scratch;
	f_read(&fl, data, sizeof(scratch) - 1, &n);
	data[n] = 0;
	f_close(&fl);
	for (char *l = data; *l; ) {
		char *e = strchr(l, '\n'); if (e) *e = 0;
		char *r = strchr(l, '\r'); if (r) *r = 0;
		char *v = strchr(l, '=');
		if (v) {
			*v++ = 0;
			if (!strcmp(l, "model")) { for (int i = 0; i < MODELS; i++) if (!strcmp(v, model_cfg[i])) model = i; }
			else if (!strcmp(l, "hdmi_video")) hdmi720 = !strcmp(v, "720p");
			else if (!strcmp(l, "vga")) vga_mode = !strcmp(v, "31k") ? 1 : !strcmp(v, "15k") ? 2 : 0;
			else if (!strcmp(l, "pad_keys")) {
				for (int i = 0; i < PAD_BTNS && *v; i++) { pad_key[i] = hex_(v) & (KEY_SHIFT | KEY_CTRL | 0x1FF); while (*v && *v != ',') v++; if (*v) v++; }
			}
			else {
				for (int s = 0; s < PICKS; s++) if (!strcmp(l, pick_key[s])) strlcpy_(path_[s], v, PATH_LEN);
				for (unsigned i = 0; i < CFG_NUMS; i++) if (!strcmp(l, cfg_num[i].key)) { int x = atoi_(v); *cfg_num[i].v = x > cfg_num[i].max ? cfg_num[i].max : x; }
			}
		}
		if (!e) break;
		l = e + 1;
	}
}

// ------------------------------------------------------------ core control
static uint32_t cfg_shadow;

// 15 kHz RGB on the VGA connector (HDMI then 480p, without the menu)
static int vga_rgb(void) { return vga_mode == 2 || (vga_mode == 0 && next_rgb == 1); }

static void set_video(void)
{
	VIDEO = (scanlines & 3) | (aspect43 ? 8u : 0) | ((uint32_t)hdmi720 << 14);
	MISC  = (hdmi_audio ? 0 : MISC_DVI) | (vga_rgb() ? MISC_RGB15K : 0);
}

static void core_write(void)
{
	uint32_t c = cfg_shadow & (CC_RUN | CC_DL | CC_DL_SNA | CC_REWIND | CC_GROW);
	c |= CC_MODEL(model) | CC_TAPE(tape_mode) | CC_JOYIF(joyif) | CC_FDC(fdc) | CC_STEREO(stereo) |
	     CC_TAPEVOL(tape_vol) | CC_LOWPASS(lowpass);
	if (!autorun || tape_quiet) c |= CC_NOAUTORUN;
	if (mdpad)       c |= CC_MDPAD;
	if (joyswap)     c |= CC_JOYSWAP;
	if (!disk_write) c |= CC_DISKWP;
	if (osd_visible()) c |= CC_JOYOFF;
	cfg_shadow = c;
	CORE_CFG = c;
	uint16_t keys[PAD_BTNS];
	uint32_t c2 = fire_btn < NO_FIRE ? 1u << fire_btn : 0;
	memcpy(keys, pad_key, sizeof(keys));
	if (fire_btn < NO_FIRE) keys[fire_btn] = 0;       // Fire is only Fire
	for (int b = 8; b < PAD_BTNS; b++) if (keys[b]) c2 |= 1u << b;   // a key, so not the joystick's
	CORE_CFG2 = c2;
	input_pad_keys(keys);
	input_spectrum_keys(!kb_oric);
	input_pravetz(model == 2);
}

// ------------------------------------------------------------ the SRAM
static void sram_wait(void) { while (DL_BUSY & 1) ; }

// bytes from a file into the SRAM at a word address (an even byte in a
// word's low half); 0 if it could not be read whole
static int file_to_sram(FIL *f, uint32_t waddr, uint32_t size)
{
	UINT n;
	uint32_t a = 0;
	DL_ADDR = waddr;
	while (a < size) {
		uint32_t want = size - a > 2048 ? 2048 : size - a;
		if (f_read(f, scratch, want, &n) != FR_OK || !n) break;
		if (n & 1) scratch[n] = 0;
		for (UINT i = 0; i < n; i += 2) DL_DATA = scratch[i] | ((uint32_t)scratch[i + 1] << 8);
		a += n;
	}
	sram_wait();
	return a >= size;
}

static void zero_to_sram(uint32_t waddr, uint32_t words)
{
	DL_ADDR = waddr;
	while (words--) DL_DATA = 0;
	sram_wait();
}

static uint16_t sram_word(void)
{
	SRAM_RD = 0;
	sram_wait();
	return (uint16_t)SRAM_RD;
}

uint16_t sram_at(uint32_t waddr) { DL_ADDR = waddr; return sram_word(); }

// the three BASIC ROMs, from /oric
static int roms_load(void)
{
	FIL fl;
	char name[32];
	for (int m = 0; m < MODELS; m++) {
		snprintf_(name, sizeof(name), "/oric/%s", rom_file[m]);
		if (f_open(&fl, name, FA_READ) != FR_OK) {
			if (m == model) { snprintf_(status_msg, sizeof(status_msg), "Put %s in /oric", rom_file[m]); return 0; }
			continue;
		}
		int ok = f_size(&fl) >= 16384 && file_to_sram(&fl, SRAM_ROM(m), 16384);
		f_close(&fl);
		if (!ok && m == model) { snprintf_(status_msg, sizeof(status_msg), "%s is too short", rom_file[m]); return 0; }
	}
	return 1;
}

// ------------------------------------------------------------ the Oric
static void oric_reset(void)
{
	cfg_shadow &= ~CC_RUN;
	core_write();
	delay_ms(20);
	cfg_shadow |= CC_RUN;
	core_write();
}

// ------------------------------------------------------------ save states
// The core keeps four slots in the SRAM (MiSTer's DDR slots: a change
// counter, the size in 32-bit words, then the snapshot); here each slot
// is kept on the card as /oric/saves/<game>_<n>.ss, MiSTer's name, read back
// when the game is loaded.
static const char *basename_(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }

static void ss_name(char *b, int n, int slot)
{
	const char *g = last_kind < PICKS && path_[last_kind][0] ? basename_(path_[last_kind]) :
	                path_[P_DISKA][0] ? basename_(path_[P_DISKA]) : "oric";
	char base[64];
	strlcpy_(base, g, sizeof(base));
	char *d = strrchr(base, '.'); if (d) *d = 0;
	snprintf_(b, n, "/oric/saves/%s_%d.ss", base, slot + 1);
}

static void ss_load_files(void)
{
	FIL fl;
	char name[96];
	for (int s = 0; s < 4; s++) {
		ss_name(name, sizeof(name), s);
		int ok = 0;
		if (f_open(&fl, name, FA_READ) == FR_OK) {
			uint32_t size = f_size(&fl);
			ok = size >= 8 && size <= 0x20000 && file_to_sram(&fl, SRAM_SS(s), size);
			f_close(&fl);
		}
		if (!ok) zero_to_sram(SRAM_SS(s), 4);
	}
}

static void ss_save_file(int s)
{
	FIL fl; UINT n;
	char name[96];
	DL_ADDR = SRAM_SS(s);
	uint32_t h[4];
	for (int i = 0; i < 4; i++) h[i] = sram_word();
	uint32_t bytes = 8 + ((h[2] | (h[3] << 16)) << 2);
	if (bytes > 0x20000) return;
	f_mkdir("/oric/saves");
	ss_name(name, sizeof(name), s);
	if (f_open(&fl, name, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
	DL_ADDR = SRAM_SS(s);
	for (uint32_t a = 0; a < bytes; ) {
		uint32_t m = bytes - a > 2048 ? 2048 : bytes - a;
		for (uint32_t i = 0; i < m; i += 2) { uint16_t w = sram_word(); scratch[i] = w; scratch[i + 1] = w >> 8; }
		f_write(&fl, scratch, m, &n);
		a += m;
	}
	f_close(&fl);
}

static void ss_key(int load)
{
	// F1 F2 F3 F4 save, F5 F6 F7 F8 restore (rtl/savestate_hotkeys.v)
	static const uint8_t fkey[8] = { 0x05, 0x06, 0x04, 0x0C, 0x03, 0x0B, 0x83, 0x0A };
	input_tap(fkey[(load ? 4 : 0) + (ss_slot & 3)]);
}

// ------------------------------------------------------------ loading
// A blank tape in the core (or none, once one is taken out): the Oric goes
// on as it was, so a program just typed in can be saved
static void tape_blank(void)
{
	tape_quiet = 1;
	cfg_shadow = (cfg_shadow & ~CC_DL_SNA) | CC_DL;
	DL_LAST = 0;
	core_write();
	zero_to_sram(SRAM_FC, 1);
	delay_ms(1);
	cfg_shadow &= ~CC_DL;
	core_write();
	delay_ms(1);
	tape_quiet = 0;
	core_write();
}

// A tape or snapshot into the file cache, with the core's download bit up
// (MiSTer's ioctl): it rewinds, then types CLOAD"" (a tape) or restores
// the machine (a snapshot).
static int file_load(int kind, const char *path)
{
	FIL fl;
	if (f_open(&fl, path, FA_READ) != FR_OK) { strlcpy_(status_msg, "Can't open the file", sizeof(status_msg)); return 0; }
	uint32_t size = f_size(&fl), max = kind == P_SNA ? 196608 : TAPE_MAX;
	if (!size && kind == P_TAPE) { f_close(&fl); tape_blank(); goto loaded; }
	if (!size) { f_close(&fl); strlcpy_(status_msg, "The file is empty", sizeof(status_msg)); return 0; }
	if (size > max) { f_close(&fl); strlcpy_(status_msg, kind == P_SNA ? "Over 192 KB: not a snapshot" : "Over 160 KB: too big", sizeof(status_msg)); return 0; }
	cfg_shadow = (cfg_shadow & ~CC_DL_SNA) | CC_DL | (kind == P_SNA ? CC_DL_SNA : 0);
	DL_LAST = size - 1;
	core_write();
	int ok = file_to_sram(&fl, SRAM_FC, size);
	f_close(&fl);
	delay_ms(1);
	cfg_shadow &= ~CC_DL;
	core_write();
	if (!ok) { strlcpy_(status_msg, "Can't read the file", sizeof(status_msg)); return 0; }
loaded:
	last_kind = kind;
	ss_load_files();
	return 1;
}

static int mount_disk(int slot, const char *path)
{
	const char *why = 0;
	if (!disk_mount(slot, path, &why)) { strlcpy_(status_msg, why, sizeof(status_msg)); return 0; }
	if (last_kind != P_TAPE && last_kind != P_SNA) ss_load_files();
	return 1;
}

// load the ROMs, start the Oric, then the last game (disks, and the tape or
// snapshot that was loaded last)
static int oric_start(void)
{
	status_msg[0] = 0;
	running = 0;
	cfg_shadow &= ~CC_RUN;
	core_write();
	if (!roms_load()) return 0;
	for (int s = 0; s < 4; s++) zero_to_sram(SRAM_SS(s), 4);
	for (int d = 0; d < D_SLOTS; d++) {
		const char *p = path_[P_DISKA + d];
		if (!p[0]) { if (disk_mounted(d)) disk_unmount(d); continue; }
		if (!mount_disk(d, p)) path_[P_DISKA + d][0] = 0;
	}
	delay_ms(2);
	cfg_shadow |= CC_RUN;
	core_write();
	running = 1;
	if (autoload && (last_kind == P_TAPE || last_kind == P_SNA) && path_[last_kind][0]) {
		delay_ms(500);              // (the Oric's ROM up first: the tape's CLOAD"" is typed into BASIC)
		if (!file_load(last_kind, path_[last_kind])) path_[last_kind][0] = 0;
	}
	return 1;
}

// ------------------------------------------------------------ file list
// (NEXTMegaCD's: only the lines on the screen are held, a window of WIN
// entries in the scratch buffer, so a folder can hold any number of files)
#define WIN  13
#define SLOT 130
#define SLOTP(i) ((char *)scratch + (i) * SLOT)
#define WKEY  SLOTP(WIN)
#define WCAND SLOTP(WIN + 1)
#define FNAME(n) (SLOTP((n) - menu_top) + 1)
#define ISDIR(n) (SLOTP((n) - menu_top)[0] < 2)
#define ISEJECT(n) (SLOTP((n) - menu_top)[0] == 0 && !strcmp(FNAME(n), "\x01"))
#define ISNEW(n) (SLOTP((n) - menu_top)[0] == 0 && !strcmp(FNAME(n), "\x7F"))
static int menu_mode, menu_sel, menu_top;
static int file_count, wn, wrank;
static uint8_t wmode, wkeyed;
static char cur_dir[128] = "/oric";
static int pick;                  // what the file list is choosing

static char *mk_entry(char *e, int cls, const char *name) { e[0] = cls; strlcpy_(e + 1, name, SLOT - 1); return e; }
static int ecmp(const char *a, const char *b) { return a[0] != b[0] ? a[0] - b[0] : strcasecmp(a + 1, b + 1); }

static void win_add(int cls, const char *name)
{
	char *c = mk_entry(WCAND, cls, name);
	int i;
	file_count++;
	if (wkeyed) {
		int d = ecmp(c, WKEY);
		if (wmode == 2 ? d >= 0 : wmode ? d < 0 : d <= 0) { if (wmode != 2) wrank++; return; }
	}
	if (wmode != 2) {
		for (i = wn; i > 0 && ecmp(c, SLOTP(i - 1)) < 0; i--) ;
		if (i >= WIN) return;
		if (wn < WIN) wn++;
		memmove(SLOTP(i + 1), SLOTP(i), (wn - 1 - i) * SLOT);
	}
	else {
		for (i = 0; i < wn && ecmp(c, SLOTP(i)) > 0; i++) ;
		if (wn < WIN) { memmove(SLOTP(i + 1), SLOTP(i), (wn - i) * SLOT); wn++; }
		else { if (!i) return; i--; memmove(SLOTP(0), SLOTP(1), i * SLOT); }
	}
	memcpy(SLOTP(i), c, SLOT);
}

static int at_root(const char *p)
{
	if (p[0] && p[1] == ':') p += 2;
	return !p[0] || !strcmp(p, "/");
}
static int is_card_name(const char *n) { return n[0] >= '0' && n[0] < '0' + FF_VOLUMES && n[1] == ':' && !n[2]; }
// "SD card 0", or "SD0 part 2" for a card's further partitions
static const char *drive_name(const char *n)
{
	static char b[16];
	int v = n[0] - '0';
	if (v < 2) snprintf_(b, sizeof(b), "SD card %d", v);
	else snprintf_(b, sizeof(b), "SD%d part %d", VolToPart[v].pd, VolToPart[v].pt);
	return b;
}

static const char *const pick_ext[PICKS] = { ".tap", ".dsk", ".dsk", ".sna" };
static int ext_ok(const char *name)
{
	const char *e = strrchr(name, '.');
	return e && !strcasecmp(e, pick_ext[pick]);
}

static int pick_loaded(int p) { return (p == P_DISKA || p == P_DISKB) ? disk_mounted(p - P_DISKA) : p == P_TAPE ? path_[p][0] != 0 : 0; }

static void win_load(const char *key, int mode)
{
	DIR d; FILINFO fi;
	wkeyed = key != 0; wmode = mode;
	if (key) memmove(WKEY, key, SLOT);
	file_count = wn = wrank = 0;
	if (pick_loaded(pick)) win_add(0, "\x01");               // "Eject": sorts first
	if (pick == P_TAPE) win_add(0, "\x7F");                  // "New blank tape": after the parent folder and the drives
	if (!at_root(cur_dir)) win_add(0, "..");
	else {
		// at a drive's root: the other drives (cards and their further partitions)
		int here = (cur_dir[0] && cur_dir[1] == ':') ? cur_dir[0] - '0' : home_card;
		for (int v = 0; v < FF_VOLUMES; v++)
			if (card_ok[v] && v != here) { char dn[3] = { '0' + v, ':', 0 }; win_add(0, dn); }
	}
	if (f_opendir(&d, cur_dir[0] ? cur_dir : "/") != FR_OK) return;
	while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
		if (fi.fattrib & (AM_HID | AM_SYS)) continue;
		int dir = (fi.fattrib & AM_DIR) != 0;
		if (!dir && !ext_ok(fi.fname)) continue;
		win_add(dir ? 1 : 2, fi.fname);
	}
	f_closedir(&d);
}

static void win_start(const char *name)
{
	if (name) {
		win_load(mk_entry(WKEY, 2, name), 1);
		menu_top = wrank;
		if (wn) { menu_sel = menu_top; return; }
	}
	win_load(0, 0);
	menu_sel = menu_top = 0;
}

// ------------------------------------------------------------ menu
enum { M_MAIN, M_FILES, M_MACH, M_CTRL, M_PADS, M_VIDEO, M_SOUND };
enum { MI_TAPE, MI_DISKA, MI_DISKB, MI_SNA, MI_SAVE, MI_LOAD, MI_RESET, MI_MACH, MI_CTRL, MI_VIDEO, MI_SOUND, MI_AUTO, MI_EXIT, MAIN_ITEMS };
enum { HI_MODEL, HI_TAPE, HI_AUTORUN, HI_TVOL, HI_REWIND, HI_FDC, HI_DWRITE, HI_BACK, MACH_ITEMS };
enum { CI_JOYIF, CI_MDPAD, CI_SWAP, CI_NKB, CI_FIRE, CI_PADS, CI_DEFAULT, CI_BACK, CTRL_ITEMS };
enum { PI_BACK = PAD_BTNS, PADS_ITEMS };
enum { VI_HDMI, VI_SHAPE, VI_SCAN, VI_VGA, VI_BACK, VIDEO_ITEMS };
enum { SI_STEREO, SI_LOWPASS, SI_AUDIO, SI_BACK, SOUND_ITEMS };
static const uint8_t item_pick[4] = { P_TAPE, P_DISKA, P_DISKB, P_SNA };

static int scroll_t, scroll_on;
static int learning;              // 1: the Controls page waits for a pad button for Fire, 2: the Pad buttons page for a key
static uint8_t learn_bad;         // the key pressed isn't one of the Oric's
static const char *scrolled(const char *s, int room)
{
	int max = (int)strlen(s) - room;
	if (max <= 0) return s;
	scroll_on = 1;
	if (scroll_t > max + 10) scroll_t = 0;
	int pos = scroll_t < 5 ? 0 : scroll_t - 5;
	return s + (pos > max ? max : pos);
}

static void draw_title(const char *page)
{
	char line[40];
	const char *m = model_names[model];
	snprintf_(line, sizeof(line), " %s", page ? page : VERSION);
	int n = strlen(line), at = OSD_COLS - (int)strlen(m) - 1;
	if (n < at) { while (n < at) line[n++] = ' '; line[n] = 0; strlcat_(line, m, sizeof(line)); }
	osd_print(0, line, 0);
	osd_style(0, ST_TITLE);
}

static void draw_footer(const char *text, int warn)
{
	char line[40];
	snprintf_(line, sizeof(line), " %s", text);
	osd_print(15, line, 0);
	osd_style(15, warn ? ST_WARN : ST_FOOT);
}

static const char *const scan_names[4] = { "off", "light (25%)", "medium (50%)", "dark (75%)" };
static const char *const pick_names[PICKS] = { "Tape", "Disk A", "Disk B", "Snapshot" };
static const char *const tape_names[3] = { "fast", "ultra fast", "real time" };
static const char *const vol_names[3] = { "off", "low", "high" };
static const char *const fdc_names[3] = { "automatic", "off", "on" };
static const char *const joyif_names[3] = { "none", "PASE", "IJK" };
static const char *const btn_names[PAD_BTNS] = { "Button B", "Button C", "Button Z", "Button Y", "Button X", "Button A", "Start", "Mode",
                                                 "Right", "Left", "Down", "Up" };
static const char *const stereo_names[3] = { "mono", "stereo (ABC)", "stereo (ACB)" };
static const char *const lp_names[3] = { "off", "light", "strong" };
// the Pad buttons page's buttons, in the order shown
static const uint8_t ctrl_btn[PAD_BTNS] = { 11, 10, 9, 8, 0, 1, 5, 4, 3, 2, 6, 7 };   // Up Down Left Right B C A X Y Z Start Mode

// a key's name, for the Pad buttons page; 0 if it does nothing on the Oric
// (rtl/keyboard.sv, which doesn't look at E0, and rtl/savestate_hotkeys.v)
static const char *key_name(uint16_t k)
{
	static char b[20];
	static const struct { uint8_t code; const char *name; } named[] = {
		{ 0x29, "Space" }, { 0x5A, "Return" }, { 0x76, "Esc" }, { 0x14, "Ctrl" }, { 0x12, "Left Shift" }, { 0x59, "Right Shift" },
		{ 0x11, "Funct" }, { 0x66, "Delete" }, { 0x71, "Delete" }, { 0x75, "Up arrow" }, { 0x72, "Down arrow" }, { 0x6B, "Left arrow" },
		{ 0x74, "Right arrow" }, { 0x09, "Break (NMI)" }, { 0x78, "Reset" }, { 0x52, "\"" } };   // (the last on the Pravetz only)
	static const uint8_t states[8] = { 0x05, 0x06, 0x04, 0x0C, 0x03, 0x0B, 0x83, 0x0A };         // F1-F8
	static const uint8_t codes[36] = {
		0x1C,0x32,0x21,0x23,0x24,0x2B,0x34,0x33,0x43,0x3B,0x42,0x4B,0x3A,0x31,0x44,0x4D,0x15,0x2D,
		0x1B,0x2C,0x3C,0x2A,0x1D,0x22,0x35,0x1A,0x45,0x16,0x1E,0x26,0x25,0x2E,0x36,0x3D,0x3E,0x46 };
	const char *n = 0;
	char c = input_key_char(k & (KEY_SHIFT | KEY_CTRL | 0xFF)), one[2] = { 0, 0 };
	uint8_t code = (uint8_t)k;
	if (c) k = 0;                               // (its Shift is part of the symbol)
	else c = input_key_char(code);
	for (int i = 0; i < 36 && !c; i++) if (codes[i] == code) c = i < 26 ? 'A' + i : '0' + i - 26;
	if (c) { one[0] = c; n = one; }
	for (unsigned i = 0; i < sizeof(named) / sizeof(named[0]) && !n; i++) if (named[i].code == code) n = named[i].name;
	if (n) { snprintf_(b, sizeof(b), "%s%s", k & KEY_SHIFT ? "Shift + " : k & KEY_CTRL ? "Ctrl + " : "", n); return b; }
	for (int i = 0; i < 8; i++) if (states[i] == code && !(k & 0x100)) { snprintf_(b, sizeof(b), "%s state %d", i < 4 ? "Save" : "Load", (i & 3) + 1); return b; }
	return 0;
}

static void draw_menu(void)
{
	char v[40];
	osd_clear();
	scroll_on = 0;
	if (menu_mode == M_MAIN) {
		draw_title(0);
		for (int i = 0; i < MAIN_ITEMS; i++) {
			int sel = i == menu_sel, l = 1 + i;
			switch (i) {
			case MI_TAPE: case MI_DISKA: case MI_DISKB: case MI_SNA: {
				int p = item_pick[i];
				const char *g = pick_loaded(p) || (p == P_SNA && path_[p][0]) ? basename_(path_[p]) : p == P_SNA ? "load one" : "empty";
				osd_item(l, p == P_TAPE ? IC_TRACK : p == P_SNA ? IC_FILE : IC_FLOPPY, pick_names[p], sel ? scrolled(g, 18) : g, sel, 0);
				break; }
			case MI_SAVE:  snprintf_(v, sizeof(v), "slot %d", ss_slot + 1); osd_item(l, IC_RAM, "Save state", v, sel, 1); break;
			case MI_LOAD:  snprintf_(v, sizeof(v), "slot %d", ss_slot + 1); osd_item(l, IC_RAM, "Load state", v, sel, 1); break;
			case MI_RESET: osd_item(l, IC_RESET, "Reset the Oric", 0, sel, 0); break;
			case MI_MACH:  osd_item(l, IC_MACHINE, "Machine", model_names[model], sel, 0); break;
			case MI_CTRL:  osd_item(l, IC_JOYSTICK, "Controls", 0, sel, 0); break;
			case MI_VIDEO: osd_item(l, IC_VIDEO, "Picture", 0, sel, 0); break;
			case MI_SOUND: osd_item(l, IC_AUDIO, "Sound", 0, sel, 0); break;
			case MI_AUTO:  osd_item(l, IC_TRACK, "At start", autoload ? "the last game" : "BASIC", sel, 1); break;
			case MI_EXIT:  osd_item(l, IC_EXIT, "Exit menu", 0, sel, 0); break;
			}
		}
		osd_rule(1 + MI_SNA); osd_rule(1 + MI_RESET); osd_rule(1 + MI_AUTO);
		if (!sd_mounted) draw_footer("No SD card (FAT32 or exFAT)", 1);
		else if (status_msg[0]) draw_footer(status_msg, 1);
		else if (menu_sel == MI_SAVE || menu_sel == MI_LOAD) draw_footer("\x1e \x1f slot   Enter save/load", 0);
		else if (menu_sel == MI_AUTO) draw_footer("\x1e \x1f change   Esc close", 0);
		else if (menu_sel <= MI_DISKB && pick_loaded(item_pick[menu_sel])) draw_footer("\x1e eject   Enter change", 0);
		else draw_footer("Enter select   Esc close", 0);
	}
	else if (menu_mode == M_MACH) {
		draw_title("Machine");
		osd_item(1 + HI_MODEL,   IC_MACHINE, "Model", model_names[model], menu_sel == HI_MODEL, 1);
		osd_item(1 + HI_TAPE,    IC_TRACK, "Tape loading", tape_names[tape_mode], menu_sel == HI_TAPE, 1);
		osd_item(1 + HI_AUTORUN, IC_TRACK, "Tape autorun", autorun ? "on" : "off", menu_sel == HI_AUTORUN, 1);
		osd_item(1 + HI_TVOL,    IC_AUDIO, "Tape sound", vol_names[tape_vol], menu_sel == HI_TVOL, 1);
		osd_item(1 + HI_REWIND,  IC_TRACK, "Rewind the tape", 0, menu_sel == HI_REWIND, 0);
		osd_item(1 + HI_FDC,     IC_FLOPPY, "Disk controller", fdc_names[fdc], menu_sel == HI_FDC, 1);
		osd_item(1 + HI_DWRITE,  IC_FLOPPY, "Disk writes", disk_write ? "allowed" : "off (protected)", menu_sel == HI_DWRITE, 1);
		osd_item(1 + HI_BACK,    IC_EXIT, "Back", 0, menu_sel == HI_BACK, 0);
		osd_rule(1 + HI_MODEL); osd_rule(1 + HI_REWIND); osd_rule(1 + HI_DWRITE);
		if (status_msg[0]) draw_footer(status_msg, 1);
		else draw_footer(menu_sel == HI_MODEL || menu_sel == HI_FDC ? "Resets the Oric" : menu_sel == HI_BACK || menu_sel == HI_REWIND ? "Enter select   Esc back" : "\x1e \x1f change   Esc back", 0);
	}
	else if (menu_mode == M_CTRL) {
		draw_title("Controls");
		osd_item(1 + CI_JOYIF, IC_JOYSTICK, "Joystick interface", joyif_names[joyif], menu_sel == CI_JOYIF, 1);
		osd_item(1 + CI_MDPAD, IC_JOYSTICK, "Mega Drive pads", mdpad ? "on" : "off", menu_sel == CI_MDPAD, 1);
		osd_item(1 + CI_SWAP,  IC_JOYSTICK, "Player 1", joyswap ? "right port" : "left port", menu_sel == CI_SWAP, 1);
		osd_item(1 + CI_NKB,   IC_KEYBOARD, "Next keyboard", kb_oric ? "Oric" : "Spectrum", menu_sel == CI_NKB, 1);
		osd_item(1 + CI_FIRE,  IC_JOYSTICK, "Fire", learning == 1 ? "press a button" : fire_btn < NO_FIRE ? btn_names[fire_btn] : "none", menu_sel == CI_FIRE, 0);
		osd_item(1 + CI_PADS,  IC_KEYBOARD, "Pad buttons as keys", 0, menu_sel == CI_PADS, 0);
		osd_item(1 + CI_DEFAULT, IC_RESET, "Default buttons", 0, menu_sel == CI_DEFAULT, 0);
		osd_item(1 + CI_BACK, IC_EXIT, "Back", 0, menu_sel == CI_BACK, 0);
		osd_rule(1 + CI_NKB); osd_rule(1 + CI_DEFAULT);
		draw_footer(learning == 1 ? "Press the pad button for Fire" : menu_sel == CI_FIRE ? "Enter, press a button  \x1e none" :
		            menu_sel > CI_FIRE ? "Enter select   Esc back" : "\x1e \x1f change   Esc back", 0);
	}
	else if (menu_mode == M_PADS) {
		draw_title("Pad buttons");
		for (int i = 0; i < PAD_BTNS; i++) {
			int b = ctrl_btn[i], sel = menu_sel == i;
			const char *n = sel && learning == 2 ? "press a key" : b < NO_FIRE && b == fire_btn ? "Fire" : pad_key[b] ? key_name(pad_key[b]) : b >= 8 ? "joystick" : "none";
			osd_item(1 + i, b >= 8 ? IC_JOYSTICK : IC_KEYBOARD, btn_names[b], n ? n : "none", sel, 0);
			if (!mdpad && b >= 2 && b < 8 && !sel) osd_style(1 + i, ST_DIM);
		}
		osd_item(1 + PI_BACK, IC_EXIT, "Back", 0, menu_sel == PI_BACK, 0);
		osd_rule(4); osd_rule(PAD_BTNS);
		draw_footer(learning == 2 ? (learn_bad ? "Not an Oric key: try another" : "Press the key for this button") : menu_sel == PI_BACK ? "Enter select   Esc back" :
		            ctrl_btn[menu_sel] >= 8 ? "Enter set a key   \x1e joystick" : "Enter set a key   \x1e none", learn_bad);
	}
	else if (menu_mode == M_VIDEO) {
		int rgb = vga_rgb(), m720 = hdmi720 && !rgb;
		draw_title("Picture");
		osd_item(1 + VI_HDMI, IC_VIDEO, "HDMI video", rgb ? "480p (VGA is 15 kHz)" : hdmi720 ? "720p (VGA off)" : "480p", menu_sel == VI_HDMI, !rgb);
		if (rgb) osd_style(1 + VI_HDMI, ST_DIM);
		osd_item(1 + VI_SHAPE, IC_VIDEO, "Shape", m720 ? (aspect43 ? "TV (4:3)" : "sharp, square") : "(720p only)", menu_sel == VI_SHAPE, m720);
		if (!m720) osd_style(1 + VI_SHAPE, ST_DIM);
		osd_item(1 + VI_SCAN, IC_VIDEO, "Scanlines", m720 ? scan_names[scanlines & 3] : "(720p only)", menu_sel == VI_SCAN, m720);
		if (!m720) osd_style(1 + VI_SCAN, ST_DIM);
		osd_item(1 + VI_VGA, IC_VIDEO, "VGA", vga_mode == 1 ? "31 kHz" : vga_mode == 2 ? "15 kHz RGB" : rgb ? "as Next: RGB" : "as Next: 31 kHz", menu_sel == VI_VGA, 1);
		osd_item(1 + VI_BACK, IC_EXIT, "Back", 0, menu_sel == VI_BACK, 0);
		osd_rule(1 + VI_VGA);
		snprintf_(v, sizeof(v), "%s   (%u lines a frame)", menu_sel == VI_BACK ? "Esc back" : "\x1e \x1f change", (unsigned)(CORE_STAT2 & 0x1FF));
		draw_footer(v, 0);
	}
	else if (menu_mode == M_SOUND) {
		draw_title("Sound");
		osd_item(1 + SI_STEREO,  IC_AUDIO, "Sound", stereo_names[stereo], menu_sel == SI_STEREO, 1);
		osd_item(1 + SI_LOWPASS, IC_AUDIO, "Low-pass filter", lp_names[lowpass], menu_sel == SI_LOWPASS, 1);
		osd_item(1 + SI_AUDIO,   IC_AUDIO, "HDMI audio", hdmi_audio ? "on" : "off (DVI)", menu_sel == SI_AUDIO, 1);
		osd_item(1 + SI_BACK,    IC_EXIT, "Back", 0, menu_sel == SI_BACK, 0);
		osd_rule(1 + SI_AUDIO);
		draw_footer(menu_sel == SI_BACK ? "Enter select   Esc back" : "\x1e \x1f change   Esc back", 0);
	}
	else {
		char t[40];
		snprintf_(t, sizeof(t), "Choose: %s", pick_names[pick]);
		draw_title(t);
		for (int i = 0; i < 13; i++) {
			int n = menu_top + i;
			if (i >= wn) break;
			const char *ic = ISEJECT(n) ? IC_EJECT : ISNEW(n) ? IC_TRACK : ISDIR(n) ? (strcmp(FNAME(n), "..") ? IC_FOLDER : IC_PARENT) : pick == P_TAPE ? IC_TRACK : pick == P_SNA ? IC_FILE : IC_FLOPPY;
			const char *nm = ISEJECT(n) ? (pick == P_TAPE ? "Take the tape out" : "Eject the disk") : ISNEW(n) ? "New blank tape" : !strcmp(FNAME(n), "..") ? "Parent folder" :
			                 is_card_name(FNAME(n)) ? drive_name(FNAME(n)) : FNAME(n);
			if (n == menu_sel) {
				strlcpy_(v, scrolled(nm, 28), 29);
				nm = v;
			}
			osd_item(2 + i, ic, nm, 0, n == menu_sel, 0);
		}
		osd_scrollbar(2, 13, menu_top, 13, file_count);
		snprintf_(v, sizeof(v), " %s", cur_dir[0] ? cur_dir : "/");
		osd_print(1, v, 0);
		osd_style(1, ST_DIM);
		osd_rule(1);
		if (!file_count) osd_item(3, 0, pick == P_SNA ? "No snapshots here" : "No disk images here", 0, 0, 0);
		draw_footer(pick == P_TAPE ? ".tap tapes" : pick == P_SNA ? ".sna snapshots" : ".dsk disks", 0);
	}
	osd_update();
}

static void menu_open(void)
{
	input_release_all();
	menu_mode = M_MAIN; menu_sel = 0; learning = 0; learn_bad = 0;
	osd_show(1);
	core_write();               // (the joysticks held off)
	draw_menu();
}

static void menu_close(void)
{
	learning = learn_bad = 0;
	input_pad_learn(0); input_learn_key(0);
	osd_show(0);
	core_write();
}

static void open_files(int p)
{
	pick = p;
	menu_mode = M_FILES;
	const char *path = path_[p];
	if (path[0]) {
		strlcpy_(cur_dir, path, sizeof(cur_dir));
		char *s = strrchr(cur_dir, '/'); if (s) *s = 0; else cur_dir[0] = 0;
		DIR d; if (f_opendir(&d, cur_dir[0] ? cur_dir : "/") != FR_OK) strcpy(cur_dir, "/oric"); else f_closedir(&d);
	}
	win_start(path[0] ? basename_(path) : 0);
}

static int menu_sel_of_pick(int p)
{
	for (int i = 0; i < 4; i++) if (item_pick[i] == p) return i;
	return 0;
}

static void unload(int p)
{
	if (p == P_DISKA || p == P_DISKB) disk_unmount(p - P_DISKA);
	else if (p == P_TAPE) tape_blank();
	path_[p][0] = 0;
	if (last_kind == p) last_kind = 0xFF;
	cfg_save();
}

static __attribute__((noinline)) void menu_key(int k)
{
	scroll_t = 0;
	if (menu_mode == M_MAIN) {
		switch (k) {
		case MK_UP:   menu_sel = (menu_sel + MAIN_ITEMS - 1) % MAIN_ITEMS; break;
		case MK_DOWN: menu_sel = (menu_sel + 1) % MAIN_ITEMS; break;
		case MK_ESC: case MK_BACK: menu_close(); return;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			status_msg[0] = 0;
			switch (menu_sel) {
			case MI_TAPE: case MI_DISKA: case MI_DISKB: case MI_SNA:
				if (k == MK_ENTER || k == MK_RIGHT) open_files(item_pick[menu_sel]);
				// left ejects the disk or takes the tape out straight from here
				else if (pick_loaded(item_pick[menu_sel])) unload(item_pick[menu_sel]);
				break;
			case MI_SAVE: case MI_LOAD:
				if (k != MK_ENTER) { ss_slot = (ss_slot + (k == MK_LEFT ? 3 : 1)) & 3; break; }
				if (!(CORE_STAT & (1u << 12))) { strlcpy_(status_msg, "Load a tape, disk or snapshot first", sizeof(status_msg)); break; }
				ss_key(menu_sel == MI_LOAD);
				if (menu_sel == MI_LOAD) { menu_close(); return; }
				strlcpy_(status_msg, "Saving...", sizeof(status_msg));
				break;
			case MI_RESET: if (k == MK_ENTER) { if (running) oric_reset(); else oric_start(); menu_close(); return; } break;
			case MI_MACH:  if (k == MK_ENTER || k == MK_RIGHT) { menu_mode = M_MACH; menu_sel = 0; } break;
			case MI_CTRL:  if (k == MK_ENTER || k == MK_RIGHT) { menu_mode = M_CTRL; menu_sel = 0; } break;
			case MI_VIDEO: if (k == MK_ENTER || k == MK_RIGHT) { menu_mode = M_VIDEO; menu_sel = 0; } break;
			case MI_SOUND: if (k == MK_ENTER || k == MK_RIGHT) { menu_mode = M_SOUND; menu_sel = 0; } break;
			case MI_AUTO:  autoload = !autoload; cfg_save(); break;
			case MI_EXIT:  if (k == MK_ENTER) { menu_close(); return; } break;
			}
			break;
		}
	}
	else if (menu_mode == M_MACH) {
		int d = k == MK_LEFT ? -1 : 1;
		switch (k) {
		case MK_UP:   menu_sel = (menu_sel + MACH_ITEMS - 1) % MACH_ITEMS; break;
		case MK_DOWN: menu_sel = (menu_sel + 1) % MACH_ITEMS; break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_MACH; break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			switch (menu_sel) {
			case HI_MODEL:
				model = (model + (d < 0 ? MODELS - 1 : 1)) % MODELS;
				cfg_save();
				draw_footer("Starting...", 0); osd_update();
				if (running) { core_write(); if (roms_load()) oric_reset(); } else oric_start();
				break;
			case HI_TAPE:    tape_mode = (tape_mode + (d < 0 ? 2 : 1)) % 3; break;
			case HI_AUTORUN: autorun = !autorun; break;
			case HI_TVOL:    tape_vol = (tape_vol + (d < 0 ? 2 : 1)) % 3; break;
			case HI_REWIND:
				if (k != MK_ENTER) break;
				cfg_shadow |= CC_REWIND; core_write(); delay_ms(5); cfg_shadow &= ~CC_REWIND;
				strlcpy_(status_msg, "Tape rewound", sizeof(status_msg));
				break;
			case HI_FDC:     fdc = (fdc + (d < 0 ? 2 : 1)) % 3; core_write(); oric_reset(); break;
			case HI_DWRITE:  disk_write = !disk_write; break;
			case HI_BACK:    if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_MACH; } break;
			}
			core_write(); cfg_save();
			break;
		}
	}
	else if (menu_mode == M_CTRL || menu_mode == M_PADS) {
		int d = k == MK_LEFT ? -1 : 1, items = menu_mode == M_CTRL ? CTRL_ITEMS : PADS_ITEMS;
		if (learning) {
			// (Esc stops waiting; anything else is ignored until the press comes)
			if (k == MK_ESC || k == MK_BACK) { learning = learn_bad = 0; input_pad_learn(0); input_learn_key(0); }
			draw_menu();
			return;
		}
		switch (k) {
		case MK_UP:   menu_sel = (menu_sel + items - 1) % items; break;
		case MK_DOWN: menu_sel = (menu_sel + 1) % items; break;
		case MK_ESC: case MK_BACK:
			if (menu_mode == M_PADS) { menu_mode = M_CTRL; menu_sel = CI_PADS; }
			else { menu_mode = M_MAIN; menu_sel = MI_CTRL; }
			break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			if (menu_mode == M_PADS) {
				if (menu_sel == PI_BACK) { if (k == MK_ENTER) { menu_mode = M_CTRL; menu_sel = CI_PADS; } break; }
				int b = ctrl_btn[menu_sel];
				if (k == MK_ENTER) { learning = 2; learn_bad = 0; input_learn_key(1); break; }
				if (k != MK_LEFT) break;
				pad_key[b] = 0;
				if (b == fire_btn) fire_btn = NO_FIRE;   // (NO_FIRE is Right's number too: no harm here)
			}
			else if (menu_sel == CI_JOYIF) joyif = (joyif + (d < 0 ? 2 : 1)) % 3;
			else if (menu_sel == CI_MDPAD) mdpad = !mdpad;
			else if (menu_sel == CI_SWAP)  joyswap = !joyswap;
			else if (menu_sel == CI_NKB)   { input_membrane_release(); kb_oric = !kb_oric; }
			else if (menu_sel == CI_FIRE)  { if (k == MK_ENTER) { learning = 1; input_pad_learn(1); } else if (k == MK_LEFT) fire_btn = NO_FIRE; }
			else if (menu_sel == CI_PADS)  { if (k != MK_LEFT) { menu_mode = M_PADS; menu_sel = 0; } break; }
			else if (menu_sel == CI_DEFAULT) { if (k == MK_ENTER) { memcpy(pad_key, key_default, sizeof(pad_key)); fire_btn = 0; } }
			else if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_CTRL; }
			core_write(); cfg_save();
			break;
		}
	}
	else if (menu_mode == M_VIDEO) {
		int d = k == MK_LEFT ? -1 : 1, rgb = vga_rgb();
		switch (k) {
		case MK_UP:   do menu_sel = (menu_sel + VIDEO_ITEMS - 1) % VIDEO_ITEMS;
		              while ((menu_sel == VI_HDMI && rgb) || ((menu_sel == VI_SCAN || menu_sel == VI_SHAPE) && (rgb || !hdmi720))); break;
		case MK_DOWN: do menu_sel = (menu_sel + 1) % VIDEO_ITEMS;
		              while ((menu_sel == VI_HDMI && rgb) || ((menu_sel == VI_SCAN || menu_sel == VI_SHAPE) && (rgb || !hdmi720))); break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_VIDEO; break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			switch (menu_sel) {
			case VI_HDMI:  if (!rgb) hdmi720 = !hdmi720; break;
			case VI_SHAPE: if (hdmi720 && !rgb) aspect43 = !aspect43; break;
			case VI_SCAN:  if (hdmi720 && !rgb) scanlines = (scanlines + d) & 3; break;
			case VI_VGA:   vga_mode = (vga_mode + (d < 0 ? 2 : 1)) % 3; break;
			case VI_BACK:  if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_VIDEO; } break;
			}
			set_video(); cfg_save();
			break;
		}
	}
	else if (menu_mode == M_SOUND) {
		int d = k == MK_LEFT ? -1 : 1;
		switch (k) {
		case MK_UP:   menu_sel = (menu_sel + SOUND_ITEMS - 1) % SOUND_ITEMS; break;
		case MK_DOWN: menu_sel = (menu_sel + 1) % SOUND_ITEMS; break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_SOUND; break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			switch (menu_sel) {
			case SI_STEREO:  stereo = (stereo + (d < 0 ? 2 : 1)) % 3; break;
			case SI_LOWPASS: lowpass = (lowpass + (d < 0 ? 2 : 1)) % 3; break;
			case SI_AUDIO:   hdmi_audio = !hdmi_audio; set_video(); break;
			case SI_BACK:    if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_SOUND; } break;
			}
			core_write(); cfg_save();
			break;
		}
	}
	else {
		switch (k) {
		case MK_UP:
			if (menu_sel <= 0) break;
			if (--menu_sel < menu_top) {
				int e = menu_top + wn - 1;
				win_load(SLOTP(wn - 1), 2); menu_top = e - wn;
				if (wn < WIN) { win_load(0, 0); menu_top = 0; }
			}
			break;
		case MK_DOWN:
			if (menu_sel >= file_count - 1) break;
			if (++menu_sel >= menu_top + wn) { win_load(SLOTP(0), 0); menu_top++; }
			break;
		case MK_LEFT:
			if (menu_top < WIN) win_start(0);
			else { win_load(SLOTP(0), 2); menu_top -= wn; menu_sel = menu_top; }
			break;
		case MK_RIGHT:
			if (menu_top + wn < file_count) { menu_top += wn; win_load(SLOTP(wn - 1), 0); menu_sel = menu_top; }
			else if (file_count) menu_sel = file_count - 1;
			break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = menu_sel_of_pick(pick); break;
		case MK_ENTER:
			if (!file_count) break;
			if (ISEJECT(menu_sel)) {
				unload(pick);
				menu_mode = M_MAIN; menu_sel = menu_sel_of_pick(pick);
			}
			else if (ISDIR(menu_sel) && !ISNEW(menu_sel)) {
				if (!strcmp(FNAME(menu_sel), "..")) { char *s = strrchr(cur_dir, '/'); if (s) *s = 0; }
				else if (is_card_name(FNAME(menu_sel))) strlcpy_(cur_dir, FNAME(menu_sel), sizeof(cur_dir));
				else { strlcat_(cur_dir, "/", sizeof(cur_dir)); strlcat_(cur_dir, FNAME(menu_sel), sizeof(cur_dir)); }
				win_start(0);
			}
			else {
				static char path[PATH_LEN];
				int p = pick, fresh = ISNEW(menu_sel);
				if (!fresh) snprintf_(path, sizeof(path), "%s/%s", cur_dir, FNAME(menu_sel));
				draw_footer("Loading...", 0); osd_update();
				status_msg[0] = 0;
				menu_mode = M_MAIN; menu_sel = menu_sel_of_pick(p);
				if (fresh) {
					FIL f;
					if (tape_create(&f, path, sizeof(path), cur_dir, "blank") != FR_OK || f_close(&f) != FR_OK) {
						strlcpy_(status_msg, "Can't make a tape here", sizeof(status_msg));
						break;
					}
				}
				if (!running && !oric_start()) break;
				int ok = (p == P_DISKA || p == P_DISKB) ? mount_disk(p - P_DISKA, path) : file_load(p, path);
				if (ok) {
					strlcpy_(path_[p], path, PATH_LEN);
					// a disk in drive A: the Oric starts again, so the Microdisc boots it
					if (p == P_DISKA) { last_kind = P_DISKA; oric_reset(); }
					cfg_save();
					menu_close();
					return;
				}
				if (p != P_SNA) path_[p][0] = 0;
			}
			break;
		default:
			if (k > 0 && k < 0x100) { char l[2] = { (char)k, 0 }; win_start(l); }
			break;
		}
	}
	draw_menu();
}

// The menu with a joystick: directions move (repeating while held),
// fire 1 = Enter, fire 2 = back.  Either port.
static void joy_menu_poll(void)
{
	static uint32_t prev, t_next;
	uint32_t in = INPUTS, j = (in & 0x3F) | ((in >> 8) & 0x3F);
	uint32_t now = millis(), pressed = j & ~prev;
	prev = j;
	if (learning || input_pads_held()) return;
	if (pressed & 0x08) input_menu_push(MK_UP);
	if (pressed & 0x04) input_menu_push(MK_DOWN);
	if (pressed & 0x02) input_menu_push(MK_LEFT);
	if (pressed & 0x01) input_menu_push(MK_RIGHT);
	if (pressed & 0x10) input_menu_push(MK_ENTER);
	if (pressed & 0x20) input_menu_push(MK_ESC);
	if (pressed & 0x0F) t_next = now + 400;
	else if ((j & 0x0C) && (int32_t)(now - t_next) >= 0) {
		input_menu_push((j & 0x08) ? MK_UP : MK_DOWN);
		t_next = now + 80;
	}
}

// what the menu waits for: a pad button (Fire) or a key
static void learn_poll(void)
{
	if (learning == 1) {
		int b = input_pad_learnt();
		if (b < 0) return;
		fire_btn = b;
	}
	else if (learning == 2) {
		int k = input_learnt_key();
		if (!k) return;
		if (!key_name(k)) { learn_bad = 1; input_learn_key(1); draw_menu(); return; }
		int b = ctrl_btn[menu_sel];
		pad_key[b] = k;
		if (b == fire_btn) fire_btn = NO_FIRE;       // this button is a key now
	}
	else return;
	learning = learn_bad = 0;
	core_write(); cfg_save();
	draw_menu();
}

// the save state engine's messages: a slot saved goes to the card
static void ss_poll(void)
{
	static uint32_t seen;
	uint32_t st = CORE_STAT;
	if (((st ^ seen) & 0x100) == 0) return;
	seen = st;
	int m = st & 0xFF;
	if (m >= 1 && m <= 4) { ss_save_file(m - 1); snprintf_(status_msg, sizeof(status_msg), "Saved state %d", m); }
	else if (m >= 5 && m <= 8) snprintf_(status_msg, sizeof(status_msg), "Restored state %d", m - 4);
	else if (m == 9) strlcpy_(status_msg, "That slot is empty", sizeof(status_msg));
	if (osd_visible()) draw_menu();
}

// the programs the Oric has saved, once the cassette motor stops: onto the
// tape that is in, or each into a new file (tape.c)
static void tape_poll(void)
{
	static uint32_t seen, t;
	static char file[PATH_LEN];
	uint32_t count = CORE_STAT3 & (SAVE_BYTES - 1);
	if (count != seen) { seen = count; t = millis(); return; }
	if (!tape_waiting(count) || (CORE_STAT & (1u << 11)) || millis() - t < 50) return;
	int how = tape_save(count, path_[P_TAPE], file, sizeof(file));
	if (how == TS_NONE) return;
	if (how == TS_ADDED) {
		// the core's copy of the tape: the same, but longer
		FIL fl;
		if (f_open(&fl, file, FA_READ) == FR_OK) {
			uint32_t size = f_size(&fl);
			if (file_to_sram(&fl, SRAM_FC, size)) {
				DL_LAST = size - 1;
				cfg_shadow = (cfg_shadow & ~CC_DL_SNA) | CC_GROW;
				core_write();
				cfg_shadow |= CC_DL;  core_write();
				delay_ms(1);
				cfg_shadow &= ~CC_DL; core_write();
				delay_ms(1);
				cfg_shadow &= ~CC_GROW;
				core_write();
			}
			f_close(&fl);
		}
	}
	if (how == TS_CUT) strlcpy_(status_msg, "The save was cut short", sizeof(status_msg));
	else if (how == TS_FAIL) strlcpy_(status_msg, "Can't save: is the card full?", sizeof(status_msg));
	else snprintf_(status_msg, sizeof(status_msg), how == TS_NEW ? "New tape: %s" : "Saved on %s", basename_(file));
	// (the file list's lines were in the scratch buffer)
	if (osd_visible()) { if (menu_mode == M_FILES) win_start(0); draw_menu(); }
	else if (how == TS_FAIL) menu_open();
}

// ------------------------------------------------------------ main
static __attribute__((noinline)) void pick_home_card(void)
{
	FILINFO fi;
	int has0 = card_ok[0] && f_stat("0:/oric", &fi) == FR_OK;
	int has1 = card_ok[1] && f_stat("1:/oric", &fi) == FR_OK;
	home_card = (!has0 && has1) || (!card_ok[0] && card_ok[1]);
	f_chdrive(home_card ? "1:" : "0:");
}

int main(void)
{
	POST = 0x01;
	printf_("\n" VERSION "\n");
	CORE_CFG = 0;
	set_video();
	osd_show(0);
	input_init();

	for (int tries = 0; tries < 3 && !card_ok[0]; tries++) {
		card_ok[0] = f_mount(&fs[0], "0:", 1) == FR_OK;
		if (!card_ok[0]) delay_ms(200);
	}
	card_ok[1] = f_mount(&fs[1], "1:", 1) == FR_OK;
	// a card's further partitions (an exFAT one beside the Next's FAT32 one, say);
	// none on a card without a partition table
	for (int v = 2; v < FF_VOLUMES; v++) {
		int c = VolToPart[v].pd;
		if (!card_ok[c] || fs[c].volbase == 0) continue;
		char dn[3] = { '0' + v, ':', 0 };
		card_ok[v] = f_mount(&fs[v], dn, 1) == FR_OK;
		if (card_ok[v] && fs[v].volbase == fs[c].volbase) { f_unmount(dn); card_ok[v] = 0; }   // the card's first again
		if (card_ok[v]) printf_("sd: SD%d part %d mounted\n", c, VolToPart[v].pt);
	}
	sd_mounted = card_ok[0] | card_ok[1];
	pick_home_card();
	POST = sd_mounted ? 0x02 : 0x42;
	if (sd_mounted) { next_cfg_load(); cfg_load(); }
	if (!autoload) { for (int s = 0; s < PICKS; s++) path_[s][0] = 0; last_kind = 0xFF; }
	set_video();
	core_write();

	int ok = sd_mounted && oric_start();
	if (!ok || status_msg[0]) menu_open();

	input_pads(1);
	for (;;) {
		input_poll();
		disk_poll();
		ss_poll();
		tape_poll();
		POST = 0x80 | ((millis() >> 9) & 0x3F);
		if (input_take_menu_toggle()) { if (osd_visible()) menu_close(); else menu_open(); }
		if (input_take_reset()) { if (running) oric_reset(); else oric_start(); }
		if (osd_visible()) {
			joy_menu_poll();
			learn_poll();
			int k; while ((k = input_menu_key())) menu_key(k);
			static uint32_t scroll_next;
			if (scroll_on && osd_visible() && (int32_t)(millis() - scroll_next) >= 0) {
				scroll_next = millis() + 220;
				scroll_t++;
				draw_menu();
			}
		}
	}
}
