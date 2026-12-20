#!/usr/bin/env python3
"""puts Inertia.dll on the traced BlooMooDLL's virtual clock (patch_dll.py --virtual-clock).

Inertia keeps its own timer with QueryPerformanceCounter and QueryPerformanceFrequency, which the
stand-ins in BlooMooDLL's import table do not reach. each call site (FF 15 slot) becomes a call to a
stub in the slack at the end of .text: the counter is BlooMooDLL's GetTickCount slot, the virtual
ms, times 1e6, the frequency 1e9, and the rewrite's clock gives the same quotient. the sites' base
relocations are switched off since Inertia loads away from its base and the stub's absolute reference
is into BlooMooDLL, which does load at 0x10000000.

usage: patch_inertia.py <Inertia.dll in> <out> <bloomoodll.dll, the traced one>
"""
import struct
import sys

sys.path.insert(0, __file__.rsplit('/', 1)[0])


def load(path):
    img = bytearray(open(path, 'rb').read())
    pe = struct.unpack_from('<I', img, 0x3c)[0]
    n = struct.unpack_from('<H', img, pe + 6)[0]
    o = pe + 24 + struct.unpack_from('<H', img, pe + 20)[0]
    secs = []
    for _ in range(n):
        name = img[o:o + 8].rstrip(b'\0').decode()
        vs, va, rs, ro = struct.unpack_from('<IIII', img, o + 8)
        secs.append((name, va, vs, ro, rs))
        o += 40
    return img, pe, secs


def r2o(secs, rva):
    for _, va, vs, ro, rs in secs:
        if va <= rva < va + max(vs, rs):
            return rva - va + ro
    raise ValueError(hex(rva))


def iat(img, pe, secs, dll, fn):
    base = struct.unpack_from('<I', img, pe + 24 + 28)[0]
    o = r2o(secs, struct.unpack_from('<I', img, pe + 24 + 104)[0])
    while True:
        lookup, _, _, name, first = struct.unpack_from('<IIIII', img, o)
        if not lookup and not first:
            break
        e = r2o(secs, name)
        if bytes(img[e:img.index(b'\0', e)]).lower() == dll.lower():
            i = 0
            while True:
                t = struct.unpack_from('<I', img, r2o(secs, lookup) + 4 * i)[0]
                if not t:
                    break
                if not t & 0x80000000:
                    e = r2o(secs, t) + 2
                    if bytes(img[e:img.index(b'\0', e)]) == fn:
                        return base + first + 4 * i
                i += 1
        o += 20
    raise KeyError(fn)


def main():
    if len(sys.argv) != 4:
        print(__doc__)
        sys.exit(0 if len(sys.argv) > 1 and sys.argv[1] in ('-h', '--help') else 2)
    src, dst, traced = sys.argv[1:4]
    img, pe, secs = load(src)
    b_img, b_pe, b_secs = load(traced)
    tick = iat(b_img, b_pe, b_secs, b'KERNEL32.dll', b'GetTickCount')
    base = struct.unpack_from('<I', img, pe + 24 + 28)[0]
    text = next(s for s in secs if s[0] == '.text')
    assert text[4] - text[2] >= 64, 'no slack in .text'
    stub_rva = text[1] + text[2] + 4 & ~3
    qpc = bytes([0xFF, 0x15]) + struct.pack('<I', tick) + bytes([  # call [GetTickCount]
        0xB9]) + struct.pack('<I', 1000000) + bytes([  # mov ecx, 1000000
        0xF7, 0xE1,  # mul ecx
        0x8B, 0x4C, 0x24, 0x04,  # mov ecx, [esp+4]
        0x89, 0x01, 0x89, 0x51, 0x04,  # mov [ecx], eax; mov [ecx+4], edx
        0xB8, 1, 0, 0, 0, 0xC2, 4, 0])  # mov eax, 1; ret 4
    qpf = bytes([0x8B, 0x4C, 0x24, 0x04, 0xC7, 0x01]) + struct.pack('<I', 1000000000) + bytes([
        0xC7, 0x41, 0x04, 0, 0, 0, 0, 0xB8, 1, 0, 0, 0, 0xC2, 4, 0])
    so = r2o(secs, stub_rva)
    img[so:so + len(qpc)] = qpc
    qpf_rva = stub_rva + len(qpc)
    img[so + len(qpc):so + len(qpc) + len(qpf)] = qpf
    # .text's virtual size must take the stubs in
    o = pe + 24 + struct.unpack_from('<H', img, pe + 20)[0]
    struct.pack_into('<I', img, o + 8, qpf_rva + len(qpf) - text[1])
    sites = []
    for fn, target in ((b'QueryPerformanceCounter', stub_rva), (b'QueryPerformanceFrequency', qpf_rva)):
        pat = bytes([0xFF, 0x15]) + struct.pack('<I', iat(img, pe, secs, b'KERNEL32.dll', fn))
        i = text[3] - 1
        while True:
            i = img.find(pat, i + 1, text[3] + text[2])
            if i < 0:
                break
            rva = i - text[3] + text[1]
            img[i:i + 6] = bytes([0xE8]) + struct.pack('<i', target - (rva + 5)) + b'\x90'
            sites.append(rva + 2)
            # the slot's reloc is at +2, which now holds part of the rel32
    assert sites, 'no call sites'
    ro = struct.unpack_from('<I', img, pe + 24 + 136)[0]
    rs = struct.unpack_from('<I', img, pe + 24 + 140)[0]
    o, end = r2o(secs, ro), r2o(secs, ro) + rs
    off = 0
    while o < end:
        page, size = struct.unpack_from('<II', img, o)
        if not size:
            break
        for k in range((size - 8) // 2):
            e = struct.unpack_from('<H', img, o + 8 + k * 2)[0]
            if page + (e & 0xfff) in sites and e >> 12:
                struct.pack_into('<H', img, o + 8 + k * 2, e & 0xfff)
                off += 1
        o += size
    assert off == len(sites), 'relocs %d sites %d' % (off, len(sites))
    open(dst, 'wb').write(img)
    print('inertia: %d sites on the virtual clock' % len(sites))


if __name__ == '__main__':
    main()
