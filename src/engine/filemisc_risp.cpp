// risp's CFile::Read / Write (RiSP-piklib61/PIKLib61.dll, read with rea ghidra: decompile and xrefs). the other
// members of CFile it shares with riu (engine/filemisc.cpp: Seek, Close, Tell, eof, GetLine, getLine)
#include "engine/filemisc.h"
#include "engine/game_text_risp.h"
#include "objects/behaviour.h"

namespace bloomoo::engine {

// CFile::Read 0x1001a730: CXObject::Assert(+0x18 != 0) and Assert(buf != 0), both the bare return 0x10062de0, then
// fread(buf, 1, n, +0x18) with no count test (riu's 0x1001c3d0 reads nothing below 1). 0 reads nothing; a negative n
// is a count near 4 GB: fread reads the rest of the file into buf (past it when the rest is longer), the eof flag set,
// the bytes read back
int32_t fileReadRisp(VfsFile& f, void* buf, int32_t n, size_t cap) {
    return fileFread(f, buf, (uint32_t)n, cap, "CFile::Read 0x1001a730 (fread)");
}

// CFile::Write 0x1001a770: the same two Asserts, then fwrite(buf, n, 1, +0x18) with no count test (riu's 0x1001c400
// writes nothing below 1). 0 is an item of no bytes: 0 back, nothing written; a negative n is an item near 4 GB:
// fwrite reads on past buf until it faults
int32_t fileWriteRisp(VfsFile& f, const void* buf, int32_t n) {
    if (n < 0) {
        if (!f.data) {
            if (objects::strictMode()) objects::strictCrash("CFile::Write 0x1001a770 (fwrite to a null FILE*)");
            return 0;
        }
        if (objects::strictMode()) objects::strictCrash("CFile::Write 0x1001a770 (fwrite of an item near 4 GB)");
        return 0;
    }
    return fileFwrite(f, buf, (uint32_t)n, "CFile::Write 0x1001a770 (fwrite)");
}

}  // namespace bloomoo::engine
