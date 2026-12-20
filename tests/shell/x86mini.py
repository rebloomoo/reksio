"""a small 32 bit x86 interpreter for the code patch_dll.py emits, for tests without wine: the
integer instructions it uses, ZF SF CF, one flat memory. an address in `imports` is a python
function: a call or jump there runs it with the cpu (it returns the address to go on at, after
taking its own arguments off the stack)

usage: from x86mini import Cpu (a module of tests/shell/winetrace_fast_test.py; run alone it only
prints this)

  -h, --help  this text
"""
import struct
import sys

REGS = ['eax', 'ecx', 'edx', 'ebx', 'esp', 'ebp', 'esi', 'edi']
STOP = 0xfffffff0


class Cpu:
    def __init__(self, base, size):
        self.base = base
        self.mem = bytearray(size)
        self.r = dict.fromkeys(REGS, 0)
        self.r['esp'] = base + size - 64
        self.zf = self.sf = self.cf = False
        self.imports = {}
        self.steps = 0

    # memory
    def rd(self, va, n=4):
        o = va - self.base
        assert 0 <= o and o + n <= len(self.mem), hex(va)
        return int.from_bytes(self.mem[o:o + n], 'little')

    def wr(self, va, v, n=4):
        o = va - self.base
        assert 0 <= o and o + n <= len(self.mem), hex(va)
        self.mem[o:o + n] = (v & ((1 << 8 * n) - 1)).to_bytes(n, 'little')

    def load(self, va, data):
        self.mem[va - self.base:va - self.base + len(data)] = data

    def push(self, v):
        self.r['esp'] = (self.r['esp'] - 4) & 0xffffffff
        self.wr(self.r['esp'], v)

    def pop(self):
        v = self.rd(self.r['esp'])
        self.r['esp'] = (self.r['esp'] + 4) & 0xffffffff
        return v

    def arg(self, i):
        # for an import: the i-th stack argument (0 the first), the return address at [esp]
        return self.rd(self.r['esp'] + 4 + 4 * i)

    def ret(self, nargs, value=None):
        # an import's stdcall return: the address to go on at
        if value is not None:
            self.r['eax'] = value & 0xffffffff
        a = self.pop()
        self.r['esp'] += 4 * nargs
        return a

    # registers by number and size
    def reg(self, n, size=4):
        if size == 4:
            return self.r[REGS[n]]
        v = self.r[REGS[n & 3]]
        return (v >> 8) & 0xff if n & 4 else v & 0xff

    def setreg(self, n, v, size=4):
        if size == 4:
            self.r[REGS[n]] = v & 0xffffffff
        else:
            k = REGS[n & 3]
            if n & 4:
                self.r[k] = (self.r[k] & ~0xff00) | ((v & 0xff) << 8)
            else:
                self.r[k] = (self.r[k] & ~0xff) | (v & 0xff)

    def flags(self, v, size=4, cf=False):
        m = (1 << 8 * size) - 1
        v &= m
        self.zf, self.sf, self.cf = v == 0, bool(v >> (8 * size - 1)), cf
        return v

    def modrm(self, ip):
        # -> (reg field, ('r', n) or ('m', address), length)
        b = self.rd(ip, 1)
        mod, reg, rm = b >> 6, (b >> 3) & 7, b & 7
        n = 1
        if mod == 3:
            return reg, ('r', rm), n
        if rm == 4:
            sib = self.rd(ip + 1, 1)
            n += 1
            ss, idx, bas = sib >> 6, (sib >> 3) & 7, sib & 7
            addr = 0 if (bas == 5 and mod == 0) else self.reg(bas)
            if idx != 4:
                addr += self.reg(idx) << ss
            if bas == 5 and mod == 0:
                addr += struct.unpack_from('<i', self.mem, ip + n - self.base)[0]
                n += 4
        elif rm == 5 and mod == 0:
            addr = self.rd(ip + 1)
            return reg, ('m', addr), 5
        else:
            addr = self.reg(rm)
        if mod == 1:
            addr += struct.unpack_from('<b', self.mem, ip + n - self.base)[0]
            n += 1
        elif mod == 2:
            addr += struct.unpack_from('<i', self.mem, ip + n - self.base)[0]
            n += 4
        return reg, ('m', addr & 0xffffffff), n

    def get(self, op, size=4):
        return self.reg(op[1], size) if op[0] == 'r' else self.rd(op[1], size)

    def put(self, op, v, size=4):
        if op[0] == 'r':
            self.setreg(op[1], v, size)
        else:
            self.wr(op[1], v, size)

    def alu(self, k, a, b, size=4):
        # 0 add, 1 or, 4 and, 5 sub, 6 xor, 7 cmp -> (result, store)
        m = (1 << 8 * size) - 1
        if k == 0:
            return self.flags(a + b, size, a + b > m), True
        if k == 1:
            return self.flags(a | b, size), True
        if k == 4:
            return self.flags(a & b, size), True
        if k in (5, 7):
            return self.flags(a - b, size, a < b), k == 5
        if k == 6:
            return self.flags(a ^ b, size), True
        raise AssertionError('alu %d' % k)

    def cond(self, c):
        t = {0x2: self.cf, 0x3: not self.cf, 0x4: self.zf, 0x5: not self.zf, 0x6: self.cf or self.zf,
             0x7: not (self.cf or self.zf), 0x8: self.sf, 0x9: not self.sf}
        assert c in t, 'condition %x' % c
        return t[c]

    def run(self, ip, limit=10 ** 7):
        self.push(STOP)
        while ip != STOP:
            self.steps += 1
            assert self.steps < limit, 'runaway'
            if ip in self.imports:
                ip = self.imports[ip](self)
                continue
            ip = self.step(ip)

    def s8(self, va):
        return struct.unpack_from('<b', self.mem, va - self.base)[0]

    def s32(self, va):
        return struct.unpack_from('<i', self.mem, va - self.base)[0]

    def step(self, ip):
        op = self.rd(ip, 1)
        r = self.r
        if op == 0x0F:
            op2 = self.rd(ip + 1, 1)
            if 0x80 <= op2 <= 0x8F:
                return ip + 6 + (self.s32(ip + 2) if self.cond(op2 - 0x80) else 0)
            if op2 == 0xB7:
                reg, m, n = self.modrm(ip + 2)
                self.setreg(reg, self.get(m, 2) if m[0] == 'm' else self.reg(m[1]) & 0xffff)
                return ip + 2 + n
            raise AssertionError('0f %02x at %#x' % (op2, ip))
        if op in (0x01, 0x03, 0x09, 0x0B, 0x21, 0x23, 0x29, 0x2B, 0x31, 0x33, 0x39, 0x3B):
            k = op >> 3
            reg, m, n = self.modrm(ip + 1)
            if op & 2:
                v, st = self.alu(k, self.reg(reg), self.get(m))
                if st:
                    self.setreg(reg, v)
            else:
                v, st = self.alu(k, self.get(m), self.reg(reg))
                if st:
                    self.put(m, v)
            return ip + 1 + n
        if 0x40 <= op <= 0x47:
            self.setreg(op - 0x40, self.flags(self.reg(op - 0x40) + 1, 4, self.cf))
            return ip + 1
        if 0x48 <= op <= 0x4F:
            self.setreg(op - 0x48, self.flags(self.reg(op - 0x48) - 1, 4, self.cf))
            return ip + 1
        if 0x50 <= op <= 0x57:
            self.push(self.reg(op - 0x50))
            return ip + 1
        if 0x58 <= op <= 0x5F:
            self.setreg(op - 0x58, self.pop())
            return ip + 1
        if op == 0x60:
            sp = r['esp']
            for k in REGS:
                self.push(sp if k == 'esp' else r[k])
            return ip + 1
        if op == 0x61:
            for k in reversed(REGS):
                v = self.pop()
                if k != 'esp':
                    r[k] = v
            return ip + 1
        if op == 0x68:
            self.push(self.rd(ip + 1))
            return ip + 5
        if op == 0x6A:
            self.push(self.s8(ip + 1) & 0xffffffff)
            return ip + 2
        if 0x70 <= op <= 0x7F:
            return ip + 2 + (self.s8(ip + 1) if self.cond(op - 0x70) else 0)
        if op in (0x80, 0x81, 0x83):
            reg, m, n = self.modrm(ip + 1)
            size = 1 if op == 0x80 else 4
            if op == 0x81:
                imm, k = self.rd(ip + 1 + n), 4
            elif op == 0x83:
                imm, k = self.s8(ip + 1 + n) & 0xffffffff, 1
            else:
                imm, k = self.rd(ip + 1 + n, 1), 1
            v, st = self.alu(reg, self.get(m, size), imm, size)
            if st:
                self.put(m, v, size)
            return ip + 1 + n + k
        if op == 0x84 or op == 0x85:
            size = 1 if op == 0x84 else 4
            reg, m, n = self.modrm(ip + 1)
            self.flags(self.get(m, size) & self.reg(reg, size), size)
            return ip + 1 + n
        if op == 0x87:
            reg, m, n = self.modrm(ip + 1)
            a, b = self.get(m), self.reg(reg)
            self.put(m, b)
            self.setreg(reg, a)
            return ip + 1 + n
        if op in (0x88, 0x89, 0x8A, 0x8B):
            size = 1 if op in (0x88, 0x8A) else 4
            reg, m, n = self.modrm(ip + 1)
            if op & 2:
                self.setreg(reg, self.get(m, size), size)
            else:
                self.put(m, self.reg(reg, size), size)
            return ip + 1 + n
        if op == 0x8D:
            reg, m, n = self.modrm(ip + 1)
            self.setreg(reg, m[1])
            return ip + 1 + n
        if op == 0x8F:
            reg, m, n = self.modrm(ip + 1)
            v = self.pop()
            self.put(m, v)
            return ip + 1 + n
        if op == 0x90:
            return ip + 1
        if op == 0x9C:
            self.push(int(self.cf) | int(self.zf) << 6 | int(self.sf) << 7)
            return ip + 1
        if op == 0x9D:
            v = self.pop()
            self.cf, self.zf, self.sf = bool(v & 1), bool(v & 64), bool(v & 128)
            return ip + 1
        if op == 0xA1:
            r['eax'] = self.rd(self.rd(ip + 1))
            return ip + 5
        if op == 0xA3:
            self.wr(self.rd(ip + 1), r['eax'])
            return ip + 5
        if op == 0xAA:
            self.wr(r['edi'], r['eax'], 1)
            r['edi'] += 1
            return ip + 1
        if op == 0xAC:
            self.setreg(0, self.rd(r['esi'], 1), 1)
            r['esi'] += 1
            return ip + 1
        if 0xB8 <= op <= 0xBF:
            self.setreg(op - 0xB8, self.rd(ip + 1))
            return ip + 5
        if op == 0xC1:
            reg, m, n = self.modrm(ip + 1)
            c = self.rd(ip + 1 + n, 1) & 31
            v = self.get(m)
            if reg == 0:
                v = ((v << c) | (v >> (32 - c))) & 0xffffffff
            elif reg == 4:
                v = self.flags(v << c)
            elif reg == 5:
                v = self.flags(v >> c)
            else:
                raise AssertionError('c1 /%d' % reg)
            self.put(m, v)
            return ip + 2 + n
        if op == 0xC2:
            a = self.pop()
            r['esp'] += self.rd(ip + 1, 2)
            return a
        if op == 0xC3:
            return self.pop()
        if op in (0xC6, 0xC7):
            size = 1 if op == 0xC6 else 4
            reg, m, n = self.modrm(ip + 1)
            self.put(m, self.rd(ip + 1 + n, size), size)
            return ip + 1 + n + size
        if op == 0xCC:
            raise AssertionError('int3 at %#x' % ip)
        if op == 0xE2:
            r['ecx'] = (r['ecx'] - 1) & 0xffffffff
            return ip + 2 + (self.s8(ip + 1) if r['ecx'] else 0)
        if op == 0xE8:
            self.push(ip + 5)
            return ip + 5 + self.s32(ip + 1)
        if op == 0xE9:
            return ip + 5 + self.s32(ip + 1)
        if op == 0xEB:
            return ip + 2 + self.s8(ip + 1)
        if op == 0xF3 and self.rd(ip + 1, 1) == 0xA4:
            while r['ecx']:
                self.wr(r['edi'], self.rd(r['esi'], 1), 1)
                r['esi'] += 1; r['edi'] += 1; r['ecx'] -= 1
            return ip + 2
        if op in (0xF6, 0xF7):
            size = 1 if op == 0xF6 else 4
            reg, m, n = self.modrm(ip + 1)
            if reg == 0:
                self.flags(self.get(m, size) & self.rd(ip + 1 + n, size), size)
                return ip + 1 + n + size
            assert size == 4, 'f6 /%d' % reg
            v = self.get(m)
            if reg == 4:
                p = r['eax'] * v
                r['eax'], r['edx'] = p & 0xffffffff, p >> 32
            elif reg == 6:
                num = (r['edx'] << 32) | r['eax']
                assert v and num // v < 1 << 32, 'divide error at %#x' % ip
                r['eax'], r['edx'] = num // v, num % v
            else:
                raise AssertionError('f7 /%d' % reg)
            return ip + 1 + n
        if op == 0xFF:
            reg, m, n = self.modrm(ip + 1)
            if reg in (0, 1):
                self.put(m, self.flags(self.get(m) + (1 if reg == 0 else -1), 4, self.cf))
                return ip + 1 + n
            if reg == 2:
                self.push(ip + 1 + n)
                return self.get(m)
            if reg == 4:
                return self.get(m)
            if reg == 6:
                self.push(self.get(m))
                return ip + 1 + n
        if op == 0xF0:  # lock: one thread here
            return self.step(ip + 1)
        raise AssertionError('no %02x at %#x' % (op, ip))


if __name__ == '__main__':
    print(__doc__.strip())
    sys.exit(0)
