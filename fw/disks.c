// NEXTOric: the Microdisc's disk images.
//
// The core's WD1793 (rtl/wd1793.sv) asks for a sector by its track, side and
// number; here it is found in the drive's image and its bytes handed over
// (BLK_*), with BLK_RES saying whether it is there, its size and its ID.  The
// images:
//   EDSK      "EXTENDED CPC DSK File": tracks of any length, each with a
//             256-byte header that lists its sectors
//   DSK       "MV - CPC...": the same, its tracks all of one length
//   MFM_DISK  the Oric emulators' own: 6400 raw MFM bytes a track, the
//             sectors found by their address marks
// The list of the track in use is kept for each drive, so a track is only
// looked through when the head (or the side) moves.
//
// The Pravetz 8D's controller asks for plain 512-byte blocks instead (BLK_LBA
// bit 31 clear), of a .nib image: 35 tracks of 6656 bytes.
//
// GPL-3.0
#include "lib.h"
#include "hw.h"
#include "fatfs/ff.h"
#include "disks.h"

#define MFM_TRACK  6400u
#define NIB_SIZE   (35u * 6656u)
#define SECS       32

enum { F_NONE, F_DSK, F_EDSK, F_MFM, F_NIB };

typedef struct {
	uint8_t  c, h, r, n;          // the sector's ID: track, side, sector, size code
	uint16_t at;                  // its data, from the track's start (0: an ID without data)
} sec_t;

static struct {
	FIL      f;
	uint32_t size;
	uint32_t base;                // the track in use: where it starts in the file
	uint8_t  fmt, ro;
	uint8_t  sides, tracks;
	uint8_t  apart;               // MFM_DISK: all of side 0's tracks, then side 1's
	uint8_t  count;               // the track in use: its sectors
	int16_t  track;               // the track in use, * 2 + side (-1: none)
	sec_t    sec[SECS];
} dr[D_SLOTS];
static uint8_t blk[512] __attribute__((aligned(4)));

int disk_mounted(int slot)  { return dr[slot].fmt != F_NONE; }
int disk_readonly(int slot) { return dr[slot].ro; }

void disk_unmount(int slot)
{
	if (dr[slot].fmt) f_close(&dr[slot].f);
	dr[slot].fmt = F_NONE;
	IMG_SIZE = 0;
	IMG_MOUNT = (uint32_t)slot;
}

// n bytes of the image into blk: how many there were
static unsigned rd(int s, uint32_t at, unsigned n)
{
	UINT got = 0;
	if (at >= dr[s].size || f_lseek(&dr[s].f, at) != FR_OK || f_read(&dr[s].f, blk, n, &got) != FR_OK) return 0;
	return got;
}

static uint32_t le32(const uint8_t *p) { return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

int disk_mount(int slot, const char *path, const char **why)
{
	disk_unmount(slot);
	int ro = 0;
	if (f_open(&dr[slot].f, path, FA_READ | FA_WRITE) != FR_OK) {
		if (f_open(&dr[slot].f, path, FA_READ) != FR_OK) { *why = "Can't open the file"; return 0; }
		ro = 1;
	}
	dr[slot].size = f_size(&dr[slot].f);
	dr[slot].track = -1;
	dr[slot].apart = 0;
	int fmt = F_NONE;
	if (rd(slot, 0, 256) < 256) *why = "Too small for a disk";
	else if (!memcmp(blk, "EXTENDED", 8) || !memcmp(blk, "MV - CPC", 8)) {
		fmt = blk[0] == 'E' ? F_EDSK : F_DSK;
		dr[slot].tracks = blk[0x30];
		dr[slot].sides = blk[0x31];
	}
	else if (!memcmp(blk, "MFM_DISK", 8)) {
		fmt = F_MFM;
		dr[slot].sides = blk[8];
		dr[slot].tracks = blk[12];
		dr[slot].apart = le32(blk + 16) != 2;
	}
	else if (dr[slot].size == NIB_SIZE) { fmt = F_NIB; dr[slot].sides = 1; dr[slot].tracks = 35; }
	else *why = "Not a disk image it can read";
	if (fmt && (dr[slot].sides < 1 || dr[slot].sides > 2 || !dr[slot].tracks)) { fmt = F_NONE; *why = "The disk image is damaged"; }
	if (!fmt) { f_close(&dr[slot].f); return 0; }
	dr[slot].fmt = fmt;
	dr[slot].ro = ro;
	IMG_SIZE = dr[slot].size;
	IMG_MOUNT = (uint32_t)slot | (ro ? 0x100u : 0);
	printf_("disk %d: %s, %d tracks, %d sides%s\n", slot, path, dr[slot].tracks, dr[slot].sides, ro ? " (read only)" : "");
	return 1;
}

// ------------------------------------------------------------ a track's sectors
static void list_dsk(int s, unsigned idx)
{
	uint32_t at = 256;
	if (rd(s, 0, 256) < 256) return;
	if (dr[s].fmt == F_DSK) at += idx * (blk[0x32] | ((uint32_t)blk[0x33] << 8));
	else {
		if (idx >= 256 - 0x34 || !blk[0x34 + idx]) return;       // (a track that isn't there)
		for (unsigned i = 0; i < idx; i++) at += (uint32_t)blk[0x34 + i] << 8;
	}
	if (rd(s, at, 256) < 256 || memcmp(blk, "Track-Info", 10)) return;
	dr[s].base = at;
	unsigned n = blk[0x15], ofs = 256;
	if (n > 29) n = 29;
	for (unsigned i = 0; i < n; i++) {
		const uint8_t *e = blk + 0x18 + i * 8;
		unsigned len = dr[s].fmt == F_EDSK ? e[6] | (e[7] << 8) : 128u << (blk[0x14] & 7);
		sec_t *q = &dr[s].sec[i];
		q->c = e[0]; q->h = e[1]; q->r = e[2]; q->n = e[3] & 3;
		q->at = len ? ofs : 0;
		ofs += len;
	}
	dr[s].count = n;
}

// MFM_DISK: A1 A1 A1 FE and the ID, then A1 A1 A1 FB (or F8) and the data
static void list_mfm(int s, unsigned idx)
{
	uint32_t base = 256 + idx * MFM_TRACK, w = 0;
	unsigned n = 0, got, skip = 0;
	int id = 0;
	dr[s].base = base;
	for (unsigned at = 0; at < MFM_TRACK; at += got) {
		// (to the end of the file's 512-byte sector, so each is read once)
		unsigned want = 512 - ((base + at) & 511);
		if (want > MFM_TRACK - at) want = MFM_TRACK - at;
		got = rd(s, base + at, want);
		if (!got) break;
		unsigned i = 0;
		while (i < got) {
			if (skip) {
				unsigned k = skip < got - i ? skip : got - i;
				skip -= k; i += k;
				continue;
			}
			w = (w << 8) | blk[i++];
			if (id) {
				if (--id == 0) {
					if (n == SECS) goto full;
					sec_t *q = &dr[s].sec[n++];
					q->c = w >> 24; q->h = w >> 16; q->r = w >> 8; q->n = w & 3;
					q->at = 0;
					w = 0;
				}
			}
			else if (w == 0xA1A1A1FEu) id = 4;
			else if ((w == 0xA1A1A1FBu || w == 0xA1A1A1F8u) && n && !dr[s].sec[n - 1].at) {
				dr[s].sec[n - 1].at = at + i;
				skip = (128u << dr[s].sec[n - 1].n) + 2;        // (the data and its CRC)
				w = 0;
			}
		}
	}
full:
	dr[s].count = n;
}

static const sec_t *find(int s, uint32_t lba)
{
	unsigned track = (lba >> 8) & 0xFF, side = (lba >> 16) & 1, key = track * 2 + side;
	if (dr[s].track != (int)key) {
		dr[s].track = key;
		dr[s].count = 0;
		if (track < dr[s].tracks && side < dr[s].sides) {
			if (dr[s].fmt == F_MFM) list_mfm(s, dr[s].apart ? side * dr[s].tracks + track : track * dr[s].sides + side);
			else if (dr[s].fmt != F_NIB && dr[s].fmt) list_dsk(s, track * dr[s].sides + side);
		}
	}
	unsigned n = dr[s].count, r = lba & 0xFF;
	if (!n) return 0;
	if (lba & BLK_NTH) return &dr[s].sec[r % n];
	for (unsigned i = 0; i < n; i++) if (dr[s].sec[i].r == r && dr[s].sec[i].at) return &dr[s].sec[i];
	return 0;
}

// where a sector's bytes are in the file, and how many of them this block has
static uint32_t place(int s, const sec_t *q, uint32_t lba, unsigned *len)
{
	*len = q->n >= 2 ? 512 : 128u << q->n;
	return dr[s].base + q->at + (lba & BLK_2ND ? 512 : 0);
}

// ------------------------------------------------------------ the core's requests
static void serve_read(int slot)
{
	BLK_SEL = (uint32_t)slot;
	uint32_t lba = BLK_LBA;
	unsigned n = 0, want = 512;
	uint32_t res = 0;
	if (!(lba & BLK_SECTOR)) { if (dr[slot].fmt) n = rd(slot, lba * 512u, 512); }
	else {
		const sec_t *q = find(slot, lba);
		want = 0;
		if (q) {
			res = BLK_FOUND | ((uint32_t)q->n << 24) | ((uint32_t)q->c << 16) | ((uint32_t)q->h << 8) | q->r;
			if (!(lba & BLK_NTH)) {
				uint32_t at = place(slot, q, lba, &want);
				n = rd(slot, at, want);
			}
		}
	}
	if (n < want) memset(blk + n, 0, want - n);
	BLK_RES = res;
	BLK_SEL = (uint32_t)slot | 0x100u;
	for (unsigned i = 0; i < want; i++) BLK_DATA = blk[i];
	// (the WD1793 looks at the ack every 8 clocks, through 6 stages: long
	// enough for it to be seen when there were no bytes)
	if (!want) for (int i = 0; i < 32; i++) (void)BLK_REQ;
	BLK_SEL = (uint32_t)slot;
}

static uint16_t crc16(uint16_t c, const uint8_t *p, unsigned n)
{
	while (n--) {
		c ^= (uint16_t)(*p++ << 8);
		for (int i = 0; i < 8; i++) c = (c & 0x8000) ? (uint16_t)(c << 1) ^ 0x1021 : (uint16_t)(c << 1);
	}
	return c;
}

static void serve_write(int slot)
{
	UINT n;
	BLK_SEL = (uint32_t)slot;
	uint32_t lba = BLK_LBA, at = lba * 512u;
	unsigned len = 512;
	const sec_t *q = 0;
	if (lba & BLK_SECTOR) {                                     // (found first: the lookup uses blk)
		q = find(slot, lba);
		if (q && q->at) at = place(slot, q, lba, &len); else len = 0;
	}
	BLK_SEL = (uint32_t)slot | 0x100u;
	for (int i = 0; i < 512; i++) blk[i] = (uint8_t)BLK_DATA;
	BLK_SEL = (uint32_t)slot;
	if (!dr[slot].fmt || dr[slot].ro || !len || at + len > dr[slot].size) return;
	if (f_lseek(&dr[slot].f, at) != FR_OK || f_write(&dr[slot].f, blk, len, &n) != FR_OK) return;
	if (dr[slot].fmt == F_MFM && q) {
		// the data's CRC: from the mark (A1 A1 A1 FB) to its last byte
		uint32_t a = dr[slot].base + q->at - 4;
		unsigned left = 4 + (128u << q->n);
		uint16_t c = 0xFFFF;
		while (left) {
			unsigned k = left > 512 ? 512 : left;
			if (rd(slot, a, k) < k) break;
			c = crc16(c, blk, k);
			a += k; left -= k;
		}
		blk[0] = c >> 8; blk[1] = (uint8_t)c;
		if (!left && a + 2 <= dr[slot].size && f_lseek(&dr[slot].f, a) == FR_OK) f_write(&dr[slot].f, blk, 2, &n);
	}
	f_sync(&dr[slot].f);
}

void disk_poll(void)
{
	uint32_t r = BLK_REQ;
	if (!r) return;
	for (int s = 0; s < D_SLOTS; s++) {
		if (r & (1u << s)) serve_read(s);
		else if (r & (0x100u << s)) serve_write(s);
	}
}
