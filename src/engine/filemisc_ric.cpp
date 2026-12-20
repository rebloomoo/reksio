// ric's CFile statics that are not rikn's, rikwa's or riwc's (RiC-Patched/PIKLIB8.dll, read with rea ghidra,
// decompile and instruction listing). unreachable in ric: no reference to either but the export table (the census
// reach closure)
#include "engine/filemisc.h"

#include "objects/behaviour.h"

namespace bloomoo::engine {

// fSeek 0x10021370: the static big file (0x1015d30c) when its +0x10 is this CFile: CBigFile::Seek 0x100136c0; it is
// set only by CFile::openBigFile, and RiC ships no data.bf, so that arm is never taken. else msvcrt's fseek(+0x10,
// off, from) straight (no virtual Seek, no null test): a file that is not open hands fseek a null FILE*, which the
// crt locks through. from 0 sets, 1 adds, 2 goes from the end; another from, or a position before the start, is
// -1 and the position stays; past the end is allowed
int32_t fSeekRic(PlainFile& f, int32_t off, int32_t from) {
    if (!f.data) {
        if (objects::strictMode()) objects::strictCrash("CFile::fSeek 0x10021370 (fseek of a null FILE*)");
        return -1;
    }
    int64_t base;
    switch (from) {
    case 0: base = 0; break;
    case 1: base = f.pos; break;
    case 2: base = (int64_t)f.data->size(); break;
    default: return -1;
    }
    const int64_t p = base + off;
    if (p < 0 || p > INT32_MAX) return -1;
    f.pos = (int32_t)p;
    return 0;
}

// fTell 0x100213b0: the big file arm as above (CBigFile::Tell 0x100d2560); else 0 for a null +0x10, ftell of it
// otherwise
int32_t fTellRic(const PlainFile& f) { return f.data ? f.pos : 0; }

}
