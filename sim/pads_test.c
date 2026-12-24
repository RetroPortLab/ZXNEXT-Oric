// NEXTOric: the pads' buttons as keys (fw/input.c, and key_name of fw/main.c)
// on the PC.  pads_test.py builds and runs this.  It prints a line a check
// that failed, then for the core's matrix check a "KEY <code> <name>" line
// for every PS/2 code the menu takes.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
static uint32_t klog[256]; static int kn; static uint32_t lo, hi, dummy, joyraw; static int vis;
#include "input_under_test.c"
uint32_t millis(void) { return 0; } void delay_ms(uint32_t n) { }
int osd_visible(void) { return vis; }
#define snprintf_ snprintf
#include "key_name.c"

static int n, fails;
static char out[512];
static const char *events(void)
{
	out[0] = 0;
	for (int i = 0; i < kn; i++) sprintf(out + strlen(out), "%s%03x ", klog[i] & 0x200 ? "+" : "-", klog[i] & 0x1FF);
	kn = 0;
	return out;
}
static void want(const char *what, const char *w)
{
	const char *g = events();
	n++;
	if (strcmp(g, w)) { fails++; printf("FAIL %s: wanted '%s' got '%s'\n", what, w, g); }
}
static void is(const char *what, int got, int w) { n++; if (got != w) { fails++; printf("FAIL %s: wanted %x got %x\n", what, w, got); } }
static void named(int k, const char *w)
{
	const char *g = key_name(k);
	n++;
	if (!g ? w != 0 : !w || strcmp(g, w)) { fails++; printf("FAIL name of %x: wanted %s got %s\n", k, w ? w : "(none)", g ? g : "(none)"); }
}
// the raw pad bits of button b (B C Z Y X A Start Mode right left down up) on a port
static uint32_t bit(int b, int port)
{
	int at = b < 2 ? 4 + b : b < 7 ? 6 + b - 2 : b == 7 ? 22 : b - 8;
	if (port) at = b == 7 ? 23 : at + 11;
	return 1u << at;
}
static void pads(uint32_t v) { joyraw = v; pads_poll(); }
static void keys(uint64_t m) { lo = (uint32_t)m; hi = (uint32_t)(m >> 32); membrane_poll(); }
#define B(r,c) (1ull << K(r,c))
// what the menu learns from these membrane steps, Enter still down at first
static int learn(uint64_t a, uint64_t b)
{
	keys(B(6,0)); input_learn_key(1);
	keys(0); keys(a); if (b) keys(b); keys(0);
	int k = input_learnt_key(); input_learn_key(0);
	return k;
}

int main(void)
{
	uint16_t k[PAD_BTNS] = { 0 };
	char what[64], w[64];
	input_pads(1);
	// every button and direction, on either port, gives its own key and no other
	for (int b = 0; b < PAD_BTNS; b++) k[b] = 0x15 + b;
	input_pad_keys(k);
	for (int p = 0; p < 2; p++) for (int b = 0; b < PAD_BTNS; b++) {
		sprintf(what, "port %d button %d", p, b);
		pads(bit(b, p)); sprintf(w, "+%03x ", k[b]); want(what, w);
		pads(bit(b, p)); want(what, "");
		pads(0); sprintf(w, "-%03x ", k[b]); want(what, w);
	}
	// a diagonal; the same key from both ports is let go once
	pads(bit(11, 0) | bit(8, 0)); want("up and right", "+01d +020 ");
	pads(bit(8, 0)); want("up let go", "-020 ");
	pads(0); want("right let go", "-01d ");
	pads(bit(0, 0)); pads(bit(0, 0) | bit(0, 1)); pads(bit(0, 1)); want("both ports", "+015 ");
	pads(0); want("both ports let go", "-015 ");
	// with Shift and with CTRL
	k[8] = KEY_SHIFT | 0x52; k[9] = KEY_CTRL | 0x2C; k[10] = KSHIFT; input_pad_keys(k);
	pads(bit(8, 0)); want("a shifted key", "+012 +052 ");
	pads(0); want("... let go", "-052 -012 ");
	pads(bit(9, 0)); pads(0); want("a CTRL key", "+014 +02c -02c -014 ");
	pads(bit(10, 0) | bit(8, 0)); want("Shift held by another button", "+012 +052 ");
	pads(bit(10, 0)); want("... which goes on holding it", "-052 ");
	pads(0); want("... then lets go", "-012 ");
	// the key changed, and the menu opened, with a button held
	pads(bit(0, 0)); want("held", "+015 ");
	k[0] = 0x1C; input_pad_keys(k);
	pads(0); want("the key it pressed is let go", "-015 ");
	pads(bit(0, 0)); events(); vis = 1; input_release_all(); want("the menu opens", "-01c ");
	pads(bit(0, 0)); pads(bit(0, 0) | bit(11, 0)); want("nothing in the menu", "");
	vis = 0; pads(bit(0, 0) | bit(11, 0)); want("still held as it closes", "");
	input_key(0x1C, 1); events(); pads(0); want("letting go leaves the keyboard's key", "");
	input_key(0x1C, 0); want("the keyboard lets go", "-01c ");
	// Start + Z
	pads(bit(6, 0) | bit(2, 0)); events(); is("Start + Z", input_take_menu_toggle(), 1);
	pads(bit(6, 0)); want("nothing until all are up", ""); pads(0); pads(bit(6, 0)); want("then as before", "+01b "); pads(0); events();
	// a Fire button is learnt from the buttons, not the directions
	input_pad_learn(1); vis = 1; pads(bit(11, 0)); is("a direction isn't Fire", input_pad_learnt(), -1);
	pads(bit(11, 0) | bit(5, 0)); is("A is", input_pad_learnt(), 5); pads(0); vis = 0; kn = 0;

	// ---- learning a key, from the Next's keyboard, the Spectrum's way
	vis = 1; input_spectrum_keys(1);
	is("Q", learn(B(2,0), 0), 0x15);
	is("the \" key", learn(B(4,6), 0), KEY_SHIFT | 0x52);
	is("SYMBOL SHIFT + 1", learn(B(7,1), B(7,1) | B(3,0)), KEY_SHIFT | 0x16);
	is("CAPS SHIFT + A", learn(B(0,0), B(0,0) | B(1,0)), KEY_SHIFT | 0x1C);
	is("CAPS SHIFT alone", learn(B(0,0), 0), KSHIFT);
	is("SYMBOL SHIFT alone", learn(B(7,1), 0), KCTRL);
	is("GRAPH", learn(B(1,6), 0), KCTRL);
	is("CAPS LOCK", learn(B(1,5), 0), KEY_CTRL | 0x2C);
	is("the up key", learn(B(0,6), 0), 0x175);
	is("both shifts", learn(B(0,0), B(0,0) | B(7,1)), 0);
	keys(B(0,0)); keys(0); is("a shift alone, not learning", input_learnt_key(), 0);
	input_spectrum_keys(0);                          // the Oric's way
	is("Oric way: CAPS SHIFT", learn(B(0,0), 0), KSHIFT);
	is("Oric way: SYMBOL SHIFT", learn(B(7,1), 0), KCTRL);
	is("Oric way: the \" key", learn(B(4,6), 0), 0x52);
	while (input_menu_key()) ;                       // (the Enters that began each)
	// from a PS/2 keyboard
	input_learn_key(1); ps2_kbd_byte(0xE0); ps2_kbd_byte(0x6B); is("PS/2 left", input_learnt_key(), 0x16B);
	input_learn_key(1); ps2_kbd_byte(0x76); is("PS/2 Esc", input_learnt_key(), 0x76); is("... not to the menu", input_menu_key(), 0);
	want("nothing went to the Oric", "");

	// ---- the names
	named(0x15, "Q"); named(0x45, "0"); named(0x29, "Space"); named(0x52, "'"); named(KEY_SHIFT | 0x52, "\"");
	named(KEY_SHIFT | 0x1C, "Shift + A"); named(KEY_CTRL | 0x2C, "Ctrl + T"); named(KEY_SHIFT | 0x5A, "Shift + Return");
	named(0x16B, "Left arrow"); named(0x6B, "Left arrow"); named(0x4C, ";"); named(KEY_SHIFT | 0x16, "!");
	named(0x05, "Save state 1"); named(0x0A, "Load state 4"); named(0x09, "Break (NMI)");
	named(0x58, 0); named(0x01, 0); named(0x77, 0);  // Caps Lock, F9, Num Lock
	input_pravetz(1); named(0x54, "@"); named(0x4C, "["); named(0x52, "\""); input_pravetz(0);
	for (int c = 1; c < 256; c++) if (key_name(c)) printf("KEY %x %s\n", c, key_name(c));
	printf("%d checks, %d failed\n", n, fails);
	return fails != 0;
}
