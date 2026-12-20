#include "formats/compression.h"

#include "objects/behaviour.h"

#include <cstring>

namespace bloomoo::formats {

// FUN_1012eb40 (lzo1x_decompress, the fast one without checks), called from
// CLZWCompression2::decompress 0x100056a5. labels follow the decompile. the dll trusts the
// stream; here every read past the input or back reference before the output start stops with
// false instead of reading heap garbage
bool lzo1xDecompress(const uint8_t* in, size_t inLen, std::vector<uint8_t>& out, size_t* consumed) {
    const uint8_t* ip = in;
    const uint8_t* ipEnd = in + inLen;
    size_t t = 0, m = 0;  // m: back reference start in out
    out.clear();

    auto need = [&](size_t n) { return (size_t)(ipEnd - ip) >= n; };
    auto lit = [&](size_t n) -> bool {
        if (!need(n)) return false;
        out.insert(out.end(), ip, ip + n);
        ip += n;
        return true;
    };
    // byte by byte, overlapping copies repeat the pattern like the dll's forward copies
    auto copy = [&](size_t n) {
        for (size_t i = 0; i < n; i++) out.push_back(out[m + i]);
    };
    auto back = [&](size_t dist) -> bool {
        if (dist > out.size()) return false;
        m = out.size() - dist;
        return true;
    };
    // run of zero bytes adds 255 each, then base + the first nonzero byte
    auto longLen = [&](size_t base) -> bool {
        size_t add = 0;
        for (;;) {
            if (!need(1)) return false;
            if (*ip != 0) break;
            add += 0xff;
            ip++;
        }
        t = add + base + *ip++;
        return true;
    };

    if (!need(1)) return false;
    if (*ip < 0x12) goto LAB_1012eb8c;
    t = (size_t)*ip++ - 0x11;
    if (t < 4) goto LAB_1012ec60;
    if (!lit(t)) return false;
LAB_1012ec06:
    // first literal run done: a short match 0x801 back
    if (!need(1)) return false;
    t = *ip++;
    if (t > 0xf) goto LAB_1012ec75;
    if (!need(1)) return false;
    if (!back(0x801 + (t >> 2) + ((size_t)*ip++ << 2))) return false;
    copy(3);
LAB_1012ec4a:
    t = ip[-2] & 3;
    if (t != 0) goto LAB_1012ec60;
LAB_1012eb8c:
    if (!need(1)) return false;
    t = *ip++;
    if (t >= 0x10) goto LAB_1012ec75;
    // literal run of t + 3
    if (t == 0 && !longLen(0xf)) return false;
    if (!lit(t + 3)) return false;
    goto LAB_1012ec06;
LAB_1012ec60:
    // 1..3 literals trailing a match
    if (!lit(t)) return false;
    if (!need(1)) return false;
    t = *ip++;
LAB_1012ec75:
    if (t > 0x3f) {
        // m2: 3..8 bytes, up to 0x800 back
        if (!need(1)) return false;
        if (!back(1 + ((t >> 2) & 7) + ((size_t)*ip++ << 3))) return false;
        copy((t >> 5) + 1);
        goto LAB_1012ec4a;
    }
    if (t < 0x20) {
        if (t < 0x10) {
            // LAB_1012eda4: 2 bytes, up to 0x400 back
            if (!need(1)) return false;
            if (!back(1 + (t >> 2) + ((size_t)*ip++ << 2))) return false;
            copy(2);
            goto LAB_1012ec4a;
        }
        // m4: 0x4000.. back, distance 0 is the end of the stream
        size_t hi = (t & 8) << 11;
        t &= 7;
        if (t == 0 && !longLen(7)) return false;
        if (!need(2)) return false;
        size_t dist = hi + ((size_t)(ip[0] | (ip[1] << 8)) >> 2);
        ip += 2;
        if (dist == 0) {
            if (consumed) *consumed = (size_t)(ip - in);
            return true;
        }
        if (!back(dist + 0x4000)) return false;
    } else {
        // m3: up to 0x4000 back
        t &= 0x1f;
        if (t == 0 && !longLen(0x1f)) return false;
        if (!need(2)) return false;
        size_t dist = 1 + ((size_t)(ip[0] | (ip[1] << 8)) >> 2);
        ip += 2;
        if (!back(dist)) return false;
    }
    // the dll copies dwords when t >= 6 and the distance is >= 4, same bytes either way
    copy(t + 2);
    goto LAB_1012ec4a;
}

static uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// CLZWCompression2::decompress 0x100056a5: [0] out size, [1] packed size, stream at +8.
// the out buffer is new[] and never cleared, what the stream does not write stays garbage;
// here it is zero
std::vector<uint8_t> lzoBlockDecompress(const uint8_t* in, size_t inLen) {
    std::vector<uint8_t> out;
    if (inLen < 8) return out;
    uint32_t outSize = rd32(in);
    uint32_t cSize = rd32(in + 4);
    if (cSize > inLen - 8) cSize = (uint32_t)(inLen - 8);
    out.reserve(outSize);
    lzo1xDecompress(in + 8, cSize, out);
    out.resize(outSize);
    return out;
}

// CRLECompression::__decompress 0x10004f07. the dll ignores the input length (param 2) and
// runs records until it has written exactly outBytes or more (out buffer is outBytes*10).
// a record that would read past the input ends it here, the dll reads on into the heap
std::vector<uint8_t> rleDecompress16(const uint8_t* in, size_t inLen, size_t outBytes) {
    std::vector<uint8_t> out;
    out.reserve(outBytes);
    size_t i = 0;
    do {
        if (i >= inLen) break;
        uint8_t c = in[i++];
        if ((c & 0x80) == 0) {
            for (unsigned k = c; k != 0; k--) {
                if (i + 2 > inLen) goto done;
                out.push_back(in[i]);
                out.push_back(in[i + 1]);
                i += 2;
            }
        } else {
            if (i + 2 > inLen) break;
            uint8_t a = in[i], b = in[i + 1];
            i += 2;
            for (unsigned k = c & 0x7f; k != 0; k--) {
                out.push_back(a);
                out.push_back(b);
            }
        }
    } while (out.size() <= outBytes && out.size() != outBytes);
done:
    out.resize(outBytes);
    return out;
}

// CRLECompression::__decompresschar 0x10005650, same loop with bytes. the out buffer is
// exactly outBytes, a last run that overshoots writes past it in the dll; cut here
std::vector<uint8_t> rleDecompress8(const uint8_t* in, size_t inLen, size_t outBytes) {
    std::vector<uint8_t> out;
    out.reserve(outBytes);
    size_t i = 0;
    do {
        if (i >= inLen) break;
        uint8_t c = in[i++];
        if ((c & 0x80) == 0) {
            for (unsigned k = c; k != 0; k--) {
                if (i >= inLen) goto done;
                out.push_back(in[i++]);
            }
        } else {
            if (i >= inLen) break;
            uint8_t v = in[i++];
            for (unsigned k = c & 0x7f; k != 0; k--) out.push_back(v);
        }
    } while (out.size() <= outBytes && out.size() != outBytes);
done:
    out.resize(outBytes);
    return out;
}

// CLZWCompression::decompress N 0x100fa300: the stream starts with u32 out size (+0x10), a u32
// the decoder does not read and u32 the code count; the out buffer is new[out size], the
// decompress argument is not used. __decompress N 0x100fa0c0 (lst): variable width codes from 9
// to 16 bits read low bit first as an unaligned dword at the byte pointer, 0x100 clears (the next
// code is a literal and makes no entry), codes below 0x100 are literals, the next free code
// starts at 0x101, a known code is unwound through the table (u32: prefix << 16 | last byte) onto
// a stack that grows down, a code at or past the next free one is the previous string plus the
// first byte of the previous string (the last entry's byte). after each code but a clear's
// literal an entry (previous << 16 | first byte) is added while there is room below 0x10000, then
// the width grows when the next free code has a bit above the mask, up to 16. both the table
// (0x103cd9d0, 0x10000 entries, zeroed on each call) and the stack (down from 0x1040e1d8) are
// globals that touch: past 0x808 bytes the stack runs over the table's top entries, and so it
// does here
namespace {
uint8_t g_lzwMem[0x40808];
uint32_t lzwEntry(uint32_t i) {
    const uint8_t* p = g_lzwMem + (size_t)i * 4;
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
void lzwSetEntry(uint32_t i, uint32_t v) {
    uint8_t* p = g_lzwMem + (size_t)i * 4;
    for (int k = 0; k < 4; k++) p[k] = (uint8_t)(v >> (8 * k));
}
}

std::vector<uint8_t> lzwDecompress(const uint8_t* in, size_t inLen) {
    auto rd = [&](size_t i) -> uint32_t {
        uint32_t v = 0;
        for (int k = 0; k < 4; k++)
            if (i + (size_t)k < inLen) v |= (uint32_t)in[i + (size_t)k] << (8 * k);
        return v;
    };
    uint32_t outSize = rd(0);
    int32_t count = (int32_t)rd(8);
    std::vector<uint8_t> out(outSize);
    bool over = false;
    size_t edi = 0;
    auto put = [&](uint8_t b) {
        if (edi < out.size()) out[edi] = b;
        else over = true;
        edi++;
    };
    long esi = 0;
    auto push = [&](uint8_t b) -> bool {
        esi--;
        if (esi < -(long)sizeof(g_lzwMem)) return false;
        g_lzwMem[sizeof(g_lzwMem) + esi] = b;
        return true;
    };
    std::memset(g_lzwMem, 0, 0x40000);
    size_t ip = 12;
    uint32_t mask = 0x1ff, notMask = 0xfffffe00u, next = 0x101, prev = 0, cur = 0, ebx = 0;
    unsigned cl = 0, ch = 9;
    auto read = [&]() {
        uint32_t c = (rd(ip) >> cl) & mask;
        cl += ch;
        ip += cl >> 3;
        cl &= 7;
        return c;
    };
    bool add = false;
    for (;;) {
        if (add) {
            if (next < 0x10000) {
                lzwSetEntry(next, ((prev & 0xffff) << 16) | (ebx & 0xffff));
                next++;
            }
            prev = cur;
            if (ch < 16 && (notMask & next) != 0) {
                ch++;
                mask = mask * 2 + 1;
                notMask = ~mask;
            }
        }
        add = true;
        if (--count < 0) break;
        ebx = read();
        if (ebx > 0x100) {
            bool ok = true;
            if (ebx >= next) {
                cur = ebx;
                ok = push((uint8_t)lzwEntry(next - 1));
                ebx = prev;
            } else {
                cur = ebx;
                ebx = lzwEntry(ebx);
                ok = push((uint8_t)ebx);
                ebx >>= 16;
            }
            while (ok && ebx > 0x100) {
                ebx = lzwEntry(ebx);
                ok = push((uint8_t)ebx);
                ebx >>= 16;
            }
            if (ok) ok = push((uint8_t)ebx);
            if (!ok) {
                // the stack has left the globals
                if (objects::strictMode()) objects::strictCrash("CLZWCompression::__decompress 0x100fa0c0 (stack)");
                break;
            }
            while (esi < 0) put(g_lzwMem[sizeof(g_lzwMem) + esi++]);
            continue;
        }
        if (ebx == 0x100) {
            mask = 0x1ff;
            notMask = 0xfffffe00u;
            ch = 9;
            next = 0x101;
            if (--count < 0) break;
            ebx = read();
            prev = ebx;
            put((uint8_t)ebx);
            add = false;
            continue;
        }
        cur = ebx;
        put((uint8_t)ebx);
    }
    // writes past new[out size] land in the heap
    if (over && objects::strictMode()) objects::strictCrash("CLZWCompression::__decompress 0x100fa0c0 (out)");
    return out;
}

// CRLECompression::__compress N 0x100f48e0 / W 0x100f4960 (the same): into a new[bytes * 2], then
// copied to a new[] of the size written. a unit equal to the next one (or a literal of 0x7f
// waiting) starts a run: the literal is written (count, units), the run counted from 2 (1 at
// the last unit) while the units after it equal this one, below 0x7f; a run below 4 goes out as
// a literal of its units, else count | 0x80 and the unit. a run started by the full literal
// counts its second unit even when it differs (a run of 4 or more then repeats the first one
// over it). the last unit is compared with the 2 bytes past the buffer, whatever the heap has
// there: taken as different here (the decoded pixels are the same either way)
std::vector<uint8_t> rleCompress16(const std::vector<uint8_t>& in, int bytes, bool lastRunOne) {
    std::vector<uint8_t> out;
    auto unit = [&](int off) -> int {
        if (off < 0 || off + 2 > (int)in.size() || off + 2 > bytes) return -1;
        return in[(size_t)off] | (in[(size_t)off + 1] << 8);
    };
    auto copy = [&](int off, int n) {
        for (int k = 0; k < n; k++) out.push_back(off + k < (int)in.size() ? in[(size_t)(off + k)] : 0);
    };
    int idx = 0, lit = -1;
    unsigned litN = 0;
    if (0 < bytes) {
        do {
            int off = idx * 2;
            int s = unit(off);
            if (bytes <= off) {
                // never with the loop's test (idx * 2 below bytes)
                if (litN == 0) {
                    lit = off;
                    litN = 1;
                }
                // the count goes to the write position, which the next write takes again
            }
            int next = unit(off + 2);
            if ((s >= 0 && s == next) || 0x7e < litN) {
                int run = 2;
                if (lastRunOne && off == bytes - 2) run = 1;
                if (litN != 0) {
                    out.push_back((uint8_t)litN);
                    copy(lit, (int)litN * 2);
                    litN = 0;
                    lit = -1;
                }
                int j = (idx + run) * 2;
                for (; j < bytes && unit(j) == s && run < 0x7f; run++) j += 2;
                if (run < 4) {
                    out.push_back((uint8_t)run);
                    copy(off, run * 2);
                } else {
                    out.push_back((uint8_t)(run | 0x80));
                    out.push_back((uint8_t)s);
                    out.push_back((uint8_t)(s >> 8));
                }
                idx += run;
            } else {
                if (litN == 0) lit = off;
                litN = (litN + 1) & 0xff;
                idx++;
            }
        } while (idx * 2 < bytes);
        if (litN != 0) {
            out.push_back((uint8_t)litN);
            copy(lit, (int)litN * 2);
        }
    }
    return out;
}

// CRLECompression::__compresschar N 0x100f4b10 / W 0x100f4b90: the same over bytes, a run is
// count | 0x80 and the byte; the last byte is compared with the one past the buffer (taken as
// different here)
std::vector<uint8_t> rleCompress8(const std::vector<uint8_t>& in, int n, bool lastRunOne) { return rleCompress8(in, n, lastRunOne, -1); }

std::vector<uint8_t> rleCompress8(const std::vector<uint8_t>& in, int n, bool lastRunOne, int past) {
    std::vector<uint8_t> out;
    auto at = [&](int i) -> int {
        if (i == n && i <= (int)in.size()) return past;
        if (i < 0 || i >= (int)in.size() || i >= n) return -1;
        return in[(size_t)i];
    };
    auto copy = [&](int off, int k) {
        for (int i = 0; i < k; i++) out.push_back(off + i < (int)in.size() ? in[(size_t)(off + i)] : 0);
    };
    int i = 0, lit = -1;
    unsigned litN = 0;
    if (0 < n) {
        do {
            int c = at(i);
            if (n <= i) {
                // never with the loop's test
                if (litN == 0) {
                    litN = 1;
                    lit = i;
                }
                // the count goes to the write position, which the next write takes again
            }
            int next = at(i + 1);
            if ((c >= 0 && c == next) || 0x7e < litN) {
                int run = 2;
                if (lastRunOne && i == n - 1) run = 1;
                if (litN != 0) {
                    out.push_back((uint8_t)litN);
                    copy(lit, (int)litN);
                    litN = 0;
                    lit = -1;
                }
                int j = run + i;
                for (; j < n && at(j) == c && run < 0x7f; run++) j++;
                if (run < 4) {
                    out.push_back((uint8_t)run);
                    copy(i, run);
                } else {
                    out.push_back((uint8_t)(run | 0x80));
                    out.push_back((uint8_t)c);
                }
                i += run;
            } else {
                if (litN == 0) lit = i;
                litN = (litN + 1) & 0xff;
                i++;
            }
        } while (i < n);
        if (litN != 0) {
            out.push_back((uint8_t)litN);
            copy(lit, (int)litN);
        }
    }
    return out;
}

}
