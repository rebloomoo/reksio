#!/usr/bin/env python3
"""writes a copy of Newton.dll or Inertia.dll with probes: at chosen addresses a line of raw hex goes
to OutputDebugStringA, the slot in the traced BlooMooDLL (which does load at 0x10000000). for comparing
floats with the rewrite's BLOOMOO_TRACEPHYS lines. the dll's own bytes are only touched at the probe
sites, each a jmp to a stub in a new section; the stub saves the registers and the fpu and sse state,
so the run goes on as it would.

usage: patch_probe.py <dll in> <out> <bloomoodll.dll, the traced one> <spec> [--only KEYS]

spec, one probe a line, '#' a comment:

  ADDR LABEL ITEM ITEM...   (ADDR:SIZE! prints only the first time, for coverage)

ADDR is the address in the dll's preferred base, at an instruction boundary; the instructions that
fill the 5 bytes of the jmp are moved to the stub, so none of them may be relative or relocated. the
tool knows how long they are only from a size: ADDR:SIZE. an ITEM is BASE[+OFF[*...]][xCOUNT]:

  eax ecx edx ebx esp ebp esi edi   the register's value
  a0 a1 ...                         the Nth dword on the stack at the probe (a0 is [esp])
  @ADDR                             the dword at ADDR, an address in the dll's preferred base (a global),
                                    also when the loader moved the dll
  +OFF                              reads the dword at value+OFF and goes on from it, OFF in hex
  xCOUNT                            prints COUNT dwords from the last address (value+OFF) instead

examples:  10034520:6 isl ecx a1+ac  /  10010ae0:5 int ecx+50x4

  --only KEYS  only the probes whose label is in the comma list KEYS (WINETRACE_ONLY)
  -h, --help  this text
"""
import re
import struct
import sys

sys.path.insert(0, __file__.rsplit('/', 1)[0])
from patch_inertia import iat, load  # noqa: E402

REG = {'edi': 0, 'esi': 4, 'ebp': 8, 'esp': 12, 'ebx': 16, 'edx': 20, 'ecx': 24, 'eax': 28}


def relocated(img, pe, secs):
    ro = struct.unpack_from('<I', img, pe + 24 + 136)[0]
    rs = struct.unpack_from('<I', img, pe + 24 + 140)[0]
    out = set()
    if not ro:
        return out
    for name, va, vs, raw, rsz in secs:
        if va <= ro < va + max(vs, rsz):
            o = ro - va + raw
    end = o + rs
    while o < end:
        page, size = struct.unpack_from('<II', img, o)
        if not size:
            break
        for k in range((size - 8) // 2):
            e = struct.unpack_from('<H', img, o + 8 + k * 2)[0]
            if e >> 12:
                for j in range(4):
                    out.add(page + (e & 0xfff) + j)
        o += size
    return out


class Code:
    def __init__(self):
        self.b = bytearray()

    def raw(self, *x):
        self.b += bytes(x)

    def d32(self, v):
        self.b += struct.pack('<I', v & 0xffffffff)


def main():
    args = sys.argv[1:]
    only = None
    if '--only' in args:
        i = args.index('--only'); only = set(args[i + 1].split(',')); del args[i:i + 2]
    if len(args) != 4:
        print(__doc__)
        sys.exit(0 if args and args[0] in ('-h', '--help') else 2)
    src, dst, traced, specf = args
    img, pe, secs = load(src)
    shdr = pe + 24 + struct.unpack_from('<H', img, pe + 20)[0] + 40 * len(secs)
    base = struct.unpack_from('<I', img, pe + 24 + 28)[0]
    b, bpe, bsecs = load(traced)
    ods = iat(b, bpe, bsecs, b'KERNEL32.dll', b'OutputDebugStringA')

    falign = struct.unpack_from('<I', img, pe + 24 + 36)[0]
    salign = struct.unpack_from('<I', img, pe + 24 + 32)[0]
    last = secs[-1]
    new_va = (last[1] + max(last[2], last[4]) + salign - 1) & ~(salign - 1)
    new_ro = (last[3] + last[4] + falign - 1) & ~(falign - 1)
    rel = relocated(img, pe, secs)

    c = Code()
    # helpers: edi the line. append: copies the zero ended text after its call
    hex8 = len(c.b)
    # eax to 8 hex digits at edi, and a space; ecx, edx lost
    c.raw(0xB9, 8, 0, 0, 0)                  # mov ecx, 8
    loop = len(c.b)
    c.raw(0xC1, 0xC0, 4)                     # rol eax, 4
    c.raw(0x89, 0xC2, 0x83, 0xE2, 0x0F)      # mov edx, eax; and edx, 15
    c.raw(0x83, 0xC2, 0x30)                  # add edx, '0'
    c.raw(0x83, 0xFA, 0x3A, 0x7C, 0x03, 0x83, 0xC2, 0x27)  # cmp edx, ':'; jl +3; add edx, 39
    c.raw(0x88, 0x17, 0x47)                  # mov [edi], dl; inc edi
    c.raw(0x49, 0x75, (loop - (len(c.b) + 3)) & 0xff)  # dec ecx; jnz loop
    c.raw(0xC6, 0x07, 0x20, 0x47, 0xC3)      # mov byte [edi], ' '; inc edi; ret
    append = len(c.b)
    c.raw(0x5E)                              # pop esi
    c.raw(0xAC, 0x84, 0xC0, 0x74, 0x03, 0xAA, 0xEB, 0xF8)  # lodsb; test al, al; jz +3; stosb; jmp back
    c.raw(0xFF, 0xE6)                        # jmp esi

    def call(t):
        c.raw(0xE8)
        c.d32(t - (len(c.b) + 4))

    for line in open(specf):
        line = line.split('#')[0].split()
        if not line or (only is not None and line[1] not in only):
            continue
        once = line[0].endswith('!')
        addr, size = line[0].rstrip('!').split(':')
        addr, size = int(addr, 16), int(size)
        assert size >= 5
        rva = addr - base
        for j in range(size):
            assert rva + j not in rel, 'relocated bytes at %x' % addr
        o = None
        for name, va, vs, raw, rsz in secs:
            if va <= rva < va + min(vs, rsz):
                o = rva - va + raw
        assert o is not None, 'no file bytes at %x' % addr
        stub = len(c.b)
        c.raw(0x9C, 0x60, 0xFC)              # pushfd; pushad; cld
        over = None
        if once:
            # a flag byte in the stub: only the first time prints
            c.raw(0xEB, 0x01, 0x00)          # jmp +1; the flag
            flag = len(c.b) - 1
            c.raw(0xE8, 0, 0, 0, 0, 0x58)    # call +0; pop eax
            here = len(c.b) - 1
            c.raw(0x80, 0xB8); c.d32(flag - here); c.raw(0)  # cmp byte [eax+flag], 0
            c.raw(0x0F, 0x85); over = len(c.b); c.d32(0)     # jnz past the print
            c.raw(0xC6, 0x80); c.d32(flag - here); c.raw(1)  # mov byte [eax+flag], 1
        c.raw(0x89, 0xE5)                    # mov ebp, esp
        c.raw(0x81, 0xEC); c.d32(0x1000)     # sub esp, 0x1000
        c.raw(0x83, 0xE4, 0xF0)              # and esp, -16
        c.raw(0x0F, 0xAE, 0x04, 0x24)        # fxsave [esp]
        c.raw(0x8D, 0xBC, 0x24); c.d32(0x200)  # lea edi, [esp+0x200]
        call(append)
        c.b += ('%s ' % line[1]).encode() + b'\0'
        for item in line[2:]:
            count = 1
            m = re.search(r'x(\d+)$', item)
            if m:
                item, count = item[:m.start()], int(m.group(1))
            parts = item.split('+')
            head, offs = parts[0], [int(p, 16) for p in parts[1:]]
            if head in REG:
                c.raw(0x8B, 0x5D, REG[head])  # mov ebx, [ebp+reg]
            elif head.startswith('@'):
                # a global of the dll by its preferred address, wherever the loader put the dll (riwc's four
                # dlls all prefer 0x10000000): the stub's own address against its preferred one
                c.raw(0xE8, 0, 0, 0, 0, 0x5B)  # call +0; pop ebx
                pop = len(c.b) - 1
                c.raw(0x8B, 0x9B); c.d32(int(head[1:], 16) - (base + new_va + pop))  # mov ebx, [ebx+disp]
            else:
                c.raw(0x8B, 0x9D); c.d32(0x24 + 4 * int(head[1:]))  # mov ebx, [ebp+0x24+n*4]
            # the last offset with a count is where to print from, with none it is read too
            chain = offs if count == 1 else offs[:-1]
            for off in chain:
                c.raw(0x85, 0xDB, 0x74, 0x06)  # test ebx, ebx; jz +6: a null stays null
                c.raw(0x8B, 0x9B); c.d32(off)  # mov ebx, [ebx+off]
            if count == 1:
                c.raw(0x89, 0xD8)            # mov eax, ebx
                call(hex8)
            else:
                start = offs[-1] if offs else 0
                for k in range(count):
                    c.raw(0x85, 0xDB, 0x74, 0x06)  # test ebx, ebx; jz +6
                    c.raw(0x8B, 0x83); c.d32(start + 4 * k)  # mov eax, [ebx+..]
                    call(hex8)
        c.raw(0xC6, 0x07, 0)                 # mov byte [edi], 0
        c.raw(0x8D, 0x84, 0x24); c.d32(0x200)  # lea eax, [esp+0x200]
        c.raw(0x50)                          # push eax
        c.raw(0xFF, 0x15); c.d32(ods)        # call [OutputDebugStringA]
        c.raw(0x0F, 0xAE, 0x0C, 0x24)        # fxrstor [esp]
        c.raw(0x89, 0xEC)                    # mov esp, ebp
        if over is not None:
            struct.pack_into('<i', c.b, over, len(c.b) - (over + 4))
        c.raw(0x61, 0x9D)                    # popad; popfd
        c.b += img[o:o + size]
        c.raw(0xE9)
        c.d32((rva + size) - (new_va + len(c.b) + 4))
        img[o] = 0xE9
        struct.pack_into('<i', img, o + 1, new_va + stub - (rva + 5))
        for j in range(5, size):
            img[o + j] = 0x90

    data = bytes(c.b)
    rsize = (len(data) + falign - 1) & ~(falign - 1)
    while len(img) < new_ro:
        img.append(0)
    img[new_ro:new_ro + rsize] = data + b'\0' * (rsize - len(data))
    n = struct.unpack_from('<H', img, pe + 6)[0]
    assert shdr + 40 <= secs[0][3], 'no room for a section header'
    img[shdr:shdr + 40] = b'.probe\0\0' + struct.pack('<IIIIIIHHI', len(data), new_va, rsize, new_ro, 0, 0, 0, 0, 0xE0000020)
    struct.pack_into('<H', img, pe + 6, n + 1)
    struct.pack_into('<I', img, pe + 24 + 56, (new_va + len(data) + salign - 1) & ~(salign - 1))
    open(dst, 'wb').write(img)
    print('probes: %d bytes of stubs in %s' % (len(data), dst))


if __name__ == '__main__':
    main()
