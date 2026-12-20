// 6.1's CBigFile (engine/bigfile_risp.h), read from PIKLib61's decompiles and listings
#include "engine/bigfile_risp.h"

#include "objects/behaviour.h"
#include "platform/vfs.h"
#include "script/xstring.h"

#include <optional>

namespace bloomoo::engine {


bool BigFileRisp::open(const std::string& name) {
    const std::optional<std::string> got = platform::vfs().read(name);
    if (!got) {
        file = nullptr;
        return true;
    }
    fileName = name;
    loadToc(*got);
    return true;
}

int32_t BigFileRisp::ChDir(const std::string& name) {
    BigFileEntry* saved = cur;
    // operator[](0): the nul of an empty name
    if (name.c_str()[0] == '\\') {
        if (!toc) {
            if (objects::strictMode()) objects::strictCrash("CBigFile::ChDir 0x100100a0 (+0x44 null)");
            return -1;
        }
        cur = toc->root;
    }
    // CXString::GetToken("\\", first) 0x10054460: strtok over the name's copy with the crt's one saved place
    // (script's getTokenRisp)
    std::string tok = script::getTokenRisp(name, "\\", true);
    if (tok.empty()) tok = name;
    while ((int32_t)tok.size() >= 1) {
        if (chdir(tok) != 0) {
            cur = saved;
            return -1;
        }
        tok = script::getTokenRisp(name, "\\", false);
    }
    return 0;
}

bool BigFileRisp::FileExists(std::string name) {
    BigFileEntry* saved = cur;
    if (name.find('\\') != std::string::npos) {
        if (name[0] == '\\') {
            if (!toc) {
                if (objects::strictMode()) objects::strictCrash("CBigFile::FileExists 0x10010860 (+0x44 null)");
                return false;
            }
            cur = toc->root;
        }
        std::string tok = script::getTokenRisp(name, "\\", true);
        if (tok.empty()) tok = name;
        while ((int32_t)tok.size() > 0) {
            if (chdir(tok) != 0) {
                name = tok;
                break;
            }
            tok = script::getTokenRisp(name, "\\", false);
        }
    }
    bool found = false;
    if (!cur) {
        if (objects::strictMode()) objects::strictCrash("CBigFile::FileExists 0x10010860 (+0x48 null)");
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

std::string BigFileRisp::GetCurrentDirectoryA() {
    if (!file) {
        // GetCurrentDirectoryA through the refusing layer: nothing written into the stack buffer
        if (objects::strictMode()) objects::strictCrash("CBigFile::GetCurrentDirectoryA 0x10010210 (GetCurrentDirectoryA)");
        return "";
    }
    std::string r = getFullPath(cur);
    r = r.c_str();
    // operator[](length - 1): an empty text reads the byte before the buffer (unknowable, 0 here): nothing
    if (!r.empty() && r.back() == '\\') r.pop_back();
    return r;
}

}  // namespace bloomoo::engine
