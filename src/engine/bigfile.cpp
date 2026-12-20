#include "engine/bigfile.h"

#include "engine/findfile.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"
#include "script/xstring.h"

#include <algorithm>
#include <cstdio>

namespace bloomoo::engine {

int32_t& bigFileSavedCount() {
    static int32_t n = 0;
    return n;
}

namespace {

// the CXString test both get_no_entries and fillTOC make: the byte at the buffer (+0xc) indexed by
// the length (+4), which is the nul, so a trailing backslash is never seen
bool endsInBackslashAtLength(const std::string& s) { return s.c_str()[s.size()] == '\\'; }

void putI64(std::string& out, int64_t v) {
    for (int i = 0; i < 8; i++) out.push_back((char)(((uint64_t)v >> (8 * i)) & 0xff));
}
void putI32(std::string& out, int32_t v) {
    for (int i = 0; i < 4; i++) out.push_back((char)(((uint32_t)v >> (8 * i)) & 0xff));
}
// CXArchive::operator<<(char*) N 0x100f0210: the strlen as four bytes, then the bytes
void putCStr(std::string& out, const std::string& s) {
    std::string t = s.c_str();
    putI32(out, (int32_t)t.size());
    out += t;
}

bool isDotName(const std::string& n) { return n == "." || n == ".."; }

}  // namespace

// get_no_entries(dir, &files, &folders): mask = dir + ("*.*" when the length test finds a
// backslash, never: "\*.*"); _findfirst64i32; every entry, the first one too: no 0x10 attribute
// a file, else a folder unless "." or ".." (REPE CMPSB over 2 and 3 bytes); _findclose is never
// called (the handle stays open)
void BigFile::getNoEntries(const std::string& dir, int32_t& files, int32_t& dirs) {
    std::string mask = dir;
    mask += endsInBackslashAtLength(mask) ? "*.*" : "\\*.*";
    FindData d;
    intptr_t h = crtFindFirst(mask, d);
    if (h == -1) return;
    for (int r = 0; r != -1; r = crtFindNext(h, d)) {
        if (!(d.attrib & kFindDir)) files++;
        else if (!isDotName(d.name)) dirs++;
    }
}

// fillTOC(dir, top, entry): get_no_entries into the entry's +8 (files) and +4 (folders); a count
// above 0 sizes its array (new[](count * 4)); both counts back to 0; the same mask as
// get_no_entries; each entry found: a file: a record (new 0x20): the name, +0x10 the size, +8 and
// +0xc 0, +0x14 0, +0x18 the entry; tocSize += strlen + 0x14; the entry's files, top's +0x20 + 1,
// top's +8 += the size. a folder but "." and "..": the path = dir, a '\' unless the length test
// finds one (never), the name; an entry (new 0x18): the name, +4 +8 0, +0xc the entry, +0x10 +0x14
// 0; tocSize += strlen + 0xc; the entry's folders and top's +0x24 + 1; fillTOC(path, top, it). no
// _findclose. more entries than get_no_entries counted write past the arrays: strict stops, the
// guard grows them
void BigFile::fillTOC(const std::string& dir, BigFileToc* top, BigFileEntry* entry) {
    getNoEntries(dir, entry->files, entry->dirs);
    if (entry->files > 0) entry->rec = new BigFileRecord*[entry->files](), entry->recCap = entry->files;
    if (entry->dirs > 0) entry->sub = new BigFileEntry*[entry->dirs](), entry->subCap = entry->dirs;
    entry->files = 0;
    entry->dirs = 0;
    std::string mask = dir;
    mask += endsInBackslashAtLength(mask) ? "*.*" : "\\*.*";
    FindData d;
    intptr_t h = crtFindFirst(mask, d);
    if (h == -1) return;
    for (int r = 0; r != -1; r = crtFindNext(h, d)) {
        if (!(d.attrib & kFindDir)) {
            if (entry->files >= entry->recCap) {
                if (objects::strictMode()) objects::strictCrash("CBigFile::fillTOC 0x100f1300 (a file past the counted array)");
                int cap = entry->files + 1;
                auto** n = new BigFileRecord*[cap]();
                for (int i = 0; i < entry->files; i++) n[i] = entry->rec[i];
                delete[] entry->rec;
                entry->rec = n, entry->recCap = cap;
            }
            std::string path = dir + "\\" + d.name;
            auto data = platform::vfs().readPlain(path);
            auto* f = new BigFileRecord;
            f->name = d.name;
            f->size = data ? (int32_t)data->size() : 0;  // the finddata's size
            f->time = 0;
            f->offset = 0;
            f->parent = entry;
            entry->rec[entry->files] = f;
            tocSize += (int32_t)f->name.size() + 0x14;
            entry->files++;
            top->files++;
            top->totalSize += f->size;
        } else if (!isDotName(d.name)) {
            std::string path = dir;
            if (!endsInBackslashAtLength(path)) path += '\\';
            path += d.name;
            if (entry->dirs >= entry->subCap) {
                if (objects::strictMode()) objects::strictCrash("CBigFile::fillTOC 0x100f1300 (a folder past the counted array)");
                int cap = entry->dirs + 1;
                auto** n = new BigFileEntry*[cap]();
                for (int i = 0; i < entry->dirs; i++) n[i] = entry->sub[i];
                delete[] entry->sub;
                entry->sub = n, entry->subCap = cap;
            }
            auto* e = new BigFileEntry;
            e->name = d.name;
            e->parent = entry;
            entry->sub[entry->dirs] = e;
            tocSize += (int32_t)e->name.size() + 0xc;
            entry->dirs++;
            top->dirs++;
            fillTOC(path, top, entry->sub[entry->dirs - 1]);
        }
    }
}

// prepareTOC(folder): tocSize 0; the root entry (new 0x18): the folder's text (new[](its length +
// 1), strcpy), +4..+0x14 0; tocSize += strlen + 0xc; the header (new 0x30): +0 0 then +4 a copy of
// the folder's text, +8, +0x10..+0x24 0, +0x28 the root (+0 is left 0; +0xc is never set);
// tocSize += 0x24; fillTOC(folder, header, root); returns the header (RET 0x10)
BigFileToc* BigFile::prepareTOC(const std::string& folder) {
    tocSize = 0;
    auto* root = new BigFileEntry;
    root->name = folder.c_str();
    tocSize += (int32_t)root->name.size() + 0xc;
    auto* top = new BigFileToc;
    top->folder = folder.c_str();
    top->root = root;
    tocSize += 0x24;
    fillTOC(folder, top, root);
    return top;
}

// get_full_path2(entry): "" then, up the parents (+0xc): the name, '\', what was there
std::string BigFile::getFullPath2(const BigFileEntry* e) {
    std::string s;
    while (e) {
        std::string was = s;
        s = e->name;
        s += '\\';
        s += was;
        e = e->parent;
    }
    return s;
}

// save_entry(archive, entry): the name (<< char*), the file count (+8), the folder count (+4);
// save_entry of every folder; every file: its offset (+0x14) = contents + tocSize, then the name,
// the offset, the int64 +8, the size (+0x10); contents += the size
void BigFile::saveEntry(std::string& out, BigFileEntry* e) {
    putCStr(out, e->name);
    putI32(out, e->files);
    putI32(out, e->dirs);
    for (int i = 0; i < e->dirs; i++) saveEntry(out, e->sub[i]);
    for (int i = 0; i < e->files; i++) {
        BigFileRecord* f = e->rec[i];
        f->offset = contents + tocSize;
        putCStr(out, f->name);
        putI32(out, f->offset);
        putI64(out, f->time);
        putI32(out, f->size);
        contents += f->size;
    }
}

// save_entry_contents(archive, entry): every folder first (recursion); every file: the path =
// get_full_path2(its +0x18) + its name; new[](the size); new CFile(0, path, 0x11 "rb") with no
// open test: vt 0x3c Read(buffer, size) (fread on the FILE, null when the open failed: strict
// stops, the guard reads nothing, the buffer as new[] left it, zeros here); the archive's file vt
// 0x40 Write(buffer, size); the buffer and the CFile deleted; printf "\r", 48 spaces, "\rFile %d of
// %d saved." with the counter + 1 and the header's file count (+0x20); the counter + 1
void BigFile::saveEntryContents(std::string& out, BigFileEntry* e) {
    for (int i = 0; i < e->dirs; i++) saveEntryContents(out, e->sub[i]);
    for (int i = 0; i < e->files; i++) {
        BigFileRecord* f = e->rec[i];
        std::string path = getFullPath2(f->parent);
        path += f->name;
        std::string buf((size_t)std::max(f->size, 0), '\0');
        auto data = platform::vfs().readPlain(path);
        if (!data) {
            if (objects::strictMode()) objects::strictCrash("CBigFile::save_entry_contents 0x100f1e20 (Read on a CFile that did not open)");
        } else {
            data->copy(buf.data(), std::min(buf.size(), data->size()));
        }
        if (f->size > 0) out += buf;
        std::printf("\r");
        std::printf("                                                ");
        std::printf("\rFile %d of %d saved.", bigFileSavedCount() + 1, toc->files);
        bigFileSavedCount()++;
    }
}

// release_entry(entry): every folder released (recursion); every file's name and record deleted;
// the two arrays, the name and the entry deleted
void BigFile::releaseEntry(BigFileEntry* e) {
    for (int i = 0; i < e->dirs; i++) releaseEntry(e->sub[i]);
    for (int i = 0; i < e->files; i++) {
        delete e->rec[i];
        e->rec[i] = nullptr;
    }
    delete[] e->sub;
    delete[] e->rec;
    delete e;
}

int32_t BigFile::Seek(int32_t offset, int32_t origin) {
    if (!file) {
        if (objects::strictMode()) objects::strictCrash("CBigFile::Seek 0x100f2920 (+0x10 null)");
        return -1;
    }
    return file->seek(offset, origin);
}

int32_t BigFile::Tell() {
    if (!file) {
        if (objects::strictMode()) objects::strictCrash("CBigFile::Tell 0x100f2ba0 (+0x10 null)");
        return -1;
    }
    return file->tell();
}

int32_t BigFile::chdir(std::string name) {
    if (name == ".") return 0;
    if (!cur) {
        if (objects::strictMode()) objects::strictCrash("CBigFile::chdir 0x100f0ac0 (+0x30 null)");
        return -1;
    }
    if (name == "..") {
        if (!cur->parent) return -1;
        cur = cur->parent;
        return 0;
    }
    for (int32_t i = 0; i < cur->dirs; i++) {
        name = script::lower(name);
        if (name == script::lower(cur->sub[i]->name)) {
            cur = cur->sub[i];
            return 0;
        }
    }
    return -1;
}

bool BigFile::FileExists(std::string name) {
    BigFileEntry* saved = cur;
    if (name.find('\\') != std::string::npos) {
        if (name[0] == '\\') cur = toc ? toc->root : nullptr;
        // token = name; chdir(token) while it gives 0, then name = token (the same text)
        int guard = 0;
        while (!name.empty() && chdir(name) == 0) {
            if (++guard > 100000) {
                // "." can not come here (it has no '\\'); a chain of folders each named the
                // whole name, or "..", loops in the dll for ever
                if (objects::strictMode()) objects::strictCrash("CBigFile::FileExists 0x100f2e20 (chdir for ever)");
                break;
            }
        }
    }
    bool found = false;
    if (!cur) {
        if (objects::strictMode()) objects::strictCrash("CBigFile::FileExists 0x100f2e20 (+0x30 null)");
    } else {
        for (int32_t i = 0; i < cur->files; i++) {
            name = script::lower(name);
            if (name == script::lower(cur->rec[i]->name)) {
                found = true;
                break;
            }
        }
    }
    cur = saved;
    return found;
}

// close N 0x100f22f0 / 6.1 0x1000fbf0: a TOC: release_entry of its root, its two names and itself deleted, the TOC
// null; then a file (N +0x10, 6.1 +0x18) deleted (its vt 0, flag 1) and null
void BigFile::close() {
    if (toc) {
        releaseEntry(toc->root);
        delete toc;
        toc = nullptr;
    }
    delete file;
    file = nullptr;
}

// Create(folder, name, file), the CXStrings by value (the argument offsets from the listing):
// +0x2c = prepareTOC(folder); its +0 = new[](file's length + 1) filled with name's text by a
// strcpy (a name longer than the file's name overruns the block: Difference 8C; strict stops, the
// guard keeps the whole text); its +4 deleted and replaced by "\"; tocSize += strlen(+0) + 1;
// verbose: printf of the name, the folder count (+0x24), the file count (+0x20), the total size
// (+8) and the TOC size; +0x34, +0x38 0; new CFile(0, file, 0x16 "w+b") opened (vt 0x30): no: false
// (the CFile is not deleted); else a CXArchive(file, storing): +0, +4 (<< char*), +8, +0x10 and
// +0x18 (int64), +0x20, +0x24; save_entry(root); "TOC saved.\n"; save_entry_contents(root); the
// archive and the file deleted; true (the byte [ESP + 0x17] set 1 at 0x100f24af)
bool BigFile::create(const std::string& folder, const std::string& name, const std::string& file) {
    toc = prepareTOC(folder);
    if (name.size() > file.size() && objects::strictMode())
        objects::strictCrash("CBigFile::Create 0x100f2470 (the name overruns its new[](length + 1) block)");
    toc->name = name.c_str();
    toc->folder = "\\";
    tocSize += (int32_t)toc->name.size() + 1;
    if (verbose) {
        std::printf("Big file name: %s.\n", toc->name.c_str());
        std::printf("Number of folders: %d.\n", toc->dirs);
        std::printf("Number of files: %d.\n", toc->files);
        std::printf("Total size: %d bytes.\n", toc->totalSize);
        std::printf("TOC size: %d bytes.\n", tocSize);
    }
    x34 = 0;
    contents = 0;
    auto& v = platform::vfs();
    if (!v.writePlain(file, "")) return false;
    std::string out;
    putCStr(out, toc->name);
    putCStr(out, toc->folder);
    putI32(out, toc->totalSize);
    putI64(out, toc->a);
    putI64(out, toc->b);
    putI32(out, toc->files);
    putI32(out, toc->dirs);
    saveEntry(out, toc->root);
    std::printf("TOC saved.\n");
    saveEntryContents(out, toc->root);
    v.writePlain(file, out);
    return true;
}

}
