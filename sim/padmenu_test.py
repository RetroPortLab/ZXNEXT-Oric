# NEXTOric: the menu's Controls and Pad buttons pages, the real firmware code
# on the PC (padmenu_test.c).
#   python padmenu_test.py <gcc> <work folder> [show]     (run in the repository's folder)
import os, re, shutil, subprocess, sys
gcc, work = sys.argv[1:3]
os.makedirs(work, exist_ok=True)
for f in os.listdir('fw'):
    if f.endswith('.h') and f != 'hw.h': shutil.copy('fw/' + f, work)
for f in ('main', 'input', 'osd'): open(work + '/%s_under_test.c' % f, 'w').write(open('fw/%s.c' % f).read().replace('int main(void)', 'int fw_main(void)'))
shutil.copy('fw/lib.c', work)
shutil.copytree('fw/fatfs', work + '/fatfs', dirs_exist_ok=True)
open(work + '/version.h', 'w').write('#define CORE_VERSION "%s"\n' % open('VERSION').read().strip())
hw = open('fw/hw.h').read()
hw = re.sub(r'#define REG\(n\).*', '#define REG(n) (dummy)\nuint32_t millis(void); void delay_ms(uint32_t);', hw)
for reg, to in (('KEYB_LO', 'lo'), ('KEYB_HI', 'hi'), ('JOY_RAW', 'joyraw'), ('INPUTS', 'inputs'), ('CORE_CFG2', 'cfg2'), ('DL_BUSY', 'zero'),
                ('PS2_KBD', 'zero'), ('PS2_MOUSE', 'zero'), ('KEY', 'klog[kn++ & 255]')):
    hw = re.sub(r'#define %s +REG\(\w+\)' % reg, '#define %s %s' % (reg, to), hw)
hw = re.sub(r'(?m)^.*\bmillis\(void\)\s*\{.*$|^.*\bdelay_ms\(.*\)\s*\{.*$', '', hw)
open(work + '/hw.h', 'w').write(hw)
# (lib.c has its own delay_ms and registers: only its text functions are wanted)
lib = open('fw/lib.c').read()
open(work + '/lib.c', 'w').write(re.sub(r'(?ms)^void delay_ms\(.*?^\}\n|^void delay_ms\([^\n]*\}\n', '', lib).replace('#include "hw.h"', 'static unsigned dummy;\n#include "hw.h"'))
shutil.copy('sim/padmenu_test.c', work)
exe = os.path.abspath(work + '/padmenu_test.exe')
env = dict(os.environ, PATH=os.path.dirname(gcc) + os.pathsep + os.environ['PATH'])
subprocess.check_call([gcc, '-O0', '-w', '-fno-builtin', '-I' + work, '-I' + work + '/fatfs', work + '/padmenu_test.c', work + '/lib.c', '-o', exe], env=env)
sys.exit(subprocess.run([exe] + sys.argv[3:]).returncode)
