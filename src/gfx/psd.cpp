#include "gfx/psd.h"

#include "objects/behaviour.h"

#include <cstring>

namespace bloomoo::gfx {

namespace {

// a CFile over the bytes: Read (vt 0x3c) returns what it read and leaves the rest of the buffer
// as it was (the stack's or the heap's bytes: a strict stop, 0 here); Seek (vt 0x34) from the
// current position
struct Reader {
    const std::string& f;
    size_t pos = 0;
    int last = 0;
    std::vector<uint8_t> read(size_t n) {
        std::vector<uint8_t> b(n, 0);
        size_t got = pos < f.size() ? std::min(n, f.size() - pos) : 0;
        if (got) std::memcpy(b.data(), f.data() + pos, got);
        pos += got;
        last = (int)got;
        if (got < n && objects::strictMode())
            objects::strictCrash("CPSD::Load 0x100c86b0 (a short read keeps the buffer's old bytes)");
        return b;
    }
    void seek(int32_t off) {
        long long p = (long long)pos + off;
        if (p < 0) {
            if (objects::strictMode()) objects::strictCrash("CPSD::Load 0x100c86b0 (a seek before the file)");
            p = 0;
        }
        pos = (size_t)p;
    }
};

// CXObject::swap_word N 0x100fa4b0 / swap_dword N 0x100fa4d0 of what was read: big endian
int16_t be16(const std::vector<uint8_t>& b, size_t at) { return (int16_t)((b[at] << 8) | b[at + 1]); }
int32_t be32(const std::vector<uint8_t>& b, size_t at) {
    return (int32_t)(((uint32_t)b[at] << 24) | ((uint32_t)b[at + 1] << 16) | ((uint32_t)b[at + 2] << 8) | b[at + 3]);
}

// CRLECompression2::Decompress N 0x100f4f00 (lst): new[w * h]; per row r a count n (a signed word,
// none when n <= 0): from k = 0 while (short)k < n a byte c, c < 0: |c| + 1 copies of the next
// byte (memset), else c + 1 bytes copied; the row's base moves by n. no bound on either buffer
std::vector<uint8_t> rleDecompress(int w, int h, const std::vector<int16_t>& rows, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> out((size_t)std::max(0, w * h), 0);
    size_t o = 0;
    long long base = 0;
    auto in = [&](long long at) -> uint8_t {
        if (at < 0 || at >= (long long)data.size()) {
            if (objects::strictMode()) objects::strictCrash("CRLECompression2::Decompress 0x100f4f00 (reads past the packed bytes)");
            return 0;
        }
        return data[(size_t)at];
    };
    auto put = [&](uint8_t v) {
        if (o >= out.size()) {
            if (objects::strictMode()) objects::strictCrash("CRLECompression2::Decompress 0x100f4f00 (writes past w * h)");
            o++;
            return;
        }
        out[o++] = v;
    };
    for (int r = 0; r < h; r++) {
        const int16_t n = rows[(size_t)r];
        int16_t k = 0;
        while (n > 0 && k < n) {
            const int8_t c = (int8_t)in(base + k);
            k++;
            if (c < 0) {
                const int cnt = -c + 1;
                const uint8_t v = in(base + k);
                k++;
                for (int i = 0; i < cnt; i++) put(v);
            } else {
                for (int i = 0; i < c + 1; i++) {
                    put(in(base + k));
                    k++;
                }
            }
        }
        base += n;
    }
    return out;
}

}  // namespace

int Psd::load(const std::optional<std::string>& file) {
    // vt 0x80 Flush on a fresh object: nothing to let go
    result = file ? 1 : 0;
    if (file) {
        result = parse(*file);
        // CFile::Close N 0x100f51d0: fclose, the CFile's +8 (0 for a file it opened)
        result = 0;
        visible = true;
    }
    return result;
}

int Psd::parse(const std::string& file) {
    Reader rd{file};
    // the 0x1a byte header, its words and dwords swapped into a struct nothing reads
    rd.read(0x1a);
    result = rd.last;
    // the colour mode length is read but not skipped; the next four bytes are skipped over
    rd.read(4);
    result = rd.last;
    {
        auto b = rd.read(4);
        result = rd.last;
        rd.seek(be32(b, 0));
    }
    // the layer and mask length, the layer info length
    rd.read(4);
    rd.read(4);
    auto cb = rd.read(2);
    result = rd.last;
    int n = be16(cb, 0);
    n = n < 0 ? -n : n;
    records.clear();
    records.resize((size_t)n);
    for (int i = 0; i < n; i++) {
        Record& rec = records[(size_t)i];
        auto b = rd.read(0x12);
        result = rd.last;
        rec.top = be32(b, 0);
        rec.left = be32(b, 4);
        rec.bottom = be32(b, 8);
        rec.right = be32(b, 12);
        rec.channels = be16(b, 16);
        // every record takes the first record's channel count (+0x14 of [0])
        rec.channels = records[0].channels;
        if (rec.channels < 0) {
            // new[count * 4] of a negative count asks for 0xffffffff bytes
            if (objects::strictMode()) objects::strictCrash("CPSD::Load 0x100c86b0 (a negative channel count)");
            rec.channels = 0;
        }
        rec.info.resize((size_t)rec.channels);
        for (auto& ch : rec.info) {
            auto id = rd.read(2);
            auto len = rd.read(4);
            result = rd.last;
            ch.id = be16(id, 0);
            ch.len = be32(len, 0);
        }
        // the blend mode signature, key, opacity, clipping, flags, filler and the extra length
        rd.read(0x10);
        {
            auto m = rd.read(4);
            result = rd.last;
            if (be32(m, 0) > 0) rd.read(0x14);
        }
        {
            auto br = rd.read(4);
            result = rd.last;
            rd.seek(be32(br, 0));
        }
        auto nl = rd.read(1);
        result = rd.last;
        const int8_t len = (int8_t)nl[0];
        if (len > 0) {
            // the Pascal string padded: n grows (a char) until (n + 1) % 4 == 0
            int8_t p = len;
            while (((int)p + 1) % 4 != 0) p = (int8_t)(p + 1);
            auto nb = rd.read((size_t)p);
            result = rd.last;
            nb.resize((size_t)len);
            rec.name = std::string(nb.begin(), nb.end());
            rec.name = std::string(rec.name.c_str());
            rec.hasName = true;
        }
        // "8BIM" blocks (the 4 bytes and a 0 compared, 5 bytes), each key and length skipped;
        // anything else is put back (Seek(-4))
        for (;;) {
            auto sig = rd.read(4);
            result = rd.last;
            if (std::memcmp(sig.data(), "8BIM", 4) != 0) {
                rd.seek(-4);
                break;
            }
            rd.read(4);
            auto l = rd.read(4);
            result = rd.last;
            rd.seek(be32(l, 0));
        }
    }
    for (int i = 0; i < n; i++) {
        Record& rec = records[(size_t)i];
        const int h = rec.bottom - rec.top, w = rec.right - rec.left;
        if (w < 0 || h < 0 || (long long)w * h * 3 > 0x7fffffffLL) {
            // CGraphicsObject(window, CXSize, 0x18) news a negative or overflowing size
            if (objects::strictMode()) objects::strictCrash("CPSD::Load 0x100c86b0 (a layer size new[] cannot take)");
            continue;
        }
        rec.layer = std::make_unique<Layer>();
        Layer& L = *rec.layer;
        L.w = w;
        L.h = h;
        if (!rec.hasName && objects::strictMode())
            objects::strictCrash("CPSD::Load 0x100c86b0 (CXString of a name never read: the heap's pointer)");
        L.name = rec.name;
        L.x = rec.left;
        L.y = rec.top;
        std::optional<std::vector<uint8_t>> red, green, blue;
        for (int j = 0; j < rec.channels; j++) {
            auto cw = rd.read(2);
            result = rd.last;
            const uint16_t comp = (uint16_t)be16(cw, 0);
            std::optional<std::vector<uint8_t>> data;
            if (comp == 0) {
                data = rd.read((size_t)h * w);
                result = rd.last;
            } else if (comp == 1) {
                auto rb = rd.read((size_t)h * 2);
                result = rd.last;
                std::vector<int16_t> rows((size_t)h);
                for (int r = 0; r < h; r++) rows[(size_t)r] = be16(rb, (size_t)r * 2);
                // the swapped row words summed (signed) from 0 per channel into the size, new(size) and Read(size);
                // then CRLECompression2(CXSize(w, h), rows, packed, size) and its Decompress(0), the compressor
                // deleted. all six (lst): N 0x100c8d34 .. 0x100c8ddc (the sum's slot +0x14 is read as +0x18 before
                // new's ADD ESP), W 0x100c8db4 .. 0x100c8e5c, WC 0x100ce984 .. 0x100cea1b, C 0x100c58f8 ..
                // 0x100c598f, riu 0x1008805e .. 0x100880f5, risp 0x10049f4f .. 0x10049f85
                uint32_t size = 0;
                for (int r = 0; r < h; r++) size += (uint32_t)(int32_t)rows[(size_t)r];
                if ((int32_t)size < 0) {
                    // new of near 4 GB, then a Read into what it gave
                    if (objects::strictMode())
                        objects::strictCrash("CPSD::Load 0x100c86b0 (an RLE channel whose rows sum below 0)");
                    size = 0;
                }
                auto packed = rd.read((size_t)size);
                result = rd.last;
                data = rleDecompress(w, h, rows, packed);
            }
            switch (rec.info[(size_t)j].id) {
            case -1: L.alpha = data; break;  // AlphaChannel N 0x100ba530: +0xb0, null too
            case 0: if (data) red = data; break;  // RedChannel N 0x100ba4d0: kept when null
            case 1: if (data) green = data; break;
            case 2: if (data) blue = data; break;
            default: break;
            }
        }
        // JoinChannels N 0x100ba5d0: blue, green, red per pixel, 0 where a channel is missing
        L.bgr.assign((size_t)w * h * 3, 0);
        for (size_t p = 0; p < (size_t)w * h; p++) {
            if (blue) L.bgr[p * 3] = (*blue)[p];
            if (green) L.bgr[p * 3 + 1] = (*green)[p];
            if (red) L.bgr[p * 3 + 2] = (*red)[p];
        }
    }
    sel = 0;
    if (records.empty()) {
        // +0x164 = [0] of a zero length array
        if (objects::strictMode()) objects::strictCrash("CPSD::Load 0x100c86b0 (no layer: [0] of an empty array)");
        current = nullptr;
    } else {
        current = records[0].layer.get();
    }
    return result;
}

Psd::Record* Psd::record(int i, const char* fn) {
    if (i < 0 || i >= (int)records.size()) {
        if (objects::strictMode()) objects::strictCrash(fn);
        return nullptr;
    }
    return &records[(size_t)i];
}

const Psd::Record* Psd::record(int i, const char* fn) const { return const_cast<Psd*>(this)->record(i, fn); }

void Psd::selectLayer(int i) {
    sel = i;
    Record* r = record(i, "CPSD::SelectLayer 0x100c8360 (an index outside the layers)");
    current = r ? r->layer.get() : nullptr;
}

void Psd::selectLayer(const std::string& name) {
    for (int i = 0; i < (int)records.size(); i++)
        if (records[(size_t)i].name == name) {
            sel = i;
            current = records[(size_t)i].layer.get();
            break;
        }
}

std::string Psd::layerName(int i) const {
    const Record* r = record(i == -1 ? sel : i, "CPSD::GetLayerName 0x100c8460 (an index outside the layers)");
    return r ? r->name : std::string();
}

void Psd::layerRect(int& l, int& t, int& r, int& b) const {
    const Record* rec = record(sel, "CPSD::GetLayerRect 0x100c8560 (no selected layer)");
    l = rec ? rec->left : 0;
    t = rec ? rec->top : 0;
    r = rec ? rec->right : 0;
    b = rec ? rec->bottom : 0;
}

void Psd::setPosition(int px, int py) {
    x = px;
    y = py;
    if (!current) {
        if (objects::strictMode()) objects::strictCrash("CPSD::SetPosition 0x100c84b0 (vt 0x60 of a null current layer)");
        return;
    }
    current->x = px;
    current->y = py;
    Record* rec = record(sel, "CPSD::SetPosition 0x100c84b0 (no selected layer)");
    if (!rec) return;
    if (px >= 0) {
        rec->right = rec->left + px;
        rec->left = px;
    }
    if (py >= 0) {
        rec->bottom = rec->top + py;
        rec->top = py;
    }
}

}
