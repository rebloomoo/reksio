// the compressing side of CLZWCompression and CLZWCompression2 (formats/compression.h): ported from
// the listings, the lzo1x compressor too (the dll's embedded copy, read from its own code)
#include "formats/compression.h"

#include "objects/behaviour.h"

#include <algorithm>
#include <cstring>

namespace bloomoo::formats {

namespace {

void stop(const char* what) {
    if (objects::strictMode()) objects::strictCrash(what);
}

// the output with the bytes and how many of them the dll's buffer holds; a write past it is the heap's
struct Out {
    std::vector<uint8_t> b;
    size_t op = 0;
    void put(uint8_t v) {
        if (op >= b.size()) b.resize(op + 1, 0);
        b[op++] = v;
    }
    void orAt(long at, uint8_t v) {
        if (at < 0) {
            stop("lzo1x compress 0x1012ea30 (op[-2] before the output)");
            return;
        }
        if ((size_t)at >= b.size()) b.resize((size_t)at + 1, 0);
        b[(size_t)at] |= v;
    }
};

// a literal run's length: t <= 0x12 one byte t - 3; else 0, (t - 0x12 - 0x100) / 0xff + 1 zero
// bytes when t - 0x12 > 0xff (memset), then the rest after 0xff for each
void literalLength(Out& o, uint32_t t) {
    if (t <= 0x12) {
        o.put((uint8_t)(t - 3));
        return;
    }
    uint32_t tt = t - 0x12;
    o.put(0);
    if (tt > 0xff) {
        uint32_t n = (tt - 0x100) / 0xff + 1;
        for (uint32_t k = 0; k < n; k++) o.put(0);
        tt -= 0xff * n;
    }
    o.put((uint8_t)tt);
}

// riwc 0x100ebf60 / 0x100ec110 (CLZWCompression2::compress 0x10038610) are a debug build of the same code
// lzo1x compress, the inner loop N 0x1012e6c0 / W 0x1012ef60: in, in_len (EAX), out,
// &out_len, the 256 KB work memory the caller left on its stack. a dictionary slot holds a pointer
// into the input; the work memory is not cleared, so a slot is whatever the stack held: the port
// starts every slot below the input (the -1 here), which the JC at 0x1012e71f skips; a stale
// pointer from an earlier call into the same input could give other (still decodable) codes.
// returns the literals left at the end (in_end - ii)
uint32_t lzoInner(const uint8_t* in, uint32_t inLen, Out& o) {
    std::vector<int64_t> dict(0x10000, -1);
    const int64_t inEnd = inLen;
    int64_t ip = 4, ii = 0;
    for (;;) {
        uint32_t dv = ((((uint32_t)in[ip + 3] << 6 ^ in[ip + 2]) << 5 ^ in[ip + 1]) << 5) ^ in[ip];
        uint32_t h = ((dv + (dv << 5)) >> 5) & 0x3fff;
        size_t slot = h;
        int64_t mpos = dict[slot];
        uint32_t moff, moff1;
        if (mpos < 0) goto literal;
        moff = (uint32_t)(ip - mpos);
        moff1 = moff - 1;
        if (moff1 > 0xbffe) goto literal;
        if (moff > 0x800 && in[mpos + 3] != in[ip + 3]) {
            slot = (h & 0x7ff) ^ 0x201f;
            mpos = dict[slot];
            if (mpos < 0) goto literal;
            moff = (uint32_t)(ip - mpos);
            moff1 = moff - 1;
            if (moff1 > 0xbffe) goto literal;
            if (moff > 0x800 && in[mpos + 3] != in[ip + 3]) goto literal;
        }
        if (in[mpos] != in[ip] || in[mpos + 1] != in[ip + 1] || in[mpos + 2] != in[ip + 2]) goto literal;
        {
            dict[slot] = ip;
            uint32_t t = (uint32_t)(ip - ii);
            if (t != 0) {
                if (t <= 3)
                    o.orAt((long)o.op - 2, (uint8_t)t);
                else
                    literalLength(o, t);
                for (uint32_t k = 0; k < t; k++) o.put(in[ii++]);
            }
            // the match: m_pos[3] against ip[3], then up to m_pos[8]; ip ends one past a mismatch
            const int64_t start = ip;
            ip += 4;
            bool all = in[mpos + 3] == in[start + 3];
            for (int k = 4; all && k <= 8; k++) {
                all = in[mpos + k] == in[ip];
                ip++;
            }
            uint32_t edx;
            if (all) {
                int64_t mp = mpos + 9;
                while (ip < inEnd && in[mp] == in[ip]) {
                    ip++;
                    mp++;
                }
                uint32_t mlen = (uint32_t)(ip - ii);
                uint32_t big;
                uint32_t off;
                if (moff <= 0x4000) {
                    off = moff1;
                    if (mlen <= 0x21) {
                        o.b.resize(std::max(o.b.size(), o.op + 1), 0);
                        o.b[o.op] = (uint8_t)(((uint8_t)mlen - 2) | 0x20);
                        edx = off;
                        goto tail;
                    }
                    big = mlen - 0x21;
                    o.b.resize(std::max(o.b.size(), o.op + 1), 0);
                    o.b[o.op] = 0x20;
                } else {
                    off = moff - 0x4000;
                    uint8_t hi = (uint8_t)((off >> 11) & 8);
                    if (mlen <= 9) {
                        o.b.resize(std::max(o.b.size(), o.op + 1), 0);
                        o.b[o.op] = (uint8_t)(hi | ((uint8_t)mlen - 2) | 0x10);
                        edx = off;
                        goto tail;
                    }
                    big = mlen - 9;
                    o.b.resize(std::max(o.b.size(), o.op + 1), 0);
                    o.b[o.op] = (uint8_t)(hi | 0x10);
                }
                o.op++;
                if (big > 0xff) {
                    uint32_t n = (big - 0x100) / 0xff + 1;
                    for (uint32_t k = 0; k < n; k++) o.put(0);
                    big -= 0xff * n;
                }
                o.b.resize(std::max(o.b.size(), o.op + 1), 0);
                o.b[o.op] = (uint8_t)big;
                edx = off;
                goto tail;
            }
            ip -= 1;
            {
                uint8_t mlen = (uint8_t)(ip - ii);
                if (moff <= 0x800) {
                    o.put((uint8_t)(((uint8_t)((mlen - 1) << 3) | (moff1 & 7)) << 2));
                    o.put((uint8_t)(moff1 >> 3));
                    ii = ip;
                    goto next;
                }
                uint8_t al = (uint8_t)(mlen - 2);
                o.b.resize(std::max(o.b.size(), o.op + 1), 0);
                if (moff <= 0x4000) {
                    o.b[o.op] = (uint8_t)(al | 0x20);
                    edx = moff1;
                } else {
                    edx = moff - 0x4000;
                    o.b[o.op] = (uint8_t)(((edx >> 11) & 8) | al | 0x10);
                }
            }
        tail:
            o.op++;
            o.put((uint8_t)(edx << 2));
            o.put((uint8_t)(edx >> 6));
            ii = ip;
            goto next;
        }
    literal:
        dict[slot] = ip;
        ip++;
    next:
        if (!(ip < inEnd - 13)) break;
    }
    return (uint32_t)(inEnd - ii);
}

}  // namespace

uint32_t lzo1xCompress(const uint8_t* in, uint32_t inLen, std::vector<uint8_t>& out) {
    Out o;
    uint32_t t = inLen;
    if (inLen > 0xd) t = lzoInner(in, inLen, o);
    if (t != 0) {
        uint32_t ii = inLen - t;
        if (o.op == 0 && t <= 0xee)
            o.put((uint8_t)(t + 0x11));
        else if (t <= 3)
            o.orAt((long)o.op - 2, (uint8_t)t);
        else
            literalLength(o, t);
        for (uint32_t k = 0; k < t; k++) o.put(in[ii + k]);
    }
    o.put(0x11);
    o.put(0);
    o.put(0);
    o.b.resize(o.op);
    out = std::move(o.b);
    return (uint32_t)out.size();
}

Compressed lzoCompress(const uint8_t* data, uint32_t size) {
    Compressed r;
    std::vector<uint8_t> packed;
    // new[](size * 2): the output buffer; lzo1x returns 0 always
    uint32_t n = lzo1xCompress(data, size, packed);
    if ((uint64_t)n > (uint64_t)size * 2) {
        r.overrun = true;
        stop("CLZWCompression2::compress 0x100fa380 (lzo1x writes past new[](size * 2))");
    }
    r.bytes.resize(8 + (size_t)n);
    std::memcpy(r.bytes.data(), &size, 4);
    std::memcpy(r.bytes.data() + 4, &n, 4);
    if (n) std::memcpy(r.bytes.data() + 8, packed.data(), n);
    return r;
}

namespace {

// the code buffer (malloc(0x10004)): each byte's value and which of its bits were written
struct Bits {
    std::vector<uint8_t> v, k;
    explicit Bits(size_t n) : v(n, 0), k(n, 0) {}
};

// *(uint32*)(buf + at) = ~(mask << bp) & that | code << bp
void writeCode(Bits& s, size_t at, unsigned bp, uint32_t mask, uint32_t code) {
    uint32_t m = mask << bp, c = code << bp;
    for (unsigned i = 0; i < 4; i++) {
        uint8_t mb = (uint8_t)(m >> (8 * i)), cb = (uint8_t)(c >> (8 * i));
        if (at + i >= s.v.size()) {
            if (mb | cb) stop("CLZWCompression::__compress 0x100f9a90 (a code past the 0x10004 byte buffer)");
            continue;
        }
        s.v[at + i] = (uint8_t)((s.v[at + i] & ~mb) | cb);
        s.k[at + i] |= (uint8_t)(mb | cb);
    }
}

}  // namespace

// CLZWCompression::__compress N 0x100f9a90 / W 0x100fa2e0 (dst, src, n). the three tables are the
// dll's globals (0x1024d9d0 the codes, 0x1028d9d0 the nodes, 0x1034d9d0 the heads), cleared on each
// call. the input's bit offset (+0x3c) starts at 0 and stays 0: a byte per step
Compressed lzwCompress(const uint8_t* src, uint32_t n) {
    Compressed r;
    struct Node {
        uint16_t ch = 0xffff;
        int32_t code = -1, next = -1;
    };
    struct Head {
        int32_t first = -1, last = -1;
    };
    std::vector<Node> nodes(0x10000);
    std::vector<Head> heads(0x10000);
    auto head = [&](uint32_t p) -> Head* {
        if (p >= heads.size()) {
            stop("CLZWCompression::__compress 0x100f9a90 (a prefix code past the head table)");
            return nullptr;
        }
        return &heads[p];
    };
    Bits s(0x10004);
    std::vector<uint8_t> dst(12, 0);
    std::vector<uint8_t> dstKnown(12, 0xff);
    std::vector<uint8_t> chunkBuf(0x10000, 0);
    uint32_t outOff = 0xc;
    auto flushTo = [&](uint32_t at, uint32_t count) {
        if (dst.size() < (size_t)at + count) {
            dst.resize((size_t)at + count, 0);
            dstKnown.resize((size_t)at + count, 0);
        }
        for (uint32_t i = 0; i < count; i++) {
            if (i >= s.v.size()) {
                stop("CLZWCompression::__compress 0x100f9a90 (memcpy past the 0x10004 byte buffer)");
                dstKnown[at + i] = 0;
                continue;
            }
            dst[at + i] = s.v[i] & s.k[i];
            dstKnown[at + i] = s.k[i];
        }
    };

    if (n == 0) {
        // n - 1 is 0xffffffff: 64 KB chunks read past the input until a fault
        stop("CLZWCompression::__compress 0x100f9a90 (n 0: reads past the input)");
    }
    uint32_t prefix = n ? src[0] : 0;
    uint32_t remaining = n ? n - 1 : 0;
    uint32_t readOff = 1, bytePos = 1, total = 1, codes = 1, local54 = 1, local50 = 1;
    uint32_t bitpos = 1, mask = 0x1ff, lastCode = 0x100, countdown = 0x100, freeNode = 0;
    int32_t local30 = 0, local2c = 0;
    uint8_t width = 9;
    size_t edi = 1;
    // word [Src] = 0x100
    s.v[0] = 0x00, s.v[1] = 0x01, s.k[0] = s.k[1] = 0xff;
    uint32_t chunk = 0;
    size_t inPtr = 0;

    while (remaining != 0) {
        chunk = remaining < 0x10000 ? remaining : 0x10000;
        remaining -= chunk;
        std::memcpy(chunkBuf.data(), src + readOff, chunk);
        readOff += chunk;
        inPtr = 0;
        while (chunk != 0) {
            uint32_t c = chunkBuf[inPtr];
            local50++;
            inPtr++;
            chunk--;
            Head* hp = head(prefix);
            int32_t node = hp ? hp->first : -1;
            while (node != -1 && nodes[(size_t)node].ch != c) node = nodes[(size_t)node].next;
            if (node != -1) {
                prefix = (uint32_t)nodes[(size_t)node].code;
                continue;
            }
            if (lastCode < 0x10000) {
                lastCode++;
                // the codes table entry: index 0x10000 is the first node's ch (the tables touch)
                if (lastCode == 0x10000) nodes[0].ch = (uint16_t)c;
                int32_t k;
                if (hp) {
                    if (hp->first == -1) {
                        k = (int32_t)freeNode;
                        hp->first = k;
                    } else {
                        nodes[(size_t)hp->last].next = (int32_t)freeNode;
                        k = (int32_t)freeNode;
                    }
                    hp->last = k;
                } else {
                    k = (int32_t)freeNode;
                }
                freeNode = (uint32_t)k + 1;
                nodes[(size_t)k].ch = (uint16_t)c;
                nodes[(size_t)k].code = (int32_t)lastCode;
            }
            if (bytePos >= 0x10000) {
                flushTo(outOff, 0x10000);
                outOff += 0x10000;
                edi -= 0x10000;
                bytePos -= 0x10000;
                for (int i = 0; i < 4; i++) {
                    s.v[(size_t)i] = s.v[0x10000 + (size_t)i];
                    s.k[(size_t)i] = s.k[0x10000 + (size_t)i];
                }
            }
            writeCode(s, edi, bitpos, mask, prefix);
            codes++;
            local54++;
            prefix = c;
            bitpos += width;
            uint32_t adv = (bitpos & 0xffff) >> 3;
            bytePos += adv;
            total += adv;
            edi += adv;
            countdown--;
            bitpos &= 7;
            if (countdown == 2) {
                local2c += (int32_t)(local50 * 8);
                int32_t div = (int32_t)(width * local54);
                if (div == 0) {
                    stop("CLZWCompression::__compress 0x100f9a90 (idiv by 0)");
                    div = 1;
                }
                int32_t q1 = (int32_t)(local50 * 800) / div;
                local30 += div;
                local54 = local50 = 0;
                int32_t q2 = local30 ? (int32_t)((uint32_t)local2c * 100u) / local30 : 0;
                if (q2 > q1 && width > 0xb) {
                    // the pending byte as a code, then 0x100 with the old width, the tables cleared
                    writeCode(s, edi, bitpos, mask, c);
                    codes += 2;
                    bitpos += width;
                    adv = (bitpos & 0xffff) >> 3;
                    bitpos &= 7;
                    edi += adv;
                    total += adv;
                    bytePos += adv;
                    writeCode(s, edi, bitpos, mask, 0x100);
                    bitpos += width;
                    width = 9;
                    adv = (bitpos & 0xffff) >> 3;
                    total += adv;
                    bytePos += adv;
                    edi += adv;
                    bitpos &= 7;
                    mask = 0x1ff;
                    lastCode = 0x100;
                    freeNode = 0;
                    std::fill(nodes.begin(), nodes.end(), Node{});
                    std::fill(heads.begin(), heads.end(), Head{});
                    if (chunk == 0) {
                        // the read goes on past the chunk and the count wraps: the dll runs off
                        stop("CLZWCompression::__compress 0x100f9a90 (a clear on the chunk's last byte reads past it)");
                    }
                    prefix = chunkBuf[inPtr < chunkBuf.size() ? inPtr : 0];
                    inPtr++;
                    if (chunk) chunk--;
                    local54 = local50 = 1;
                    local30 = local2c = 0;
                    countdown = 0x100;
                }
            } else if (countdown == 0) {
                if (width < 0x10) {
                    mask = mask * 2 + 1;
                    countdown = 1u << width;
                    width++;
                } else {
                    countdown = 1u << (width - 5);
                }
                local54 = local50 = 0;
            }
        }
    }
    writeCode(s, edi, bitpos, mask, prefix);
    uint32_t lastBytes = ((uint32_t)width + bitpos + 7) >> 3;
    flushTo(outOff, lastBytes + bytePos);
    uint32_t size = lastBytes + total;
    uint32_t hdr[3] = {n, size, codes + 1};
    std::memcpy(dst.data(), hdr, 12);
    // the dll's dst is new[](n): the header and the codes past it are the heap's
    if ((uint64_t)size + 12 > n) {
        r.overrun = true;
        stop("CLZWCompression::compress 0x100fa290 (__compress writes past new[](size))");
    }
    for (uint32_t i = 0; i < size + 12 && i < dstKnown.size(); i++)
        if (dstKnown[i] != 0xff) r.heapBits = true;
    dst.resize(size + 12);
    r.bytes = std::move(dst);
    return r;
}

}
