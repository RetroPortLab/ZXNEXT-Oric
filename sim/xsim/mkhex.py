# NEXTOric xsim bench: its data.  mkhex.py <rom folder> <out folder> [<disks.txt name>...]
# (a disk's list is what fw/disks.c gave for every sector: "S t s r result bytes", "I t s n result")
import sys, os
roms, out = sys.argv[1:3]
def words(b, n):
    b = b + b'\0' * (len(b) & 1)
    with open(os.path.join(out, n), 'w') as f: f.write('\n'.join('%02x%02x' % (b[i + 1], b[i]) for i in range(0, len(b), 2)) + '\n')
r = [open(os.path.join(roms, n), 'rb').read()[:16384] for n in ('atmos.rom', 'oric1.rom', 'pravetz8d.rom')]
words(b''.join(r), 'roms.hex')
# the test tape: machine code at $0500, started by itself: a red line, a
# message, then a loop; with data after it to check every byte that came
msg = b'TAPE LOADED AND RUNNING'
code = bytes([0x78, 0xA2, 39, 0xA9, 0x20, 0x9D, 0x10, 0xBD, 0xCA, 0x10, 0xFA,              # SEI; row 10 spaces
              0xA9, 0x11, 0x8D, 0x10, 0xBD,                                              # its first cell: red paper
              0xA2, len(msg) - 1, 0xBD, 0x40, 0x05, 0x9D, 0x62, 0xBD, 0xCA, 0x10, 0xF7,  # the message on row 12
              0x4C, 0x1B, 0x05])
body = code.ljust(0x40, b'\xEA') + msg
body += bytes((i * 37 + (i >> 8) * 11 + 5) & 255 for i in range(0x0900 - 0x0500 - len(body)))
start, end = 0x0500, 0x0500 + len(body)
# (the ROM's own end address is the last byte + 1; a byte of $24s and $16s first, to try the search for the leader)
tap = b'\x16' * 8 + b'\x24' + bytes([0, 0, 0x80, 0xC7, end >> 8, end & 255, start >> 8, start & 255, 0]) + b'TEST\0' + body + b'\0'
words(tap, 'tape.hex'); open(os.path.join(out, 'tape.len'), 'w').write(str(len(tap))); open(os.path.join(out, 'tape.body'), 'wb').write(body)
for d in sys.argv[3:]:
    res, ids, dat = [0] * 5760, [0] * 5760, bytearray(5760 * 256)
    for l in open(d + '.txt'):
        f = l.split(); t, s, r = map(int, f[1:4]); k = (s * 90 + t) * 32 + r
        if r > 31: continue
        if f[0] == 'S': res[k] = int(f[4], 16); b = bytes.fromhex(f[5]); assert len(b) == 256; dat[k * 256:k * 256 + 256] = b
        else: ids[k] = int(f[4], 16)
    n = os.path.join(out, os.path.basename(d))
    open(n + '.res', 'w').write('\n'.join('%08x' % x for x in res)); open(n + '.ids', 'w').write('\n'.join('%08x' % x for x in ids))
    open(n + '.dat', 'w').write(dat.hex('\n'))