// NEXTOric: the real menu (fw/main.c, input.c, osd.c) on the PC, worked from
// the keyboard and a pad: giving the pad's buttons keys, the settings file,
// and what the core is told.  padmenu_test.py builds and runs it; with an
// argument it also prints the pages.
#include <stdint.h>
int printf(const char *, ...);
static uint32_t klog[256]; static int kn;
static uint32_t lo, hi, dummy, joyraw, inputs, cfg2, zero;
#define ICONS_TABLE
#include "main_under_test.c"
#include "input_under_test.c"
#include "osd_under_test.c"
uint8_t scratch[2560];
void delay_ms(uint32_t n) { }
uint32_t millis(void) { static uint32_t t; return t += 1; }

// ---- a card with one file, the settings
static char cfg[2560]; static UINT cfg_len; static int have;
FRESULT f_open(FIL *f, const TCHAR *p, BYTE m)
{
	if (strcmp(p, "/oric/nextoric.cfg")) return FR_NO_FILE;
	if (m & FA_WRITE) { cfg_len = 0; have = 1; }
	return have ? FR_OK : FR_NO_FILE;
}
FRESULT f_read(FIL *f, void *b, UINT n, UINT *r) { *r = cfg_len < n ? cfg_len : n; memcpy(b, cfg, *r); return FR_OK; }
FRESULT f_write(FIL *f, const void *b, UINT n, UINT *w) { memcpy(cfg, b, n); cfg_len = n; cfg[n] = 0; *w = n; return FR_OK; }
FRESULT f_close(FIL *f) { return FR_OK; }
FRESULT f_opendir(DIR *d, const TCHAR *p) { return FR_NO_PATH; }
FRESULT f_readdir(DIR *d, FILINFO *i) { return FR_NO_PATH; }
FRESULT f_closedir(DIR *d) { return FR_OK; }
FRESULT f_mkdir(const TCHAR *p) { return FR_OK; }
FRESULT f_stat(const TCHAR *p, FILINFO *i) { return FR_NO_FILE; }
FRESULT f_mount(FATFS *f, const TCHAR *p, BYTE o) { return FR_OK; }
FRESULT f_chdrive(const TCHAR *p) { return FR_OK; }
int disk_mount(int s, const char *p, const char **w) { return 0; }
void disk_unmount(int s) { } int disk_mounted(int s) { return 0; } void disk_poll(void) { }
FRESULT tape_create(FIL *f, char *p, int n, const char *d, const char *m) { return FR_DISK_ERR; }
uint32_t tape_waiting(uint32_t c) { return 0; }
int tape_save(uint32_t c, const char *t, char *f, int n) { return TS_NONE; }

static int n, fails, show;
static void is(const char *what, int got, int w) { n++; if (got != w) { fails++; printf("FAIL %s: wanted %x got %x\n", what, w, got); } }
static void turn(void)            // main()'s loop
{
	input_poll();
	if (input_take_menu_toggle()) { if (osd_visible()) menu_close(); else menu_open(); }
	if (osd_visible()) { joy_menu_poll(); learn_poll(); int k; while ((k = input_menu_key())) menu_key(k); }
}
static void press(int code) { if (code & 0x100) ps2_kbd_byte(0xE0); ps2_kbd_byte(code); turn(); if (code & 0x100) ps2_kbd_byte(0xE0); ps2_kbd_byte(0xF0); ps2_kbd_byte(code); turn(); }
static void pad(uint32_t v) { joyraw = v; inputs = v & 0x3F; turn(); }
static int line_has(int l, const char *s)
{
	char t[33]; int len = strlen(s);
	for (int i = 0; i < 32; i++) t[i] = txt[l][i] ? txt[l][i] : ' ';
	for (int i = 0; i + len <= 32; i++) if (!memcmp(t + i, s, len)) return 1;
	return 0;
}
static void has(const char *what, int l, const char *s) { n++; if (!line_has(l, s)) { fails++; printf("FAIL %s: '%s' isn't on line %d\n", what, s, l); } }
static void page(void)
{
	if (!show) return;
	for (int l = 0; l < 16; l++) {
		printf("|");
		for (int i = 0; i < 32; i++) { int c = (uint8_t)txt[l][i]; printf("%c", !c ? ' ' : c == 0x1E ? '<' : c == 0x1F ? '>' : c < 32 ? '*' : c); }
		printf("|%s%s\n", line_style[l] == ST_SEL ? " <- selected" : line_style[l] == ST_DIM ? " (dim)" : line_style[l] == ST_WARN ? " (warning)" : "", rules & (1 << l) ? " ____" : "");
	}
	printf("\n");
}
enum { UP = 0x175, DOWN = 0x172, LEFT = 0x16B, ENTER = 0x5A, ESC = 0x76, F12 = 0x07 };
static void row(int r) { while (menu_sel != r) press(DOWN); }

int main(int argc, char **argv)
{
	show = argc > 1;
	// a settings file from 0.7: eight keys, and Fire on A
	strcpy(cfg, "model=atmos\npad_keys=0,29,0,1c,0,5a,0,0\nfire_button=5\n"); cfg_len = strlen(cfg); have = 1;
	cfg_load(); input_pads(1); core_write();
	is("0.7's settings: Fire", cfg2, 1 << 5); is("... Y", pad_key[3], 0x1C); is("... the directions", pad_key[8] | pad_key[9] | pad_key[10] | pad_key[11], 0);
	press(F12); is("the menu", osd_visible(), 1);
	row(MI_CTRL); press(ENTER); is("Controls", menu_mode, M_CTRL);
	row(CI_DEFAULT); press(ENTER); is("defaults: Fire", cfg2, 1);
	row(CI_FIRE); page(); has("Fire", 1 + CI_FIRE, "Button B");
	row(CI_PADS); press(ENTER); is("Pad buttons", menu_mode, M_PADS); page();
	has("Up", 1, "joystick"); has("B", 5, "Fire"); has("C", 6, "Space"); has("A", 7, "Return"); has("Mode", 12, "none");
	// Up: Q
	press(ENTER); has("waiting", 1, "press a key"); page();
	press(0x58); has("Caps Lock isn't an Oric key", 15, "Not an Oric key"); page();
	press(0x15); is("Up is Q", pad_key[11], 0x15); has("Up is Q", 1, "Q"); is("... not the joystick's", cfg2, 0x801);
	// Left: the left arrow, Right: Esc (neither works the menu while it waits)
	row(2); press(ENTER); press(LEFT); is("Left is the left arrow", pad_key[9], 0x16B); is("... line", menu_sel, 2);
	row(3); press(ENTER); press(ESC); is("Right is Esc", pad_key[8], 0x76); is("... still here", menu_mode, M_PADS);
	is("three directions are keys", cfg2, 0xB01);
	// B, the Fire button: a key instead
	row(4); press(ENTER); press(0x1A); is("B is Z", pad_key[0], 0x1A); is("... no Fire", cfg2, 0xB00); has("B", 5, "Z"); has("Right isn't Fire", 4, "Esc");
	row(11); press(ENTER); press(0x05); has("Mode saves a state", 12, "Save state 1");
	row(5); press(LEFT); has("C has none", 6, "none"); is("C", pad_key[1], 0); page();
	press(ESC); is("back to Controls", menu_mode, M_CTRL); is("... on its line", menu_sel, CI_PADS); has("Fire", 1 + CI_FIRE, "none"); page();
	// the settings file, read back
	uint16_t was[PAD_BTNS]; memcpy(was, pad_key, sizeof(was)); memset(pad_key, 0, sizeof(pad_key)); fire_btn = 0;
	cfg_load(); is("the settings come back", memcmp(was, pad_key, sizeof(was)), 0); is("... no Fire", fire_btn, NO_FIRE);
	press(F12); is("the menu closes", osd_visible(), 0); kn = 0;
	pad(0x18); is("up and B: two keys", kn, 2); is("Z", klog[0], 0x21A); is("Q", klog[1], 0x215);
	pad(0); is("both let go", kn, 4); kn = 0;
	// Fire learnt from a pad button, which was a key; then a pad works the menu
	press(F12); row(MI_CTRL); press(ENTER); row(CI_FIRE); press(ENTER); pad(0x08); is("a direction isn't taken", learning, 1);
	pad(0); pad(0x10); is("B is Fire again", cfg2, 0xB01); pad(0);
	pad(0x04); is("the pad's down still works the menu", menu_sel, CI_PADS); pad(0); pad(0x10); pad(0); is("its Fire is Enter", menu_mode, M_PADS);
	row(0); press(LEFT); is("Up is the joystick again", cfg2, 0x301);
	press(ENTER); press(F12); is("closed while waiting", osd_visible() | learning | learn_key, 0);
	kn = 0; pad(0x10); is("Fire sends no key", kn, 0); pad(0);
	press(F12); row(MI_CTRL); press(ENTER); row(CI_DEFAULT); press(ENTER); is("defaults", cfg2, 1); is("... C", pad_key[1], 0x29); is("... Down", pad_key[10], 0);
	printf("%d checks, %d failed\n", n, fails);
	return fails != 0;
}
