# NEXTOric: every key of the Next's keyboard, with each shift, through
# fw/input.c, the core's matrix (rtl/keyboard.sv) and the ROMs' own key tables.
#   python keys_test.py <gcc> <work folder>     (run in the repository's folder)
# The ROMs (sdcard/oric/*.rom) aren't in the repository.
import os, re, subprocess, sys, shutil
gcc, work = sys.argv[1:3]
os.makedirs(work, exist_ok=True)
shutil.copy('fw/input.c', work + '/input_under_test.c')
for h in ('input.h', 'lib.h', 'osd.h'): shutil.copy('fw/' + h, work)
hw = open('fw/hw.h').read()
hw = re.sub(r'#define REG\(n\).*', '#define REG(n) (dummy)\nuint32_t millis(void); void delay_ms(uint32_t);', hw)
for reg, to in (('KEYB_LO', 'lo'), ('KEYB_HI', 'hi'), ('KEY', 'klog[kn++ & 255]')):
    hw = re.sub(r'#define %s +REG\(\w+\)' % reg, '#define %s %s' % (reg, to), hw)
hw = re.sub(r'(?m)^.*\bmillis\(void\)\s*\{.*$|^.*\bdelay_ms\(.*\)\s*\{.*$', '', hw)
open(work + '/hw.h', 'w').write(hw)
shutil.copy('sim/keys_test.c', work)
exe = os.path.abspath(work + '/keys_test.exe')
env = dict(os.environ, PATH=os.path.dirname(gcc) + os.pathsep + os.environ['PATH'])
subprocess.check_call([gcc, '-O1', '-w', '-I' + work, work + '/keys_test.c', '-o', exe], env=env)

# the core's matrix: PS/2 code -> switch -> (row, column)
sv = open('rtl/keyboard.sv', encoding='latin1').read()
sw = {int(c, 16): s for c, s in re.findall(r"'h(\w+):\s*(sw\w+)\s*<= key_pressed", sv)}
pos, col = {}, None
for l in sv[sv.index('if (col == 7)'):].splitlines():
    m = re.search(r'col == (\d)', l)
    if m: col = int(m[1])
    for s, r in re.findall(r'(sw\w+?)(?:_matrix)?\s*& ~row_mask\[(\d)\]', l): pos[s] = (int(r), col)
TAB = {'atmos': 0x3F78, 'oric1': 0x3F70, 'pravetz8d': 0x3F78}
def switches(code, prav):
    if code & 0xFF == 0x52: return ['sw2', 'swls'] if prav else ['swsq']
    return [sw[code & 0xFF]] if code & 0xFF in sw else []

L = lambda r, c: r * 7 + c
names = {}
for r, ks in enumerate(['cZXCV', 'ASDFG', 'QWERT', '12345', '09876', 'POIUY', 'eLKJH', ' sMNB']):
    for c, k in enumerate(ks): names[k] = L(r, c)
CS, SS, EXT = names.pop('c'), names.pop('s'), L(0, 5)
extra = dict(UP=L(0,6), CAPS=L(1,5), GRAPH=L(1,6), TRUE=L(2,5), INV=L(2,6), BREAK=L(3,5), EDIT=L(3,6), QUOTE=L(4,6), SEMI=L(4,5),
             COMMA=L(5,5), DOT=L(5,6), DEL=L(6,5), RIGHT=L(6,6), LEFT=L(7,5), DOWN=L(7,6))
SYM = dict(zip('1234567890RTOPHJKLZCVBNMX', '!@#$%&\'()_<>;"^-+=:?/*,._'))
EXS = dict(SYM, **{'S': '|', 'D': '\\', 'F': '{', 'G': '}', 'Y': '[', 'U': ']', 'H': '_', ' ': '_'})
for d in '0123456789': EXS.pop(d)
fails = n = 0
def run(rom, mode, steps):
    p = subprocess.run([exe], input='\n'.join('%d %d %s' % (mode, rom == 'pravetz8d', ''.join(','.join(map(str, s)) + ';' for s in st)) for st in steps) + '\n',
                       capture_output=True, text=True, check=True)
    return [l.split(';')[:-1] for l in p.stdout.splitlines()]
def check(rom, tests, mode=1):
    global fails, n
    rd = open('sdcard/oric/%s.rom' % rom, 'rb').read(); tab = rd[TAB[rom]:TAB[rom] + 128]
    for (what, st, want), out in zip(tests, run(rom, mode, [t[1] for t in tests])):
        held, got = set(), []
        for step in out:
            for e in step.split():
                if e == 'M': got.append('MENU'); continue
                code = int(e[1:], 16)
                if e[0] == '-': held.discard(code); continue
                held.add(code)
                fk = {5: 'F1', 6: 'F2', 4: 'F3', 0xC: 'F4', 3: 'F5', 0xB: 'F6', 0x83: 'F7', 0xA: 'F8', 9: 'NMI'}.get(code)
                if fk: got.append(fk); continue
                s = {x for c in held for x in switches(c, rom == 'pravetz8d')}
                mods = s & {'swls', 'swrs', 'swctl', 'swfcn'}
                keys = {x for x in switches(code, rom == 'pravetz8d')} - mods
                if not keys: got.append({'swls': 'SHIFT', 'swctl': 'CTRL', 'swfcn': 'FUNCT'}.get(''.join(mods & set(switches(code, 0))), '?')); continue
                r, c = pos[keys.pop()]
                ch = tab[r * 8 + c + (64 if mods & {'swls', 'swrs'} else 0)] & 0x7F
                if 'swctl' in mods: ch &= 0x1F
                got.append(chr(ch))
        got = [g for g in got if not (g in ('SHIFT', 'CTRL', 'FUNCT') and g not in want)]
        n += 1
        if got != want or held:
            fails += 1; print('FAIL', rom, what, 'wanted', want, 'got', got, 'still held', [hex(h) for h in held], out)
for rom in TAB:
    t = []
    none = '^_]}' if rom == 'pravetz8d' else ''
    s = lambda c: [] if c in none else [c]
    for k, b in names.items():
        if k == 'e': plain = ['\r']
        else: plain = [k.lower()]
        t.append(('plain ' + k, [[b], []], plain))
        if k.isalpha() and k != 'e': t.append(('caps ' + k, [[CS], [CS, b], [CS], []], [k]))
        w = s(SYM[k]) if k in SYM else []
        t.append(('sym ' + k, [[SS], [SS, b], [SS], []], w))
        t.append(('sym, shift let go first ' + k, [[SS], [SS, b], [b], []], w))
        w = ['MENU'] if k == 'e' else s(EXS[k]) if k in EXS else ['F' + k] if k in '12345678' else []
        t.append(('ext held ' + k, [[EXT], [EXT, b], [EXT], []], w))
        t.append(('chord held ' + k, [[CS], [CS, SS], [CS, SS, b], [CS, SS], []], w))
        w = [k] if k in '0123456789' else w           # a stray EXTEND: the digit itself
        t.append(('ext then ' + k, [[EXT], [], [b], []], w))
        t.append(('chord then ' + k, [[CS, SS], [], [b], []], w))
        t.append(('ext then two ' + k, [[EXT], [], [b], [], [b], []], w + plain))
    cs = {'1': ['\x1b'], '2': ['\x14'], '3': ['SHIFT'], '4': ['FUNCT'], '5': ['\x08'], '6': ['\n'], '7': ['\x0b'], '8': ['\t'], '9': ['CTRL'], '0': ['\x7f'], ' ': ['NMI'], 'e': ['\r']}
    for k, w in cs.items(): t.append(('caps ' + k, [[CS], [CS, names[k]], [CS], []], w))
    for k, d in dict(EDIT='1', CAPS='2', TRUE='3', INV='4', LEFT='5', DOWN='6', UP='7', RIGHT='8', GRAPH='9', DEL='0', BREAK=' ').items():
        t.append((k, [[extra[k]], []], cs[d]))
    for k, c in dict(QUOTE='"', SEMI=';', COMMA=',', DOT='.').items(): t.append((k, [[extra[k]], []], [c]))
    C, N9 = names['C'], names['9']
    t += [('CTRL-C, caps held', [[CS], [CS, N9], [CS, N9, C], [CS, N9], []], ['CTRL', '\x03']),
          ('CTRL-C, caps let go', [[CS], [CS, N9], [N9], [N9, C], []], ['CTRL', '\x03']),
          ('GRAPH C', [[extra['GRAPH']], [extra['GRAPH'], C], []], ['CTRL', '\x03']),
          ('a shift alone', [[CS], [], [SS], []], []),
          ('two quotes', [[SS], [SS, names['P']], [SS], [SS, names['P']], []], ['"', '"']),
          ('rolled over', [[SS, names['P']], [names['P'], C], [C], []], ['"', 'C']),
          ('menu opened with a symbol held', [[SS, names['P']], ['V', SS, names['P']], [], [SS, names['P']], []], ['"', '"']),
          ('too many keys', [list(range(12)), []], [])]
    check(rom, t)
# the Oric's way (as up to 0.5): the same key events as that version's
ref = {}
K = open('fw/input.c').read(); K = re.findall(r'\[K\((\d),(\d)\)\]=(\w+)', K[K.index('memb_map[56]'):])
old = {L(int(r), int(c)): int(v, 0) for r, c, v in K}
for (b, v), out in zip(old.items(), run('atmos', 0, [[[b], []] for b in old])):
    n += 1; want = ['+%03x ' % v, '-%03x ' % v] if v else ['', '']
    if out != want: fails += 1; print('FAIL Oric way', b, out, want)
out = run('atmos', 0, [[[EXT], [EXT, names['e']], []]])[0]; n += 1
if 'M ' not in out: fails += 1; print('FAIL Oric way menu', out)
print('%d checks, %d failed' % (n, fails)); sys.exit(fails != 0)
