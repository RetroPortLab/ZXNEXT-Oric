# NEXTOric: the pads' buttons as keys: learnt in the menu, pressed on the pad,
# named, and known to the core (rtl/keyboard.sv, rtl/savestate_hotkeys.v).
#   python pads_test.py <gcc> <work folder>     (run in the repository's folder)
import os, re, shutil, subprocess, sys
gcc, work = sys.argv[1:3]
os.makedirs(work, exist_ok=True)
shutil.copy('fw/input.c', work + '/input_under_test.c')
for h in ('input.h', 'lib.h', 'osd.h'): shutil.copy('fw/' + h, work)
hw = open('fw/hw.h').read()
hw = re.sub(r'#define REG\(n\).*', '#define REG(n) (dummy)\nuint32_t millis(void); void delay_ms(uint32_t);', hw)
for reg, to in (('KEYB_LO', 'lo'), ('KEYB_HI', 'hi'), ('JOY_RAW', 'joyraw'), ('KEY', 'klog[kn++ & 255]')):
    hw = re.sub(r'#define %s +REG\(\w+\)' % reg, '#define %s %s' % (reg, to), hw)
hw = re.sub(r'(?m)^.*\bmillis\(void\)\s*\{.*$|^.*\bdelay_ms\(.*\)\s*\{.*$', '', hw)
open(work + '/hw.h', 'w').write(hw)
m = open('fw/main.c').read()
s = m.index('static const char *key_name(uint16_t k)')
open(work + '/key_name.c', 'w').write(m[s:m.index('\n}\n', s) + 3])
shutil.copy('sim/pads_test.c', work)
exe = os.path.abspath(work + '/pads_test.exe')
env = dict(os.environ, PATH=os.path.dirname(gcc) + os.pathsep + os.environ['PATH'])
subprocess.check_call([gcc, '-O1', '-w', '-I' + work, work + '/pads_test.c', '-o', exe], env=env)
p = subprocess.run([exe], capture_output=True, text=True)
named = {}
for l in p.stdout.splitlines():
    if l.startswith('KEY '): named[int(l.split()[1], 16)] = l.split(None, 2)[2]
    else: print(l)
# the menu takes the keys the core knows, all of them and no others
core = {int(c, 16) for c in re.findall(r"^\s*'h(\w+):", open('rtl/keyboard.sv', encoding='latin1').read(), re.M)}
core |= {int(c, 16) for c in re.findall(r"8'h(\w+): begin ss_", open('rtl/savestate_hotkeys.v').read())}
print('%d keys in the core, %d with a name in the menu' % (len(core), len(named)))
if core != set(named): print('FAIL', 'core only', [hex(c) for c in core - set(named)], 'menu only', [hex(c) for c in set(named) - core])
sys.exit(p.returncode != 0 or core != set(named))
