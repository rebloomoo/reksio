#!/usr/bin/env python3
"""patch_dll.py --fast without wine, its code run on tests/shell/x86mini.py: the multimedia timer stand-ins
(timeSetEvent and timeKillEvent, the due callbacks after CSoundManager::domodal with each one's due time)
and the virtual DirectSound (the device, the primary buffer and the secondary buffers modelled whole: no
call leaves the model but GlobalAlloc and GlobalFree; the play cursor and status on the pass clock: Play,
Stop, looping, the end of a buffer that is not looping, SetCurrentPosition, SetFrequency; Lock on the
buffer's own memory, wrapped; the range checks of volume, pan and frequency; Release freeing; an unknown
method writing its line and holding).

usage: winetrace_fast_test.py

  -h, --help  this text
"""
import os
import sys

if '-h' in sys.argv[1:] or '--help' in sys.argv[1:]:
    print(__doc__.strip())
    sys.exit(0)
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(here)), 'tools', 'winetrace'))
sys.path.insert(0, here)
import patch_dll as P  # noqa: E402
from x86mini import Cpu  # noqa: E402

ORG, SIZE = 0x30000000, 0x400000
IMP = ORG + 0x100000   # python functions live here, one per 16 bytes
HEAP = ORG + 0x180000

a = P.Asm(ORG)
var = {}
for n in ('vms', 'atime', 'galloc', 'gfree', 'ods', 'realsleep'):
    var[n] = a.here
    a.d32(0)
imports = {}


def imp(fn):
    va = IMP + 16 * len(imports)
    imports[va] = fn
    return va


calls = []
dm = imp(lambda c: (calls.append(('domodal', c.r['ecx'])), c.ret(0))[1])
a.labels['dm_thunk'] = dm
P.emit_fast(a, var)
P.emit_dsound(a, var, var['galloc'], var['gfree'], var['ods'])
a.resolve()
c = Cpu(ORG, SIZE)
c.load(ORG, a.b)
c.imports = imports
L = a.labels
heap = [HEAP]
live = {}   # address -> size of every GlobalAlloc block not freed
fail_alloc = []


def galloc(cpu):
    flags, n = cpu.arg(0), cpu.arg(1)
    assert flags == 0x40
    if fail_alloc and fail_alloc.pop(0):
        return cpu.ret(2, 0)
    p = heap[0]
    heap[0] += (n + 15) & ~15
    assert heap[0] < ORG + SIZE - 0x10000
    live[p] = n
    return cpu.ret(2, p)


def gfree(cpu):
    p = cpu.arg(0)
    assert p in live, 'GlobalFree of %#x' % p
    del live[p]
    return cpu.ret(1, 0)


lines = []


def ods(cpu):
    p, s = cpu.arg(0), b''
    while cpu.rd(p, 1):
        s += bytes([cpu.rd(p, 1)])
        p += 1
    lines.append(s.decode())
    return cpu.ret(1, 0)


class Held(Exception):
    pass


def sleep(cpu):
    assert cpu.arg(0) == 0xffffffff
    raise Held()


c.wr(var['galloc'], imp(galloc))
c.wr(var['gfree'], imp(gfree))
c.wr(var['ods'], imp(ods))
c.wr(var['realsleep'], imp(sleep))


def alloc(n):
    p = heap[0]
    heap[0] += (n + 15) & ~15
    return p


def call(addr, *args):
    for x in reversed(args):
        c.push(x & 0xffffffff)
    sp = c.r['esp']
    c.run(addr)
    assert c.r['esp'] == sp + 4 * len(args), 'stack: %#x' % addr
    return c.r['eax']


def method(obj, k, *args):
    return call(c.rd(c.rd(obj) + 4 * k), obj, *args)


INVAL, NOIFACE, INVCALL, OOM = P.DSERR_INVALIDPARAM, P.E_NOINTERFACE, P.DSERR_INVALIDCALL, P.E_OUTOFMEMORY

# the device: nothing of wine's is asked
pp = alloc(4)
assert call(L['v_dsc8'], 0, pp, 0) == 0
ds = c.rd(pp)
assert c.rd(ds) == var['dsvtbl'] and c.rd(ds + P.P_REFS) == 1 and live == {ds: P.PROXY_SIZE}
assert method(ds, 6, 0x1234, 2) == 0, 'SetCooperativeLevel'

# a format: 44100 Hz, 16 bit mono (align 2); one second of data
wfx = alloc(20)
c.wr(wfx + 4, 44100); c.wr(wfx + 12, 2, 2)
desc = alloc(36)
c.wr(desc, 36); c.wr(desc + 4, 0x100E0); c.wr(desc + 8, 88200); c.wr(desc + 16, wfx)


def create(flags=0x100E0, size=88200, fmt=None, want=0):
    c.wr(desc + 4, flags); c.wr(desc + 8, size); c.wr(desc + 16, wfx if fmt is None else fmt)
    out = alloc(4)
    c.wr(out, 0xdeadbeef)
    assert call(c.rd(c.rd(ds) + 12), ds, desc, out, 0) == want
    if want:
        assert c.rd(out) == 0, 'a failed create leaves no buffer'
    return c.rd(out)


# the primary buffer as RiKwA's 0x100ed850 has it: flags 0xe1, no format; SetFormat taken,
# QueryInterface for IDirectSoundBuffer8 E_NOINTERFACE as wine's
create(0xE1, 0, wfx, want=INVAL)
prim = create(0xE1, 0, 0)
assert c.rd(prim) == var['dspvtbl'] and c.rd(ds + P.P_PRIM) == prim
assert method(prim, 14, wfx) == 0
qi = alloc(4)
c.wr(qi, 0x1111)
assert method(prim, 0, 0, qi) == NOIFACE and c.rd(qi) == 0
assert create(0xE1, 0, 0) == prim and c.rd(prim + P.P_REFS) == 2, 'one primary, asked again'
assert method(prim, 2) == 1

# secondary buffers: their own memory of the asked size
b = create()
assert c.rd(b) == var['dsbvtbl'] and c.rd(b + P.P_FRAMES) == 44100 and c.rd(b + P.P_ALIGN) == 2
mem = c.rd(b + P.P_MEM)
assert live[mem] == 88200 and c.rd(b + P.P_BYTES) == 88200
create(size=3, want=INVAL)
create(size=0x10000000, want=INVAL)
create(fmt=0, want=INVAL)
bad = alloc(20)
create(fmt=bad, want=INVAL)
n = dict(live)
fail_alloc[:] = [False, True]
create(want=OOM)
assert live == n, 'the object goes when its memory cannot be had'
assert method(b, 14, wfx) == INVCALL, 'SetFormat of a secondary buffer'
assert method(b, 20) == 0, 'Restore'

st, cur = alloc(4), alloc(8)


def at(t):
    c.wr(var['atime'], t)


def status(buf):
    assert method(buf, 9, st) == 0
    return c.rd(st)


def cursor(buf):
    assert method(buf, 4, cur, cur + 4) == 0
    assert c.rd(cur) == c.rd(cur + 4)
    return c.rd(cur)


at(1000)
assert status(b) == 0 and cursor(b) == 0
assert method(b, 12, 0, 0, 0) == 0
at(1500)
assert status(b) == 1 and cursor(b) == 22050 * 2
at(1999)
assert status(b) == 1 and cursor(b) == (999 * 44100 // 1000) * 2
at(2000)
assert status(b) == 0 and cursor(b) == 88200, 'not looping: stopped at the end'
at(2600)
assert status(b) == 0 and cursor(b) == 88200
# from the start again, looping
assert method(b, 13, 0) == 0 and cursor(b) == 0
assert method(b, 12, 0, 0, 1) == 0
at(4100)
assert status(b) == 5 and cursor(b) == (66150 % 44100) * 2, 'looping wraps'
# Stop holds the cursor, Play goes on from it
assert method(b, 18) == 0 and status(b) == 0
held = cursor(b)
at(9000)
assert cursor(b) == held and method(b, 12, 0, 0, 0) == 0
at(9100)
assert cursor(b) == held + 4410 * 2
# SetFrequency: from here on at the new rate; 0 is the format's; out of range refused
assert method(b, 17, 22050) == 0
at(9300)
assert cursor(b) == held + (4410 + 4410) * 2
assert method(b, 17, 99) == INVAL and method(b, 17, 200001) == INVAL
assert method(b, 17, 0) == 0
at(9400)
assert cursor(b) == held + (8820 + 4410) * 2
assert method(b, 17, 100) == 0 and method(b, 17, 200000) == 0 and method(b, 17, 0) == 0
# SetCurrentPosition in bytes, to a whole frame, on from there; past the end refused
assert method(b, 13, 1001) == 0 and cursor(b) == 1000
at(9410)
assert cursor(b) == 1000 + 441 * 2
assert method(b, 13, 88200) == INVAL and cursor(b) == 1000 + 441 * 2
# volume and pan: kept when in range, GetVolume gives the volume
vol = alloc(4)
assert method(b, 6, vol) == 0 and c.rd(vol) == 0, 'full volume at first'
for v, ok in ((-10000, 1), (-10001, 0), (1, 0), (-2500, 1), (0, 1), (-7000, 1)):
    assert method(b, 15, v) == (0 if ok else INVAL), v
assert method(b, 6, vol) == 0 and c.rd(vol) == (-7000) & 0xffffffff
assert method(b, 6, 0) == INVAL
for p, ok in ((-10000, 1), (10000, 1), (-10001, 0), (10001, 0), (300, 1)):
    assert method(b, 16, p) == (0 if ok else INVAL), p
assert c.rd(b + P.P_PAN) == 300

# Lock: the buffer's memory, two parts when it wraps; Unlock taken
p1, n1, p2, n2 = alloc(4), alloc(4), alloc(4), alloc(4)


def lock(off, size, flags=0, want=0):
    for x in (p1, n1, p2, n2):
        c.wr(x, 0x5555)
    assert method(b, 11, off, size, p1, n1, p2, n2, flags) == want
    return c.rd(p1), c.rd(n1), c.rd(p2), c.rd(n2)


assert lock(0, 88200) == (mem, 88200, 0, 0)
assert lock(1000, 500) == (mem + 1000, 500, 0, 0)
assert lock(88000, 1000) == (mem + 88000, 200, mem, 800)
assert lock(0, 0, 2) == (mem, 88200, 0, 0), 'DSBLOCK_ENTIREBUFFER'
assert method(b, 12, 0, 0, 1) == 0
at(9420)
pos = cursor(b)
assert lock(0, 10, 1)[:2] == (mem + pos, 10), 'DSBLOCK_FROMWRITECURSOR'
lock(0, 88201, want=INVAL)
lock(88200, 1, want=INVAL)
assert method(b, 11, 0, 10, 0, n1, p2, n2, 0) == INVAL
assert method(b, 11, 0, 10, p1, n1, 0, 0, 0) == 0 and c.rd(n1) == 10
assert method(b, 19, mem, 10, 0, 0) == 0

# Release: the last one frees the memory and the buffer; AddRef counts
assert method(b, 1) == 2 and method(b, 2) == 1 and mem in live
assert method(b, 2) == 0 and mem not in live and b not in live
assert method(prim, 2) == 0 and prim not in live
assert method(ds, 2) == 0 and live == {}, live

# an unknown method: its line, then the main thread holds for good
pp = alloc(4)
call(L['v_dsc8'], 0, pp, 0)
ds = c.rd(pp)
for obj, what in ((create(), ('dsb', 10)), (ds, ('ds', 5)), (create(0xE1, 0, 0), ('dsp', 12))):
    c.push(obj)
    try:
        c.run(c.rd(c.rd(obj) + 4 * what[1]))
        raise AssertionError('no hold')
    except Held:
        pass
    assert lines[-1] == 'vdsound unknown %s %02d' % what, lines
    c.r['esp'] = ORG + SIZE - 64

# the timers: timeSetEvent at atime, the due ones after domodal, each with its own due time
seen = []


def cb(cpu):
    seen.append((cpu.arg(0), cpu.arg(2), cpu.rd(var['atime'])))
    return cpu.ret(5)


cbva = imp(cb)
at(1000); c.wr(var['vms'], 1000)
tid = call(L['v_tse'], 50, 10, cbva, 0x77, 1)
assert tid != 0
one = call(L['v_tse'], 120, 10, cbva, 0x88, 0)
assert one != tid
assert call(L['v_tbp'], 50) == 0
c.wr(var['vms'], 1049)
c.r['ecx'] = 0xC0FFEE
call(L['dm_post'])
assert calls[-1] == ('domodal', 0xC0FFEE) and seen == [], 'domodal with its this, nothing due'
c.wr(var['vms'], 1130)
call(L['dm_post'])
assert seen == [(tid, 0x77, 1050), (tid, 0x77, 1100), (one, 0x88, 1120)], seen
assert c.rd(var['atime']) == 1130, 'atime back to the pass'
c.wr(var['vms'], 1300)
seen.clear()
call(L['dm_post'])
assert seen == [(tid, 0x77, t) for t in (1150, 1200, 1250, 1300)], 'a one shot fires once'
assert call(L['v_tke'], tid) == 0 and call(L['v_tke'], tid) == 11
c.wr(var['vms'], 2000)
seen.clear()
call(L['dm_post'])
assert seen == [], 'killed'
print('the fast timers and the virtual DirectSound pass')
