// CBigFile's TOC reader (engine/bigfile.h), read from the listings of N (W the same code, masked)
#include "engine/bigfile.h"

#include "objects/behaviour.h"
#include "script/xstring.h"

#include <cstring>

namespace bloomoo::engine {

namespace {

// operator new[](count * 4): a count whose bytes do not fit 32 bits asks for 0xffffffff, a negative one for near 4
// GB: the allocation throws, the process ends
template <typename T>
T** newArray(int32_t count, const char* where) {
    if (count < 0 || (uint64_t)(uint32_t)count * 4 > 0x7fffffffu) {
        if (objects::strictMode()) objects::strictCrash(where);
        return nullptr;
    }
    return new T*[(size_t)count]();
}

std::string charArray(objects::XArchive& ar) {
    std::vector<char> v;
    ar.getCharArray(v);
    return std::string(v.data(), strnlen(v.data(), v.size()));
}

}  // namespace

BigFileRecord* BigFile::seek(std::string dir, std::string path, BigFileEntry* e) {
    BigFileRecord* found = nullptr;
    if (!e) {
        if (objects::strictMode()) objects::strictCrash("CBigFile::seek 0x100f0c50 (a null entry)");
        return nullptr;
    }
    for (int32_t i = 0; i < e->dirs; i++) {
        dir = script::lower(dir);
        if (dir != script::lower(e->sub[i]->name)) continue;
        const size_t k = path.find('\\');
        const int32_t ki = k == std::string::npos ? -1 : (int32_t)k;
        if (ki >= 0) dir = path.substr(0, k);
        found = seek(dir, path.substr((size_t)(ki + 1)), e->sub[i]);
        if (found || ki != -1) return found;
        break;
    }
    if ((int32_t)path.size() > 0) {
        for (int32_t i = 0; i < e->files; i++) {
            path = script::lower(path);
            if (path == script::lower(e->rec[i]->name)) return e->rec[i];
        }
    }
    return found;
}

std::string BigFile::getFullPath(const BigFileEntry* e) const {
    std::string r;
    if (!e || !e->parent) {
        if (!toc) {
            if (objects::strictMode()) objects::strictCrash("CBigFile::get_full_path 0x100f10e0 (+0x2c null)");
            return r;
        }
        return toc->folder;
    }
    for (; e && e->parent; e = e->parent) r = e->name + "\\" + r;
    return r;
}

void BigFile::loadEntry(objects::XArchive& ar, BigFileEntry* e) {
    e->name = charArray(ar);
    ar.getInt(e->files);
    ar.getInt(e->dirs);
    e->sub = newArray<BigFileEntry>(e->dirs, "CBigFile::load_entry 0x100f2090 (new[] of the folder count)");
    e->rec = newArray<BigFileRecord>(e->files, "CBigFile::load_entry 0x100f2090 (new[] of the file count)");
    e->subCap = e->dirs;
    e->recCap = e->files;
    for (int32_t i = 0; i < e->dirs && e->sub; i++) {
        e->sub[i] = new BigFileEntry();
        e->sub[i]->parent = e;
        loadEntry(ar, e->sub[i]);
    }
    for (int32_t i = 0; i < e->files && e->rec; i++) {
        BigFileRecord* r = new BigFileRecord();
        e->rec[i] = r;
        r->name = charArray(ar);
        ar.getInt(r->offset);
        ar.getInt64(r->time);
        ar.getInt(r->size);
        r->parent = e;
    }
}

namespace {

// the CFile at +0x10 over the bytes the vfs gave
struct MemStream : BigFileStream {
    std::string data;
    int32_t pos = 0;
    int32_t seek(int32_t off, int32_t origin) override {
        if (origin == 0) pos = off;
        else if (origin == 1) pos += off;
        else if (origin == 2) pos = (int32_t)data.size() + off;
        return 0;
    }
    int32_t tell() override { return pos; }
};

}  // namespace

void BigFile::loadToc(const std::string& bytes) {
    auto* s = new MemStream();
    s->data = bytes;
    file = s;
    objects::XArchive ar;
    ar.storing = false;
    ar.data = bytes;
    toc = new BigFileToc();
    toc->name = charArray(ar);
    toc->folder = charArray(ar);
    ar.getInt(toc->totalSize);
    ar.getInt64(toc->a);
    ar.getInt64(toc->b);
    ar.getInt(toc->files);
    ar.getInt(toc->dirs);
    toc->root = new BigFileEntry();
    loadEntry(ar, toc->root);
    cur = toc->root;
    s->pos = (int32_t)ar.pos;
    Seek(0, 0);
}

script::XStr BigFile::GetCurrentDirectoryCx() {
    script::XStr r = script::xOf("");
    if (!file) {
        // GetCurrentDirectoryA through the refusing layer: nothing written into the stack buffer
        if (objects::strictMode()) objects::strictCrash("CBigFile::GetCurrentDirectoryA 0x100f27c0 (GetCurrentDirectoryA)");
        return r;
    }
    script::xAssign(r, getFullPath(cur).c_str());
    if (r.len > 0 && (int)r.text.size() == r.len && r.text.back() == '\\') r.text.pop_back();
    return r;
}

namespace {

// GetSize / Seek's split of the name: a leading '\' dropped (the walk from the root), the folder before the next '\'
// when it is past 0, the path after it
void splitName(std::string name, bool& fromRoot, std::string& dir, std::string& path) {
    size_t k = name.find('\\');
    int32_t ki = k == std::string::npos ? -1 : (int32_t)k;
    dir.clear();
    fromRoot = false;
    if (ki == 0) {
        name = name.substr(1);
        k = name.find('\\');
        ki = k == std::string::npos ? -1 : (int32_t)k;
        fromRoot = true;
    }
    if (ki > 0) dir = name.substr(0, k);
    path = name.substr((size_t)(ki + 1));
}

}  // namespace

int32_t BigFile::GetSize(const std::string& name) {
    bool fromRoot;
    std::string dir, path;
    splitName(name, fromRoot, dir, path);
    BigFileEntry* e = fromRoot ? (toc ? toc->root : nullptr) : cur;
    BigFileRecord* r = seek(dir, path, e);
    return r ? r->size : 0;
}

int32_t BigFile::SeekName(const std::string& name) {
    bool fromRoot;
    std::string dir, path;
    splitName(name, fromRoot, dir, path);
    BigFileEntry* e = fromRoot ? (toc ? toc->root : nullptr) : cur;
    BigFileRecord* r = seek(dir, path, e);
    if (!r) return -1;
    const int32_t off = r->offset;
    if (!file) {
        if (objects::strictMode()) objects::strictCrash("CBigFile::Seek 0x100f3320 (+0x10 null)");
        return off;
    }
    file->seek(off - file->tell(), 1);
    return off;
}

int32_t BigFile::FindFirst(const std::string& filter, std::string& foundName) {
    if (!cur) {
        if (objects::strictMode()) objects::strictCrash("CBigFile::FindFirst 0x100f2bb0 (+0x30 null)");
        return -1;
    }
    const script::XStr f = script::xOf(filter);
    for (int32_t i = 0; i < cur->files; i++) {
        const std::string low = script::lower(cur->rec[i]->name);
        if (script::xFilterFits(f, script::xOf(low))) {
            foundName = low;
            return i;
        }
    }
    for (int32_t i = 0; i < cur->dirs; i++) {
        const std::string low = script::lower(cur->sub[i]->name);
        if (script::xFilterFits(f, script::xOf(cur->sub[i]->name))) {
            foundName = low;
            return cur->files + i;
        }
    }
    return -1;
}

}  // namespace bloomoo::engine
