#pragma once
// CBlooMooWEB: SYSTEM's INSTALL / UNINSTALL, against a registry of the port's own (the owner's
// decision, 2026-11-05): an in-memory map, empty at start, never the host's. N = W for every
// function here (listings compared with the addresses masked). unreachable in RiKN/RiKwA:
// neither game calls SYSTEM^INSTALL( or SYSTEM^UNINSTALL(
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace bloomoo::objects::bmweb {

constexpr uint32_t HKCU = 0x80000001, HKLM = 0x80000002;

// the registry: keys by root and path (no case, as windows), each with its values (REG_SZ
// bytes with the terminator set_registry writes)
struct Registry {
    struct NoCase {
        bool operator()(const std::string& a, const std::string& b) const;
    };
    struct Key {
        std::map<std::string, std::string, NoCase> values;
    };
    std::map<std::string, Key, NoCase> keys;  // "<root hex>\\<path>"
    void clear() { keys.clear(); }
    // RegOpenKeyExA: the key is there
    bool exists(uint32_t root, const std::string& path) const;
    // RegCreateKeyExA: the key and every key above it
    Key& create(uint32_t root, const std::string& path);
    // the direct subkeys' names, in the order RegEnumKeyA counts them (sorted, no case)
    std::vector<std::string> subkeys(uint32_t root, const std::string& path) const;
    static std::string id(uint32_t root, const std::string& path);
};
Registry& registry();

// get_registry N 0x100f3510 (stub 0x10005dc1): RegOpenKeyExA(root, key, KEY_READ); open: a 200
// byte RegQueryValueExA, the bytes read up to their terminator or "" (CXString(null)) when the
// query fails (a value of 200 bytes or more is ERROR_MORE_DATA); RegCloseKey closes the root,
// not the key. not open: ""
std::string getRegistry(uint32_t root, const std::string& key, const std::string& name);
// delete_registry N 0x100f3620 (stub 0x10001168): the key opened KEY_READ, then
// RegDeleteValueA, which needs KEY_SET_VALUE: access denied, nothing is deleted
void deleteRegistry(uint32_t root, const std::string& key, const std::string& name);
// set_registry N 0x100f3840 (stub 0x10002c6b): RegCreateKeyExA (KEY_ALL_ACCESS), REG_SZ of
// length + 1 bytes; false when the key cannot be made
bool setRegistry(uint32_t root, const std::string& key, const std::string& name, const std::string& value);
// update_registry N 0x100f3910 (stub 0x10001311): delete_registry when get_registry has a value,
// then set_registry
bool updateRegistry(uint32_t root, const std::string& key, const std::string& name, const std::string& value);
// add_registry N 0x100f3a40 (stub 0x10001f9b): update_registry with the same arguments
bool addRegistry(uint32_t root, const std::string& key, const std::string& name, const std::string& value);
// delete_registry_key N 0x100f36a0 (stub 0x100077b1): opened KEY_READ (false when it is not
// there), RegQueryInfoKeyA's subkey count, each subkey from the last one down deleted the same
// way (one failing: false), then RegDeleteKeyA(root, key)
bool deleteRegistryKey(uint32_t root, const std::string& key);
// get_full_bmweb_path N 0x100f3ad0 (stub 0x10004ef3): HKCU ...\BlooMooWeb Path, with a '\' added
// unless GetAt(length - 1) is one, then File. an empty Path reads the byte before its buffer
// (GetAt(-1) with length 0: the strict build stops; here it is taken as not '\')
std::string fullBmwebPath();

// the folder the runner's _chdir goes to (DAT_10468ff4, the cd path): a sandbox under the save
// root, a logical vfs folder. nothing is read or written outside it
const char* sandbox();
// CFolder::IsDirectory N 0x100f7a60 (stub 0x1000316b) through CFile::findFirst N 0x100f5c10:
// the name found and its attribute's directory bit. the vfs has files only, so a folder of the
// sandbox is there when a file is in it
bool isDirectory(const std::string& name);

// CBlooMooWEB::install N 0x100f3c30 (stub 0x10004917; W 0x100f3cb0) as SYSTEM's install N
// 0x10093620 calls it: (null, game, fullName, "http://aidemmedia.pl"). the key is
// "Software\AidemMedia\BlooMooWeb\" + game. the folder game there with an InstallTime: nothing.
// else GetCurrentDirectoryA; a callback (param 1): its vt 0 (url, game + ".pik"), both CXStrings
// by value; false: every string freed, install returns false with nothing extracted or written.
// then CSelfExtract(game + ".pik") ReadTOC and ExtractFiles into the current folder, remove(game +
// ".pik"), then HKCU TimesPlayed "0", TotalTime "0", InstallTime the _time64 low dword as "%d",
// FullName; HKLM "...\Uninstall\BlooMooWEB_" + game: DisplayName "BlooMooWEB - " + game,
// UninstallString get_full_bmweb_path + " -uninstall -game " + game. returns
// IsDirectory(game). the extract and the remove are refused here: nothing is written or
// deleted, the strict build stops at the first
// the callback's interface (its vt 0 the only slot install calls). xrefs: the body's only
// reference is its stub 0x10004917, whose references are SYSTEM's install N 0x100936eb (null)
// and the export table 0x101d16a0: no dll or exe code passes one, so the branch is unreachable
// in RiKN/RiKwA
struct InstallCallback {
    virtual ~InstallCallback() = default;
    virtual bool fetch(const std::string& url, const std::string& file) = 0;
};
bool install(const std::string& game, const std::string& fullName, const std::string& url, int64_t now,
             InstallCallback* callback = nullptr);
// CBlooMooWEB::uninstall N 0x100f4360 (stub 0x10004138; W 0x100f43e0) as SYSTEM's uninstall N
// 0x10093780 calls it (game): the folder HKCU BlooMooWeb Path + "\" + game, sprintf'd into a
// buffer (the path is the format) with a second terminator, SHFileOperationA(FO_DELETE,
// FOF_NOCONFIRMATION), _rmdir; then the values Path, File, Lang, FullName, Version of
// "...\BlooMooWeb\" + game and the key, then DisplayName and UninstallString of
// "...\Uninstall\BlooMooWEB_" + game (HKLM) and that key. the folder delete is refused here:
// nothing is deleted, the strict build stops
void uninstall(const std::string& game);

}
