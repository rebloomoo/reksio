#!/usr/bin/env python3
"""tools/winetrace without wine: physcmp.py fails a run whose original trace has a gate timeout, and
patch_dll.py's input gate (emit_gate) is run on a small x86 interpreter of the instructions it uses: the
first waits before the input thread polled, a pass whose polls come in time, and the long wait that runs
out, counts and writes "gatetimeout N". with RiKwA-Patched next to the repository the whole patch of its
dll is made too.

usage: winetrace_test.py

  -h, --help  this text
"""
import os
import struct
import subprocess
import sys
import tempfile

if '-h' in sys.argv[1:] or '--help' in sys.argv[1:]:
    print(__doc__.strip())
    sys.exit(0)
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
tools = os.path.join(root, 'tools', 'winetrace')
sys.path.insert(0, tools)
import patch_dll as P  # noqa: E402

# physcmp: the same trace both sides passes; a gatetimeout line in the original fails it
TRACE = ''.join('tick\nphy 00000001 3f800000\nsig X ONFRAMECHANGED\n' for _ in range(20))


def physcmp(dll):
    with tempfile.TemporaryDirectory() as d:
        open(os.path.join(d, 'RTYPE.dll'), 'w').write(dll)
        open(os.path.join(d, 'RTYPE.ours'), 'w').write(''.join('dll ' + l + '\n' for l in TRACE.splitlines()))
        r = subprocess.run([sys.executable, '-I', os.path.join(tools, 'physcmp.py'), d], capture_output=True, text=True)
        return r.returncode, r.stdout


rc, out = physcmp(TRACE)
assert rc == 0 and out.startswith('pass '), out
cut = TRACE.index('tick', len(TRACE) // 2)
rc, out = physcmp(TRACE[:cut] + 'gatetimeout 00000001\n' + TRACE[cut:])
assert rc == 1 and 'input gate timed out: invalid run (tick 11)' in out, out
# fast mode's virtual DirectSound asked a method it does not model
rc, out = physcmp(TRACE[:cut] + 'vdsound unknown dsb 10\n' + TRACE[cut:])
assert rc == 1 and 'vdsound unknown dsb 10: invalid run (tick 11)' in out, out


class Cpu:
    """the instructions of emit_gate and the helpers it calls; ZF and SF only"""
    SLEEP, ODS, STOP = 0xfff00001, 0xfff00002, 0xfff00003

    def __init__(self, a):
        self.mem = bytearray(a.b) + bytearray(0x1000)
        self.org = a.org
        self.r = {'eax': 0, 'ecx': 0, 'edx': 0, 'ebx': 0, 'esp': a.org + len(self.mem) - 16, 'ebp': 0, 'esi': 0, 'edi': 0}
        self.zf = self.sf = False
        self.sleep = lambda: None
        self.lines = []

    def rd(self, va, n=4):
        return int.from_bytes(self.mem[va - self.org:va - self.org + n], 'little')

    def wr(self, va, v, n=4):
        self.mem[va - self.org:va - self.org + n] = (v & ((1 << 8 * n) - 1)).to_bytes(n, 'little')

    def flags(self, v):
        v &= 0xffffffff
        self.zf, self.sf = v == 0, bool(v & 0x80000000)
        return v

    def push(self, v):
        self.r['esp'] -= 4
        self.wr(self.r['esp'], v)

    def pop(self):
        v = self.rd(self.r['esp'])
        self.r['esp'] += 4
        return v

    def call_import(self, f):
        ret, arg = self.pop(), self.pop()  # stdcall, one argument
        if f == self.SLEEP:
            assert arg == 1
            self.sleep()
        elif f == self.ODS:
            s = self.mem[arg - self.org:]
            self.lines.append(bytes(s[:s.index(0)]).decode())
        else:
            raise AssertionError(hex(f))
        return ret

    def run(self, ip):
        r, m = self.r, self.rd
        self.push(self.STOP)
        steps = 0
        while ip != self.STOP:
            steps += 1
            assert steps < 10 ** 6
            b = self.mem[ip - self.org:ip - self.org + 8]
            op = b[0]
            if op == 0xA1: r['eax'] = m(m(ip + 1)); ip += 5
            elif op == 0x87 and b[1] == 0x05:
                a = m(ip + 2); r['eax'], v = m(a), r['eax']; self.wr(a, v); ip += 6
            elif op == 0x80 and b[1] == 0x3D: self.flags(m(m(ip + 2), 1) - b[6]); ip += 7
            elif op == 0x0F and b[1] in (0x84, 0x85):
                rel = struct.unpack_from('<i', b, 2)[0]
                ip += 6
                if self.zf == (b[1] == 0x84): ip += rel
            elif op == 0x8B and b[1] in (0x1D, 0x2D): r['ebx' if b[1] == 0x1D else 'ebp'] = m(m(ip + 2)); ip += 6
            elif op == 0xB9: r['ecx'] = m(ip + 1); ip += 5
            elif op == 0xBE: r['esi'] = m(ip + 1); ip += 5
            elif op == 0x85 and b[1] in (0xDB, 0xED, 0xF6): self.flags(r[{0xDB: 'ebx', 0xED: 'ebp', 0xF6: 'esi'}[b[1]]]); ip += 2
            elif op == 0x84 and b[1] == 0xC0: self.flags(r['eax'] & 0xff); ip += 2
            elif op == 0x39 and b[1] in (0x1D, 0x2D): self.flags(m(m(ip + 2)) - r['ebx' if b[1] == 0x1D else 'ebp']); ip += 6
            elif op == 0x51: self.push(r['ecx']); ip += 1
            elif op == 0x50: self.push(r['eax']); ip += 1
            elif op == 0x59: r['ecx'] = self.pop(); ip += 1
            elif op == 0x6A: self.push(b[1]); ip += 2
            elif op == 0x49: r['ecx'] = self.flags(r['ecx'] - 1); ip += 1
            elif op == 0x47: r['edi'] += 1; ip += 1
            elif op == 0xFF and b[1] == 0x15:
                self.push(ip + 6); ip = self.call_import(m(m(ip + 2)))
            elif op == 0xFF and b[1] == 0x05: a = m(ip + 2); self.wr(a, self.flags(m(a) + 1)); ip += 6
            elif op == 0xC6 and b[1] == 0x05: self.wr(m(ip + 2), b[6], 1); ip += 7
            elif op == 0xC6 and b[1] == 0x07: self.wr(r['edi'], b[2], 1); ip += 3
            elif op == 0x83 and b[1] == 0xEC: r['esp'] -= b[2]; ip += 3
            elif op == 0x83 and b[1] == 0xC4: r['esp'] += b[2]; ip += 3
            elif op == 0x83 and b[1] == 0xE2: r['edx'] &= b[2]; ip += 3
            elif op == 0x89 and b[1] in (0xE7, 0xE0, 0xC2):
                d, s = {0xE7: ('edi', 'esp'), 0xE0: ('eax', 'esp'), 0xC2: ('edx', 'eax')}[b[1]]
                r[d] = r[s]; ip += 2
            elif op == 0xE8: self.push(ip + 5); ip += 5 + struct.unpack_from('<i', b, 1)[0]
            elif op == 0xC3: ip = self.pop()
            elif op == 0x74: ip += 2 + (struct.unpack_from('<b', b, 1)[0] if self.zf else 0)
            elif op == 0xEB: ip += 2 + struct.unpack_from('<b', b, 1)[0]
            elif op == 0xAC: r['eax'] = (r['eax'] & ~0xff) | m(r['esi'], 1); r['esi'] += 1; ip += 1
            elif op == 0xAA: self.wr(r['edi'], r['eax'], 1); r['edi'] += 1; ip += 1
            elif op == 0xC1 and b[1] == 0xC0:
                v = r['eax']; r['eax'] = ((v << b[2]) | (v >> (32 - b[2]))) & 0xffffffff; ip += 3
            elif op == 0x8A and b[1] == 0x92: r['edx'] = (r['edx'] & ~0xff) | m(m(ip + 2) + r['edx'], 1); ip += 6
            elif op == 0x88 and b[1] == 0x17: self.wr(r['edi'], r['edx'], 1); ip += 2
            elif op == 0xE2:
                r['ecx'] = (r['ecx'] - 1) & 0xffffffff
                ip += 2 + (struct.unpack_from('<b', b, 1)[0] if r['ecx'] else 0)
            else:
                raise AssertionError('no %s at %#x' % (bytes(b).hex(), ip))


def gate():
    a = P.Asm(0x20000000)
    var = {n: a.here + 4 * i for i, n in enumerate(('vms', 'gateoff', 'mpolls', 'kpolls', 'gatetimeouts', 'realsleep', 'ods'))}
    a.b += bytes(4 * len(var))
    h = P.Hooks(a, var['ods'])
    h.strings['gatetimeout '] = a.here
    a.b += b'gatetimeout \0'
    P.emit_helpers(a)
    a.align()
    a.label('start')
    P.emit_gate(a, var, h)
    a.raw(0xC3)
    a.resolve()
    c = Cpu(a)
    c.wr(var['realsleep'], Cpu.SLEEP)
    c.wr(var['ods'], Cpu.ODS)
    return c, var, a.labels['start']


c, var, start = gate()
# no input thread yet: the short first wait, not counted
n = [0]
c.sleep = lambda: n.__setitem__(0, n[0] + 1)
c.wr(var['gateoff'], 0, 1)
c.run(start)
assert n[0] == P.FIRST_WAITS and c.rd(var['gateoff'], 1) == 1, n
assert c.rd(var['gatetimeouts']) == 0 and c.lines == [], c.lines
# only the mouse has polled: the same
c.wr(var['mpolls'], 5); c.wr(var['gateoff'], 0, 1); n[0] = 0
c.run(start)
assert n[0] == P.FIRST_WAITS and c.rd(var['gatetimeouts']) == 0 and c.lines == []
# the gate off (a wait ran out, no stub since): no wait at all
c.wr(var['kpolls'], 7); n[0] = 0
c.run(start)
assert n[0] == 0 and c.lines == []


def polled_after(k):
    c.wr(var['gateoff'], 0, 1)
    n[0] = 0

    def sleep():
        n[0] += 1
        if n[0] == k:
            c.wr(var['mpolls'], c.rd(var['mpolls']) + 1)
            c.wr(var['kpolls'], c.rd(var['kpolls']) + 1)
    c.sleep = sleep
    c.run(start)
    return n[0]


# the polls come in time: no line, the gate stays on
assert polled_after(3) == 3 and c.rd(var['gateoff'], 1) == 0 and c.lines == []
assert polled_after(P.GATE_WAITS - 1) == P.GATE_WAITS - 1 and c.lines == []
# they do not: every wait used, counted and written, the gate off
assert P.GATE_WAITS >= 2000
assert polled_after(0) == P.GATE_WAITS and c.rd(var['gateoff'], 1) == 1
assert c.rd(var['gatetimeouts']) == 1 and c.lines == ['gatetimeout 00000001'], c.lines
assert polled_after(0) == P.GATE_WAITS and c.lines[1:] == ['gatetimeout 00000002'], c.lines
assert c.r['esp'] == c.org + len(c.mem) - 16, 'stack not balanced'

# the whole patch of RiKwA's dll, when it is there
parent = subprocess.run(['git', '-C', root, 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True).stdout.strip()
parent = os.path.dirname(os.path.dirname(parent)) if parent.endswith('/.git') else os.path.dirname(root)
dll = os.path.join(parent, 'RiKwA-Patched', 'BlooMooDLL.dll')
if not os.path.isfile(dll):
    print('physcmp and the gate pass; no RiKwA-Patched for the whole patch')
    sys.exit(0)
with tempfile.TemporaryDirectory() as d:
    out = os.path.join(d, 'bloomoodll.dll')
    r = subprocess.run([sys.executable, '-I', os.path.join(tools, 'patch_dll.py'), dll, out, '--events', '10:key:30;20:keyup:30',
                        '--virtual-clock', '--fixed-random', '--trace-rand'], capture_output=True, text=True)
    assert r.returncode == 0, r.stdout + r.stderr
    img = open(out, 'rb').read()
    assert img.count(b'gatetimeout \0') == 1 and b'replay 0 mouse / 2 key events' in r.stdout.encode(), r.stdout
    # fast: its sites are found in this dll (CWindow::Tick's domodal call, the input thread)
    r = subprocess.run([sys.executable, '-I', os.path.join(tools, 'patch_dll.py'), dll, out, '--events', '10:key:30',
                        '--virtual-clock', '--fixed-random', '--fast', '--end-passes', '100'], capture_output=True, text=True)
    assert r.returncode == 0 and r.stdout.rstrip().endswith(', fast'), r.stdout + r.stderr
    fast = open(out, 'rb').read()
    assert fast[:len(img) - 0x40000] != img[:len(img) - 0x40000]
    # --only: tick, wavend and the scene count are hooked, nothing else; no rnd without its key
    r = subprocess.run([sys.executable, '-I', os.path.join(tools, 'patch_dll.py'), dll, out, '--events', '10:key:30',
                        '--virtual-clock', '--fixed-random', '--trace-rand', '--fast', '--only', 'tick,wavend'],
                       capture_output=True, text=True)
    assert r.returncode == 0 and ' 3 hooks,' in r.stdout, r.stdout + r.stderr
    r = subprocess.run([sys.executable, '-I', os.path.join(tools, 'patch_dll.py'), dll, out, '--events', '10:key:30',
                        '--virtual-clock', '--only', 'sig'], capture_output=True, text=True)
    assert r.returncode != 0 and 'needs tick' in r.stderr, r.stdout + r.stderr
print('physcmp, the gate and the patch of', dll, 'pass')
