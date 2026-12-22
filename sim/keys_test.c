// NEXTOric: fw/input.c's Next keyboard on the PC.  keys_test.py builds and
// runs this; it reads "<mode> <pravetz> <step>;<step>..." lines, each step
// the membrane keys held (bit numbers, comma separated), and prints the key
// events the Oric is sent at each step, and M when the menu is asked for.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
static uint32_t klog[256]; static int kn; static uint32_t lo, hi, dummy; static int vis;
#include "input_under_test.c"
uint32_t millis(void) { return 0; } void delay_ms(uint32_t n) { }
int osd_visible(void) { return vis; }
int main(void)
{
	static char line[4096];
	while (fgets(line, sizeof(line), stdin)) {
		int mode, prav, at; if (sscanf(line, "%d %d %n", &mode, &prav, &at) < 2) continue;
		lo = hi = 0; membrane_poll(); input_membrane_release(); ext_was = ext_used = ext_wait = 0; hotkey_menu = 0;
		input_spectrum_keys(mode); input_pravetz(prav);
		for (char *p = line + at; *p && *p != '\n'; ) {
			uint64_t m = 0;
			vis = 0;
			while (*p && *p != ';' && *p != '\n') {
				if (*p == 'V') { vis = 1; input_release_all(); p++; }   // the menu is open
				else if (*p >= '0' && *p <= '9') m |= 1ull << strtol(p, &p, 10);
				else p++;
			}
			if (*p == ';') p++;
			lo = (uint32_t)m; hi = (uint32_t)(m >> 32); int k0 = kn = 0; (void)k0;
			membrane_poll();
			for (int i = 0; i < kn; i++) printf("%s%03x ", klog[i] & 0x200 ? "+" : "-", klog[i] & 0x1FF);
			if (hotkey_menu) { printf("M "); hotkey_menu = 0; }
			printf(";");
		}
		printf("\n");
	}
	return 0;
}
