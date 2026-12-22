# NEXTOric xsim bench: ROMs that test saving to tape and loading it back.
#   mksave.py <rom folder> <out folder>
# Each is the real ROM with its reset vector on a short program of ours (at
# $C100) that calls the ROM's own tape routines: it saves 64 bytes as A,
# loads them back, saves 64 others as B on the same tape, and loads those.
# What it loaded is left at $0700 and $0740, the names at $0680 and $0681,
# and $AA at $0610 when it is done (tb.sv's +savetape checks them).
import os, sys
roms, out = sys.argv[1:3]
def build(name, rom, o1, ultra, real):
    c = bytearray()
    def b(*x): c.extend(x)
    def w(op, a): b(op, a & 255, a >> 8)
    def lda(v): b(0xA9, v)
    def sta(a): w(0x8D, a)
    def jsr(a): w(0x20, a)
    def wait():                               # 0.2 s: the firmware's time to put it on the tape
        b(0xA0, 0x9C, 0xA2, 0, 0xCA, 0xD0, 0xFD, 0x88, 0xD0, 0xF8)
    put, on, off = (0xE5C6, 0xE6CA, 0xF439) if o1 else (0xE65E, 0xE76A, 0xF9AA)
    b(0x78, 0xD8, 0xA2, 0xFF, 0x9A)
    lda(0); sta(0x610); sta(0x24D); sta(0x25A); sta(0x25B); sta(0x67)
    for n, (ch, x) in enumerate(((0x41, 0x5A), (0x42, 0xA5))):
        b(0xA2, 63, 0x8A, 0x49, x, 0x9D, 1, 5, 0xCA, 0x10, 0xF7)              # the 64 bytes at $0501
        if o1: adr = {0x35: ch, 0x36: 0, 0x5F: 1, 0x60: 5, 0x61: 0x40, 0x62: 5, 0x63: 0, 0x64: 0, 0x5E: 0, 0x65: 0, 0x66: 0}
        else:  adr = {0x27F: ch, 0x280: 0, 0x2A9: 1, 0x2AA: 5, 0x2AB: 0x40, 0x2AC: 5, 0x2AD: 0, 0x2AE: 0, 0x2A8: 0, 0x2AF: 0, 0x2B0: 0}
        for a, v in adr.items(): lda(v); sta(a)
        jsr(on)
        if real:                              # (a short leader: 12 bytes, not 259)
            for i in range(12): lda(0x16); jsr(put)
        if o1: jsr(0xE57E if real else 0xE57B)
        else:  jsr(0xE60A if real else 0xE607); jsr(0xE62E)
        jsr(off); wait()
        lda(0); b(0xA2, 63, 0x9D, 1, 5, 0xCA, 0x10, 0xFA)                     # cleared
        sta(0x35 if o1 else 0x27F)                                           # CLOAD"": any name
        jsr(on)
        if ultra: lda(1); sta(0xC000); b(0xEA, 0xEA, 0xEA)
        elif o1: jsr(0xE4A8)
        else: jsr(0xE4AC); jsr(0xE4E0)
        jsr(off)
        b(0xA2, 63, 0xBD, 1, 5, 0x9D, n * 64, 7, 0xCA, 0x10, 0xF7)
        w(0xAD, 0x49 if o1 else 0x293); sta(0x680 + n)
    lda(0xAA); sta(0x610); at = 0xC100 + len(c); w(0x4C, at)
    r = bytearray(rom); r[0x100:0x100 + len(c)] = c; r[0x3FFC:0x3FFE] = (0x00, 0xC1)
    img = bytes(r) if not o1 else bytes(16384) + bytes(r)
    with open(os.path.join(out, 'save_%s.hex' % name), 'w') as f:
        f.write('\n'.join('%02x%02x' % (img[i + 1], img[i]) for i in range(0, len(img), 2)) + '\n')
atmos, oric1 = (open(os.path.join(roms, n), 'rb').read()[:16384] for n in ('atmos.rom', 'oric1.rom'))
build('atmos', atmos, 0, 0, 0); build('atmos_ultra', atmos, 0, 1, 0); build('atmos_real', atmos, 0, 0, 1)
build('oric1', oric1, 1, 0, 0); build('oric1_real', oric1, 1, 0, 1)