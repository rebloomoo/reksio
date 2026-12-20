#include "objects/bloomooweb.h"

#include "engine/findfile.h"
#include "objects/behaviour.h"
#include "objects/selfextract.h"
#include "platform/vfs.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace bloomoo::objects::bmweb {

namespace {
const char* kBase = "Software\\AidemMedia\\BlooMooWeb";
const char* kUninstall = "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\BlooMooWEB_";

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
}

bool Registry::NoCase::operator()(const std::string& a, const std::string& b) const { return lower(a) < lower(b); }

std::string Registry::id(uint32_t root, const std::string& path) {
    char r[16];
    std::snprintf(r, sizeof r, "%08x", root);
    return std::string(r) + "\\" + path;
}

bool Registry::exists(uint32_t root, const std::string& path) const { return keys.count(id(root, path)) > 0; }

Registry::Key& Registry::create(uint32_t root, const std::string& path) {
    for (size_t p = path.find('\\'); p != std::string::npos; p = path.find('\\', p + 1)) keys[id(root, path.substr(0, p))];
    return keys[id(root, path)];
}

std::vector<std::string> Registry::subkeys(uint32_t root, const std::string& path) const {
    std::string pre = lower(id(root, path)) + "\\";
    std::vector<std::string> out;
    for (auto& [k, v] : keys) {
        std::string lk = lower(k);
        if (lk.compare(0, pre.size(), pre) != 0) continue;
        std::string rest = k.substr(pre.size());
        if (!rest.empty() && rest.find('\\') == std::string::npos) out.push_back(rest);
    }
    return out;
}

Registry& registry() {
    static Registry r;
    return r;
}

std::string getRegistry(uint32_t root, const std::string& key, const std::string& name) {
    auto it = registry().keys.find(Registry::id(root, key));
    if (it == registry().keys.end()) return "";
    auto v = it->second.values.find(name);
    // ERROR_FILE_NOT_FOUND, or ERROR_MORE_DATA past the 200 byte buffer: CXString(null)
    if (v == it->second.values.end() || v->second.size() > 200) return "";
    const std::string& b = v->second;
    return b.substr(0, std::min(b.size(), b.find('\0')));
}

void deleteRegistry(uint32_t root, const std::string& key, const std::string& name) {
    // RegOpenKeyExA(KEY_READ) then RegDeleteValueA: ERROR_ACCESS_DENIED on a key without
    // KEY_SET_VALUE, so the value stays
    (void)root, (void)key, (void)name;
}

bool setRegistry(uint32_t root, const std::string& key, const std::string& name, const std::string& value) {
    // RegSetValueExA(REG_SZ, the bytes and the terminator: length + 1)
    registry().create(root, key).values[name] = value + std::string(1, '\0');
    return true;
}

bool updateRegistry(uint32_t root, const std::string& key, const std::string& name, const std::string& value) {
    if (!getRegistry(root, key, name).empty()) deleteRegistry(root, key, name);
    return setRegistry(root, key, name, value);
}

bool addRegistry(uint32_t root, const std::string& key, const std::string& name, const std::string& value) {
    return updateRegistry(root, key, name, value);
}

bool deleteRegistryKey(uint32_t root, const std::string& key) {
    if (!registry().exists(root, key)) return false;
    std::vector<std::string> sub = registry().subkeys(root, key);
    for (int i = (int)sub.size() - 1; i >= 0; i--)
        if (!deleteRegistryKey(root, key + "\\" + sub[(size_t)i])) return false;
    // RegDeleteKeyA: refused while the key still has subkeys
    if (!registry().subkeys(root, key).empty()) return false;
    registry().keys.erase(Registry::id(root, key));
    return true;
}

std::string fullBmwebPath() {
    std::string path = getRegistry(HKCU, kBase, "Path");
    std::string file = getRegistry(HKCU, kBase, "File");
    if (path.empty()) {
        // GetAt(-1) on length 0 reads the byte before the buffer
        if (strictMode()) strictCrash("CXString::GetAt 0x100fc790 (the byte before an empty Path)");
        path += '\\';
    } else if (path.back() != '\\') {
        path += '\\';
    }
    return path + file;
}

const char* sandbox() { return "bloomooweb"; }

bool isDirectory(const std::string& name) {
    // the finddata on the stack is not cleared (lst 0x100f7a98..0x100f7abc): the attrib asked
    // for is what the stack held, taken as 0 here. with one name the folder walk changes nothing:
    // a folder is the first entry, a file has no second one
    engine::FindData fd;
    fd.attrib = 0;
    if (engine::findFirst(std::string(sandbox()) + "/" + name, fd) == -1) return false;
    return (fd.attrib >> 4 & 1) != 0;
}

bool install(const std::string& game, const std::string& fullName, const std::string& url, int64_t now,
             InstallCallback* callback) {
    std::string key = std::string(kBase) + "\\" + game;
    bool doInstall = true;
    if (isDirectory(game)) doInstall = getRegistry(HKCU, key, "InstallTime").empty();
    if (doInstall) {
        // GetCurrentDirectoryA: the sandbox the runner changed to. the callback (param 1, null
        // from SYSTEM's install, the only caller): vt 0 (url, game + ".pik"); false returns
        // false (lst 0x100f3e0c..0x100f3e43), nothing extracted, removed or written
        if (callback && !callback->fetch(url, game + ".pik")) return false;
        std::string pik = std::string(sandbox()) + "/" + game + ".pik";
        SelfExtract se(pik);
        if (se.readTOC()) {
            // ExtractFiles into the current folder: refused, nothing is written
            if (strictMode()) strictCrash("CSelfExtract::ExtractFiles 0x100d8850 (refused: CBlooMooWEB::install)");
        }
        // remove(game + ".pik"): refused, nothing is deleted
        if (strictMode()) strictCrash("remove (refused: CBlooMooWEB::install 0x100f3c30)");
        char t[16];
        std::snprintf(t, sizeof t, "%d", (int32_t)(uint32_t)(uint64_t)now);
        addRegistry(HKCU, key, "TimesPlayed", "0");
        addRegistry(HKCU, key, "TotalTime", "0");
        addRegistry(HKCU, key, "InstallTime", t);
        addRegistry(HKCU, key, "FullName", fullName);
        std::string ukey = std::string(kUninstall) + game;
        std::string cmd = fullBmwebPath() + " -uninstall -game " + game;
        addRegistry(HKLM, ukey, "DisplayName", "BlooMooWEB - " + game);
        addRegistry(HKLM, ukey, "UninstallString", cmd);
    }
    return isDirectory(game);
}

void uninstall(const std::string& game) {
    std::string dir = getRegistry(HKCU, kBase, "Path") + "\\" + game;
    std::string key = std::string(kBase) + "\\" + game;
    // sprintf(buffer, dir) then SHFileOperationA(FO_DELETE, FOF_NOCONFIRMATION) and _rmdir(dir):
    // refused, nothing is deleted. with an empty registry dir is "\" + game
    if (strictMode()) strictCrash("SHFileOperationA FO_DELETE (refused: CBlooMooWEB::uninstall 0x100f4360)");
    for (const char* v : {"Path", "File", "Lang", "FullName", "Version"}) deleteRegistry(HKCU, key, v);
    deleteRegistryKey(HKCU, key);
    std::string ukey = std::string(kUninstall) + game;
    deleteRegistry(HKLM, ukey, "DisplayName");
    deleteRegistry(HKLM, ukey, "UninstallString");
    deleteRegistryKey(HKLM, ukey);
}

}
