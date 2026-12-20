#pragma once
// names of files on the host are utf-8 on every platform: sdl gives and takes utf-8, and std::filesystem reads a
// narrow string as utf-8 on macos, linux, the web and, with gcc's libstdc++, on windows whatever the code page.
// windows' c runtime does not (fopen, stat and main's argv are in the ansi code page, which cannot hold every
// name): what the runner needs of it goes through the wide calls here
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

namespace bloomoo::platform {

// a path sdl gave (SDL_GetPrefPath, SDL_GetBasePath, SDL_GetUserFolder, a file dialog's answer); null: ""
std::string fromSdlPath(const char* utf8);
// the user's application data folder for this name, <pref path>/rebloomoo/<name>/ (SDL_GetPrefPath, which makes it);
// "" when sdl has none. BLOOMOO_NOPREF (the checks, tests/shell/saveroot_test.sh): a run that asks for it stops with
// "pref path asked: <name>" and exit code 70, before anything is made
std::string prefPath(const char* name);
// a path for sdl (a file dialog's start folder)
std::string toSdlPath(const std::string& host);

// a host path as std::filesystem's, and its text back (generic_: with '/'), utf-8 both ways. std::filesystem reads a
// narrow string as utf-8 everywhere but in llvm-mingw's libc++ (the windows 7 build, msvcrt), where it is the ansi
// code page's: a host path (a folder or file the system, sdl or the command line named) goes through these, not
// through path(std::string) and .string(). a game's own names under it stay narrow strings as they were
std::filesystem::path hostFsPath(const std::string& utf8);
std::string hostPathText(const std::filesystem::path& p);
std::string hostPathGeneric(const std::filesystem::path& p);

// fopen of a host path
std::FILE* openHostFile(const std::string& path, const char* mode);
// a host file's time of change (stat's st_mtime); false when there is no such file
bool hostFileDate(const std::string& path, std::time_t& date);
// main's arguments: as they are; on windows the command line's, as utf-8
std::vector<std::string> hostArgs(int argc, char** argv);

// the file or folder of this name in dir, whatever the case of its letters (ascii: the games' own names), as
// the disk spells it; "" when there is none. the name as given goes first. disks of windows and macos do not
// tell the cases apart, linux's do
std::string nameNoCase(const std::string& dir, const std::string& name);

}
