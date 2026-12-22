// NEXTOric: what the Oric saves to tape.
//
// The core puts every byte the BASIC ROM saves (CSAVE, STORE) into the SRAM
// at SRAM_SAVE, round and round, and counts them.  When the cassette's motor
// has stopped they are made into a program of a .tap file here: at the end
// of the tape that is in, or in a new file named as the program is.
//
// A program: the leader (259 bytes of 16), 24, a header of 9 bytes (the
// third its type, then the last address and the first, high byte first), its
// name ending in 0, and its bytes.  STORE's (type 40) are of any length: its
// header is written before the ROM works out the addresses, and strings
// follow the array.
//
// GPL-3.0
#include "lib.h"
#include "hw.h"
#include "tape.h"

static uint32_t tail;              // the first byte not yet in a file
static uint32_t word_no;           // the SRAM word last read
static uint16_t word;

static uint8_t saved(uint32_t i)   // the i-th byte waiting
{
	i = (tail + i) & (SAVE_BYTES - 1);
	if (i >> 1 != word_no) { word_no = i >> 1; word = sram_at(SRAM_SAVE + word_no); }
	return i & 1 ? word >> 8 : (uint8_t)word;
}

uint32_t tape_waiting(uint32_t count) { return (count - tail) & (SAVE_BYTES - 1); }

// a new file <dir>/<name>.tap, or <name>_2.tap and so on if there is one:
// a file that is there is never written over
FRESULT tape_create(FIL *f, char *path, int n, const char *dir, const char *name)
{
	FRESULT r = FR_EXIST;
	for (int i = 1; i < 1000 && r == FR_EXIST; i++) {
		if (i == 1) snprintf_(path, n, "%s/%s.tap", dir, name);
		else        snprintf_(path, n, "%s/%s_%d.tap", dir, name, i);
		r = f_open(f, path, FA_WRITE | FA_CREATE_NEW);
	}
	return r;
}

// a program's name as a file's: what a file name can't have made _
static void file_name(char *b, uint32_t at)
{
	int n = 0;
	for (int i = 0; i < 16; i++) {
		char c = saved(at + i);
		if (!c) break;
		if (c == ' ' && !n) continue;
		b[n++] = (c < ' ' || c > '~' || strchr("\"*/:<>?\\|", c)) ? '_' : c;
	}
	while (n && (b[n - 1] == ' ' || b[n - 1] == '.')) n--;
	b[n] = 0;
	if (n > 4 && !strcasecmp(b + n - 4, ".tap")) b[n - 4] = 0;
	if (!b[0]) strcpy(b, "noname");
}

// the first program waiting into a file (its path in `file`): how it went
int tape_save(uint32_t count, const char *tape, char *file, int n)
{
	uint32_t left = tape_waiting(count), i = 0, run = 0, end;
	FIL f; UINT put;
	char name[20];

	file[0] = 0;
	word_no = ~0u;
	// the leader and the 24 after it
	for (;; i++) {
		if (i >= left) { tail = count; return run ? TS_CUT : TS_NONE; }
		uint8_t b = saved(i);
		if (b == 0x24 && run >= 3) break;
		run = b == 0x16 ? run + 1 : 0;
	}
	uint32_t head = i + 1, at = head + 9;
	while (at < left && saved(at)) at++;
	at++;
	if (at > left) { tail = count; return TS_CUT; }
	if (saved(head + 2) != 0x40) {
		uint16_t size = (uint16_t)((saved(head + 4) << 8 | saved(head + 5)) - (saved(head + 6) << 8 | saved(head + 7)));
		at += size + 1u;
		if (at > left) { tail = count; return TS_CUT; }     // (a reset while it was saving)
	}
	// its end: the next program's leader, if there is one
	for (end = at, run = 0; end < left && run < 16; end++) run = saved(end) == 0x16 ? run + 1 : 0;
	if (run >= 16) end -= run;

	file_name(name, head + 9);
	uint32_t size = 9 + end - head, was = 0;
	int how = TS_FAIL;
	if (tape[0] && f_open(&f, tape, FA_READ | FA_WRITE) == FR_OK) {
		was = f_size(&f);
		if (was + size <= TAPE_MAX && f_lseek(&f, was) == FR_OK) { how = TS_ADDED; strlcpy_(file, tape, n); }
		else f_close(&f);
	}
	if (how != TS_ADDED) {
		if (tape_create(&f, file, n, "/oric", name) != FR_OK) { tail = (tail + end) & (SAVE_BYTES - 1); return TS_FAIL; }
		how = TS_NEW;
	}
	int ok = f_write(&f, "\x16\x16\x16\x16\x16\x16\x16\x16\x24", 9, &put) == FR_OK && put == 9;
	for (i = head; ok && i < end; ) {
		unsigned m = end - i > 2048 ? 2048 : end - i;
		for (unsigned k = 0; k < m; k++) scratch[k] = saved(i + k);
		ok = f_write(&f, scratch, m, &put) == FR_OK && put == m;
		i += m;
	}
	if (!ok && how == TS_ADDED && f_lseek(&f, was) == FR_OK) f_truncate(&f);      // (the tape as it was)
	if (f_close(&f) != FR_OK) ok = 0;
	if (!ok && how == TS_NEW) f_unlink(file);
	tail = (tail + end) & (SAVE_BYTES - 1);
	return ok ? how : TS_FAIL;
}
