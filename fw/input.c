// NEXTOric input: the PS/2 keyboard, the Next's own keyboard, the
// joysticks' buttons as keys, and the Next's buttons.
//
// The Oric core takes keys as MiSTer gives them (hps_io's ps2_key: a PS/2
// set 2 code, E0 or not, pressed or released) and turns them into the
// Oric's keyboard matrix itself (rtl/keyboard.sv): Alt is FUNCT, F10 the
// NMI (break), F11 reset.  So a PS/2 keyboard's codes go straight through,
// and the Next's own keyboard is first made into PS/2 codes here.  F1-F8 are
// the save state keys (rtl/savestate_hotkeys.v).
//
// The joysticks go to the core directly (as the PASE or IJK interface);
// their other buttons can each be given a key (the menu's Controls page).
//
// (NEXTMacPlus's input.c, without the mouse.)
//
// GPL-3.0
#include "lib.h"
#include "hw.h"
#include "input.h"
#include "osd.h"

// ------------------------------------------------------------ keys to the Oric

// upper half), so they can all be let go when the menu opens

// a count of how many sources hold each key (the keyboards, the pads'
// buttons), so one letting go doesn't release a key another still holds
static uint8_t key_hold[512 / 4];          // 2 bits a key
static int hold_get(uint16_t k) { return (key_hold[k >> 2] >> ((k & 3) * 2)) & 3; }
static void hold_set(uint16_t k, int v) { uint8_t *b = &key_hold[k >> 2]; int sh = (k & 3) * 2; *b = (*b & ~(3 << sh)) | (v << sh); }

void input_key(uint16_t k, int down)       // k: code | 0x100 for E0
{
	k &= 0x1FF;
	int n = hold_get(k);
	if (down) { if (n < 3) hold_set(k, n + 1); if (n) return; }
	else      { if (!n) return; hold_set(k, n - 1); if (n > 1) return; }
	KEY = (down ? 0x200u : 0) | k;
}

void input_tap(uint16_t k)
{
	input_key(k, 1);
	delay_ms(60);
	input_key(k, 0);
}

static void pads_release(void);
void input_release_all(void)
{
	pads_release();
	for (int k = 0; k < 512; k++) while (hold_get(k)) input_key(k, 0);
}

// ------------------------------------------------------------ menu key queue
static uint16_t mq[16];
static uint8_t mq_r, mq_w;

static void menu_push(uint16_t k) { uint8_t n = (mq_w + 1) & 15; if (n != mq_r) { mq[mq_w] = k; mq_w = n; } }
void input_menu_push(int k) { menu_push((uint16_t)k); }
int input_menu_key(void) { if (mq_r == mq_w) return 0; int k = mq[mq_r]; mq_r = (mq_r + 1) & 15; return k; }

static int hotkey_menu;
static int hotkey_reset;
int input_take_menu_toggle(void) { int r = hotkey_menu; hotkey_menu = 0; return r; }
int input_take_reset(void)       { int r = hotkey_reset; hotkey_reset = 0; return r; }

// PS/2 set 2 code -> a character, for jumping in the file list
static char key_chr(uint8_t c)
{
	static const uint8_t codes[36] = {
		0x1C,0x32,0x21,0x23,0x24,0x2B,0x34,0x33,0x43,0x3B,0x42,0x4B,0x3A,0x31,0x44,0x4D,0x15,0x2D,
		0x1B,0x2C,0x3C,0x2A,0x1D,0x22,0x35,0x1A,0x45,0x16,0x1E,0x26,0x25,0x2E,0x36,0x3D,0x3E,0x46 };
	for (int i = 0; i < 36; i++) if (codes[i] == c) return i < 26 ? 'a' + i : '0' + i - 26;
	return 0;
}

// a key being learnt for a pad button (the Controls page): the next key
// pressed, of either keyboard
static int learn_key;
static uint16_t learnt;
void input_learn_key(int on) { learn_key = on; learnt = 0; }
int  input_learnt_key(void) { int k = learnt; learnt = 0; return k; }

// a key, from either keyboard: to the menu while it is open, else the Oric
static void key_event(uint16_t k, int down)
{
	if (osd_visible()) {
		if (!down) return;
		if (learn_key) { learnt = k ? k : 0x200; learn_key = 0; return; }
		switch (k) {
		case 0x175: menu_push(MK_UP); break;
		case 0x172: menu_push(MK_DOWN); break;
		case 0x16B: menu_push(MK_LEFT); break;
		case 0x174: menu_push(MK_RIGHT); break;
		case 0x05A: case 0x15A: case 0x029: menu_push(MK_ENTER); break;
		case 0x076: menu_push(MK_ESC); break;
		case 0x066: menu_push(MK_BACK); break;
		default: if (k < 0x100) { char c = key_chr((uint8_t)k); if (c) menu_push((uint8_t)c); } break;
		}
		return;
	}
	input_key(k, down);
}

// ------------------------------------------------------------ PS/2 devices
// The Next's PS/2 socket has two channels: the main pins (channel 0) and
// pins 2/6 (channel 1, the other half of a splitter cable).  A mouse can be
// on either, so each channel is identified at start-up (reset: a mouse
// answers AA 00, a keyboard AA) and again whenever a device is plugged in.
// (AmigaNext's.)
enum { DEV_NONE, DEV_KBD, DEV_MOUSE };
static uint8_t ps2_role[2] = { DEV_KBD, DEV_NONE };

static uint32_t ps2_fifo(int ch) { return ch ? PS2_MOUSE : PS2_KBD; }
static void ps2_flush(int ch) { while (ps2_fifo(ch) & 0x100) ; }

static int ps2_recv(int ch, uint32_t ms)
{
	uint32_t t = millis(), v;
	do { if ((v = ps2_fifo(ch)) & 0x100) return v & 0xFF; } while (millis() - t < ms);
	return -1;
}

// host -> device byte, bit-banged on the open-drain lines of one channel
static int ps2_send(int ch, uint8_t v)
{
	const uint32_t CLK = 1u << ch, DAT = 4u << ch;
	uint32_t t;
	PS2_LINES = CLK;                      // clock low: inhibit the device
	delay_ms(1);
	PS2_LINES = CLK | DAT;                // start bit
	PS2_LINES = DAT;                      // release clock: the device clocks the bits in
	int par = 1;
	for (int i = 0; i < 10; i++) {
		int bit = (i < 8) ? (v >> i) & 1 : (i == 8) ? par : 1;
		if (i < 8) par ^= bit;
		t = millis();
		while (PS2_LINES & CLK) if (millis() - t > 30) goto fail;     // clock low
		PS2_LINES = bit ? 0 : DAT;
		t = millis();
		while (!(PS2_LINES & CLK)) if (millis() - t > 30) goto fail;  // clock high
	}
	PS2_LINES = 0;
	t = millis();
	while (PS2_LINES & DAT) if (millis() - t > 30) goto fail;         // ack: device pulls data low
	t = millis();
	while ((PS2_LINES & (CLK | DAT)) != (CLK | DAT)) if (millis() - t > 30) break;
	return 1;
fail:
	PS2_LINES = 0;
	return 0;
}

static int ps2_cmd(int ch, uint8_t v)
{
	for (int tries = 0; tries < 2; tries++) {
		ps2_flush(ch);
		if (!ps2_send(ch, v)) return 0;
		int r;
		uint32_t t = millis();
		while ((r = ps2_recv(ch, 30)) >= 0 && millis() - t < 60) {
			if (r == 0xFA) return 1;
			if (r == 0xFE) break;
		}
	}
	return 0;
}

// a mouse is answered and then ignored: the Oric has none
static void mouse_enable(int ch)
{
	ps2_role[ch] = DEV_MOUSE;
	printf_("ps2: mouse on channel %d (not used)\n", ch);
}

static void ps2_probe(int ch)
{
	if (!ps2_cmd(ch, 0xFF)) {
		if (ch == 1) ps2_role[ch] = DEV_NONE;
		return;
	}
	int r = -1;
	uint32_t t = millis();
	while (millis() - t < 1500 && (r = ps2_recv(ch, 50)) != 0xAA) ;
	if (r != 0xAA) return;
	if (ps2_recv(ch, 60) == 0x00) mouse_enable(ch);
	else ps2_role[ch] = DEV_KBD;
}

static int ps2_e0, ps2_f0, ps2_skip;

static void ps2_kbd_byte(uint8_t b)
{
	if (ps2_skip) { ps2_skip--; return; }
	if (b == 0xE1) { ps2_skip = 7; ps2_e0 = ps2_f0 = 0; return; }   // Pause: 8 bytes, nothing on an Oric
	if (b == 0xE0) { ps2_e0 = 1; return; }
	if (b == 0xF0) { ps2_f0 = 1; return; }
	if (b == 0xAA || b == 0xFA || b == 0xEE || b == 0xFE || b == 0x00 || b == 0xFF) { ps2_e0 = ps2_f0 = 0; return; }
	int down = !ps2_f0, ext = ps2_e0;
	ps2_e0 = ps2_f0 = 0;
	if (ext && (b == 0x12 || b == 0x7C)) return;  // Print Screen's fake shifts
	if (!ext && b == 0x07) { if (down) hotkey_menu = 1; return; }     // F12: menu
	key_event((ext ? 0x100 : 0) | b, down);
}

static uint8_t ps2_last[2];
static uint32_t ps2_last_t[2];

static void ps2_byte(int ch, uint8_t b)
{
	uint32_t now = millis();
	int plugged_mouse = ps2_last[ch] == 0xAA && b == 0x00 && now - ps2_last_t[ch] < 60;
	ps2_last[ch] = b; ps2_last_t[ch] = now;
	if (plugged_mouse) { mouse_enable(ch); return; }
	if (ps2_role[ch] == DEV_MOUSE) return;
	else {
		if (ps2_role[ch] == DEV_NONE) ps2_role[ch] = DEV_KBD;
		ps2_kbd_byte(b);
	}
}

// ------------------------------------------------------------ Next membrane
// bit = row*7 + col.  Rows/columns as on the Next (the first of the two
// extra keys is col 6, the second col 5):
//   row0 CS Z X C V | UP EXTEND
//   row1 A S D F G  | GRAPH CAPSLOCK
//   row2 Q W E R T  | INV TRUE
//   row3 1 2 3 4 5  | EDIT BREAK
//   row4 0 9 8 7 6  | " ;
//   row5 P O I U Y  | . ,
//   row6 EN L K J H | RIGHT DELETE
//   row7 SP SS M N B| DOWN LEFT
// As PS/2 set 2 codes (0x100: E0).  CAPS SHIFT is Shift, SYMBOL SHIFT
// CTRL, GRAPH FUNCT (Alt), INV VIDEO and TRUE VIDEO - and =, EDIT ESC,
// BREAK the Oric's NMI (F10).  EXTEND + ENTER opens the menu; EXTEND with a
// letter gives the symbols the Next's keyboard has no keys for (below).
#define K(r,c) ((r)*7+(c))
static const uint16_t memb_map[56] = {
	[K(0,0)]=0x012, [K(0,1)]=0x01A, [K(0,2)]=0x022, [K(0,3)]=0x021, [K(0,4)]=0x02A, [K(0,5)]=0,     [K(0,6)]=0x175,
	[K(1,0)]=0x01C, [K(1,1)]=0x01B, [K(1,2)]=0x023, [K(1,3)]=0x02B, [K(1,4)]=0x034, [K(1,5)]=0x011, [K(1,6)]=0,    
	[K(2,0)]=0x015, [K(2,1)]=0x01D, [K(2,2)]=0x024, [K(2,3)]=0x02D, [K(2,4)]=0x02C, [K(2,5)]=0x055, [K(2,6)]=0x04E,
	[K(3,0)]=0x016, [K(3,1)]=0x01E, [K(3,2)]=0x026, [K(3,3)]=0x025, [K(3,4)]=0x02E, [K(3,5)]=0x076, [K(3,6)]=0x009,
	[K(4,0)]=0x045, [K(4,1)]=0x046, [K(4,2)]=0x03E, [K(4,3)]=0x03D, [K(4,4)]=0x036, [K(4,5)]=0x04C, [K(4,6)]=0x052,
	[K(5,0)]=0x04D, [K(5,1)]=0x044, [K(5,2)]=0x043, [K(5,3)]=0x03C, [K(5,4)]=0x035, [K(5,5)]=0x041, [K(5,6)]=0x049,
	[K(6,0)]=0x05A, [K(6,1)]=0x04B, [K(6,2)]=0x042, [K(6,3)]=0x03B, [K(6,4)]=0x033, [K(6,5)]=0x066, [K(6,6)]=0x174,
	[K(7,0)]=0x029, [K(7,1)]=0x014, [K(7,2)]=0x03A, [K(7,3)]=0x031, [K(7,4)]=0x032, [K(7,5)]=0x16B, [K(7,6)]=0x172,
};
// EXTEND + a key: V /, B \, N [, M ]
static uint16_t memb_ext(int i)
{
	switch (i) {
	case K(0,4): return 0x04A;   // V: /
	case K(7,4): return 0x05D;   // B: backslash
	case K(7,3): return 0x054;   // N: [
	case K(7,2): return 0x05B;   // M: ]
	}
	return 0;
}

static uint32_t memb_prev[2];
static uint16_t memb_sent[56];          // the code sent for each key while held (0 none)

static int bit_(const uint32_t *m, int i) { return (m[i >> 5] >> (i & 31)) & 1; }
static int ones_(uint32_t t) { int n = 0; for (; t; t &= t - 1) n++; return n; }

static void membrane_poll(void)
{
	uint32_t m[2] = { KEYB_LO, KEYB_HI };
	// a floating or misread matrix shows lots of keys at once: ignore it
	if (ones_(m[0]) + ones_(m[1]) > 8) m[0] = m[1] = 0;
	uint32_t ch[2] = { m[0] ^ memb_prev[0], m[1] ^ memb_prev[1] };
	if (!(ch[0] | ch[1])) return;
	int extend = bit_(m, K(0,5));
	for (int i = 0; i < 56; i++) {
		if (!bit_(ch, i) || i == K(0,5)) continue;
		if (bit_(m, i)) {
			uint16_t k = memb_map[i];
			if (extend) {
				if (i == K(6,0)) { hotkey_menu = 1; memb_sent[i] = 0; continue; }
				uint16_t e = memb_ext(i);
				if (e) k = e;
			}
			memb_sent[i] = k;
			if (k) key_event(k, 1);
		}
		else if (memb_sent[i]) {
			key_event(memb_sent[i], 0);
			memb_sent[i] = 0;
		}
	}
	memb_prev[0] = m[0]; memb_prev[1] = m[1];
}

// ------------------------------------------------------------ the pads' buttons as keys
// The buttons, a bit each: B, C, Z, Y, X, A, Start, Mode (the order of
// core_cfg2's Fire mask).  Each can be given a key; those that are Fire go
// to the core directly.  Start + Z on a 6-button pad opens the menu, and
// nothing goes to the Oric until every button is up again.
static uint16_t pad_key[8];
static uint8_t pad_on;            // the pads' buttons are read (not while the menu is open)
static uint8_t pads_prev[2];
static uint8_t pads_hold;
static uint8_t pad_learn;         // the Controls page waits for a button
static int8_t  pad_learnt = -1;

void input_pad_keys(const uint16_t *keys) { memcpy(pad_key, keys, sizeof(pad_key)); }
void input_pad_learn(int on) { pad_learn = on; pad_learnt = -1; }
int  input_pad_learnt(void) { int b = pad_learnt; pad_learnt = -1; return b; }

static uint8_t pad_buttons(uint32_t raw, int port)
{
	uint32_t j = port ? (raw >> 11) & 0x3F : raw & 0x3F;
	uint32_t e = port ? (raw >> 17) & 0x1F : (raw >> 6) & 0x1F;
	uint32_t m = port ? (raw >> 23) & 1 : (raw >> 22) & 1;
	// {Mode, Start, A, X, Y, Z, C, B}
	return (uint8_t)(((j >> 4) & 3) | (e << 2) | (m << 7));
}

static void pads_release(void)
{
	for (int p = 0; p < 2; p++)
		for (int b = 0; b < 8; b++)
			if ((pads_prev[p] >> b) & 1 && pad_key[b]) input_key(pad_key[b], 0);
	pads_prev[0] = pads_prev[1] = 0;
}

static void pads_poll(void)
{
	uint32_t raw = JOY_RAW;
	uint8_t now[2] = { pad_buttons(raw, 0), pad_buttons(raw, 1) };
	for (int p = 0; p < 2; p++) {
		// Start + Z: the menu
		if ((now[p] & 0x44) == 0x44 && (pads_prev[p] & 0x44) != 0x44) { hotkey_menu = 1; pads_hold = 1; }
		uint8_t pressed = now[p] & ~pads_prev[p];
		if (pad_learn && pressed) {
			for (int b = 0; b < 8; b++) if ((pressed >> b) & 1) { pad_learnt = b; break; }
			pad_learn = 0;
		}
	}
	if (pads_hold) {
		if (!(now[0] | now[1])) pads_hold = 0;
		pads_release();
		pads_prev[0] = now[0]; pads_prev[1] = now[1];
		return;
	}
	if (!pad_on || osd_visible()) { pads_release(); pads_prev[0] = now[0]; pads_prev[1] = now[1]; return; }
	for (int p = 0; p < 2; p++) {
		uint8_t ch = now[p] ^ pads_prev[p];
		for (int b = 0; b < 8; b++)
			if ((ch >> b) & 1 && pad_key[b]) input_key(pad_key[b], (now[p] >> b) & 1);
		pads_prev[p] = now[p];
	}
}

void input_pads(int on) { pad_on = on; if (!on) pads_release(); }
int  input_pads_held(void) { return pads_hold; }

// ------------------------------------------------------------ buttons
static uint32_t btn_prev, reset_t0;

static void buttons_poll(void)
{
	uint32_t b = INPUTS & (BTN_DRIVE | BTN_NMI | BTN_RESET);
	uint32_t pressed = b & ~btn_prev;
	if (pressed & BTN_DRIVE) hotkey_menu = 1;
	if (pressed & BTN_NMI)   input_key(0x009, 1);     // the Oric's NMI (F10), as long as it is held
	if ((btn_prev & BTN_NMI) && !(b & BTN_NMI)) input_key(0x009, 0);
	if (pressed & BTN_RESET) reset_t0 = millis();
	if ((b & BTN_RESET) && millis() - reset_t0 > 2000) { CORE_CFG = 0; MISC = MISC_REBOOT_NEXT; }   // back to NextZXOS (the Oric held first)
	if ((btn_prev & BTN_RESET) && !(b & BTN_RESET)) hotkey_reset = 1;
	btn_prev = b;
}

// ------------------------------------------------------------ public
void input_init(void)
{
	memset(memb_sent, 0, sizeof(memb_sent));
	memset(key_hold, 0, sizeof(key_hold));
	memb_prev[0] = memb_prev[1] = 0;
	ps2_probe(0);
	ps2_probe(1);
}

void input_poll(void)
{
	uint32_t v;
	while ((v = PS2_KBD) & 0x100)   ps2_byte(0, (uint8_t)v);
	while ((v = PS2_MOUSE) & 0x100) ps2_byte(1, (uint8_t)v);
	membrane_poll();
	buttons_poll();
	pads_poll();
}
