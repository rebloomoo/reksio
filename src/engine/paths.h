#pragma once
// maps script file names onto logical vfs paths (CPath::resolveFileName + CFolder rules)
#include <string>

namespace bloomoo::engine {

struct GameFolders {
    std::string data = "dane";
    std::string common = "common";
    std::string wavs = "wavs";
};

GameFolders& folders();

// CWindow::GetSoundFXPath N 0x1000f480 / W 0x1000f4c0: a copy of +0x84 (SetSoundFXPath's Wavs
// folder). unreachable in RiKN/RiKwA: no reference but the export table
inline std::string soundFXPath() { return folders().wavs; }

// scene/episode PATH value (e.g. GAME\PRZYGODA\START) -> logical directory
// (CMC_Scene::initialize 0x10005407 chdir)
std::string containerDir(const std::string& pathValue);

// CPath::resolveFileName 0x10006573: "$X" / "&X" are game-root relative, "a?b" is dir/a/b,
// otherwise relative to dir (the scene's current directory)
std::string resolveFile(const std::string& name, const std::string& dir);
// resolveFile without CFile::Open's W "~" branch: CPath::resolveFileName and the current folder
std::string resolveName(const std::string& name, const std::string& dir);

// CWindow::getCDPath: the folder preinitializeApplication 0x100172c0 changed into, under the
// start-up folder: "" unless the command line or SUBDIR names one. resolveFileName's "$" is on it
std::string& cdPath();

// CPath::resolveFileNameEx N 0x100fb0b0 / W 0x100fb900: resolveFileName with CWindow::rootPath (the
// start-up folder, the port's root) in place of the cd path
std::string resolveFileEx(const std::string& name, const std::string& dir);

// CLanguageOSVer+4, the language subfolder (getSubFolder of the system's or SETLANGUAGE's id);
// "" for none. the application sets it
std::string& languageFolder();

// CLanguageOSVer::getLocalFileName N 0x100f91c0 / W 0x100f9910 for a logical path as CFile::Open
// hands it over: with a language folder, dir/<folder>/file when that opens for reading, else
// the path. CFile::Open N 0x100f6600 / W 0x100f68f0 tries that, then the path itself; on the
// port's root (a fixed drive, the cd path the start-up folder) its cd path tries are the same two
std::string localFileName(const std::string& path);

// CFile::getLocalPath N 0x100f5390 / W 0x100f5410 for a name relative to dir (the current
// folder): from the first "Dane" (as written), "COMMON" (as written) or "WAVS" (upper cased) in
// it the rest of the name on rootPath, else the name in dir
std::string localPath(const std::string& name, const std::string& dir);

// CFile::isHdd N 0x100f60d0 / W 0x100f63a0: GetDriveTypeA("X:\") of the name's first byte is
// DRIVE_FIXED. the port's machine has one fixed drive, C: (the drives are the player's in the dll)
bool isHdd(const std::string& name);

// CFile::getPath N 0x100f61c0 / W 0x100f64a0 (CImage::Load's name for a non-.IMG file): the first of
// getLocalFileName(getLocalPath(full)), getLocalFileName(name), getLocalPath(name) and name that opens
// "rb", else "". full is the name when it is a full one (N: ':' at [1]; W: a ':' anywhere), else
// the current folder's. on the port's root the relative tries are the one file resolveFile names; a
// full name with a drive opens nothing here, one with a ':' further on (W) is the name as it is
std::string getPath(const std::string& name, const std::string& dir);

// CWindow::gameProductPath (W 0x10467020): the CWindow ctor W 0x10102f40's extra argument, Rex5's
// ROOTPATH (exeStartup sets it). "" on RiKN and when there is none
std::string& gameProductPath();

// CFile::getNetPath W 0x100f5720 (RiKWA only) for a logical path: getLocalPath with gameProductPath
// in place of rootPath. from the first data, COMMON or WAVS folder in it the rest on gameProductPath
// as written (the "\" test after it never adds one), else the path unchanged
std::string netPath(const std::string& path);

// W's isNet tries (gameProductPath set, RiKWA): fopen of getNetPath's name for a logical path. a
// name it changes is in the ROOTPATH folder, outside the port's root: refused, a strict stop, else
// that fopen fails and the dll goes on. false when no such try is made
bool netOpen(const std::string& path, const char* dllFunction);

// CFile::Open's name for a logical path, the vfs openName hook: W with gameProductPath set first
// tries getNetPath's name (not for a "~" name), then localFileName (paths_net.cpp)
std::string openFileName(const std::string& path);
// resolveFile's last name started with W's "~" (CFile::Open's "~" branch takes no getNetPath)
bool& openTilde();

// CFile::fileExists N 0x100f5ec0 / W 0x100f7040 (no big file): fopen(name, "rb") in the current
// folder. W, when that fails and gameProductPath is set, once more through resolveFileName, the
// full name and getNetPath
bool cfileExists(const std::string& name, const std::string& dir);

// CWindow::GetSoundFXFullPath 0x10004322: always the wavs folder (FILENAME, frame sounds)
std::string resolveSoundFX(const std::string& name);

// CWindow::StartMusic 0x10006ee2: always the game root
std::string resolveMusic(const std::string& name);

}
