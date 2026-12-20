#pragma once
// CFileReceiver_Manager (dtor, add_file, received, its default-ctor closure) and the entry's
// received and save_file: net's receiving side of a file transfer. N and W the same code (masked).
// the socket is filesender.h's interface; save_file's _chdir / _mkdir and its file go through
// FileReceiverOs, whose port implementation refuses each call (strictCrash under BLOOMOO_STRICT=1)
// and keeps a virtual process folder for the guard: no real folder changes, nothing is made or
// written. unreachable in RiKN/RiKwA: no reference but the export table
#include "engine/filesender.h"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace bloomoo::engine {

struct FileReceiverOs {
    virtual ~FileReceiverOs() = default;
    virtual int chdir(const std::string& dir) = 0;  // _chdir: 0, -1
    virtual int mkdir(const std::string& dir) = 0;  // _mkdir: 0, -1
    // CFile(0, name, 0x16 "w+b") in the process folder, then Write(data, n) (fwrite when n > 0):
    // false when the open failed
    virtual bool writeFile(const std::string& name, const std::vector<uint8_t>& data) = 0;
};
// the refusing one: each call a strict stop; the guard's folders are a set of names made by mkdir
// and the process folder a name in it ("" at the start); the open of the file fails
struct RefusedFileReceiverOs : FileReceiverOs {
    std::set<std::string> folders;
    std::string cwd;
    int chdir(const std::string& dir) override;
    int mkdir(const std::string& dir) override;
    bool writeFile(const std::string& name, const std::vector<uint8_t>& data) override;
};
FileReceiverOs& refusedFileReceiverOs();

// a received CNetFileResponseMessage (type 9) or CNetFileDataMessage (type 10) as the (name, raw)
// ctors N 0x10074210 / 0x100742d0 lay it out: +4 the type (dword 0), +0x24..+0x34 the dwords at
// 8, 0xc, 0x10, 0x14, 0x18, +0x38 the bytes from 0x1c
struct FileMessage {
    int32_t type = 0;
    int32_t f24 = 0, f28 = 0, f2c = 0, f30 = 0, f34 = 0;
    std::string data;
    static FileMessage parse(const std::string& buf);
};

// CFileReceiver_Entry (0x60): +0x10 the socket, +0x14 the id, +0x18, the CXStrings +0x1c, +0x2c,
// +0x3c (a folder, a folder, the file name), +0x4c, +0x50 the size, +0x54, +0x58 the buffer, +0x5c
// the bytes received
struct FileReceiverEntry {
    FileSenderSocket* socket = nullptr;
    int32_t id = 0;
    int32_t x18 = -1;
    std::string a, b, c;
    int32_t x4c = 0, size = 0, x54 = 0;
    std::optional<std::vector<uint8_t>> buffer;  // +0x58, null until a response
    int32_t got = 0;                              // +0x5c

    // received(CNetMessage*) N 0x100e3940 / W 0x100e39c0: type 9: +0x18 = +0x28, +0x4c = +0x2c,
    // +0x50 = +0x30, +0x54 0, +0x58 a new[+0x50], true; type 10: memcpy(+0x58 + the message's
    // +0x30, +0x38, +0x34) (no bound: a null buffer or a copy past it is a strict stop, the guard
    // copies what fits), +0x5c += +0x34, +0x5c < +0x50; any other type: true
    bool received(const FileMessage& m);
    // save_file N 0x100e39d0 / W 0x100e3a50: +0x1c with a length: _chdir to it, failing: _mkdir and
    // _chdir again; the same for +0x2c; a new CFile(0, +0x3c, 0x16), its Write(+0x58, +0x50) (vt
    // 0x40: fwrite of a failed open is msvcr80's invalid parameter, strict stop), deleted
    void saveFile(FileReceiverOs& os = refusedFileReceiverOs());
};

// the listener's vt 0 (entry): true keeps save_file from running
struct FileReceiverListener {
    virtual ~FileReceiverListener() = default;
    virtual bool done(FileReceiverEntry* e) = 0;
};

struct FileReceiverManager {
    // +0 a CHashtable(0x65, ...) of entries under CInteger ids, +4 the listener (ctor N 0x100e3b00)
    std::map<int32_t, std::unique_ptr<FileReceiverEntry>> table;
    FileReceiverListener* listener = nullptr;
    // the default-ctor closure N 0x100e3fa0 / W 0x100e4020: CFileReceiver_Manager(null)
    FileReceiverManager() = default;
    explicit FileReceiverManager(FileReceiverListener* l) : listener(l) {}
    // ~CFileReceiver_Manager N 0x100e3ba0 / W 0x100e3c20: the hashtable's vt 0 (1) when set, +0 = 0
    // (memory only)
    ~FileReceiverManager() = default;
    // CFileReceiver_Manager::unique_id (0x1024b268, 0 in the image)
    static int32_t& uniqueId();
    // add_file(socket, a, b, c) N 0x100e3bc0 / W 0x100e3c40: unique_id + 1; a new entry (+0x10 the
    // socket, +0x14 the id, +0x18 -1, +0x1c a, +0x2c b, +0x3c c, +0x4c..+0x5c 0) put under a new
    // CInteger(id); a new CNetFileRequestMessage(socket, id, a, b, c) through the socket's vt 0x3c
    // (a null socket: strict stop, the guard sends nothing); the id back
    int32_t addFile(FileSenderSocket* socket, const std::string& a, const std::string& b, const std::string& c);
    // received(CNetMessage*) N 0x100e3e90 / W 0x100e3f10: the id = the message's +0x24 (the same
    // field on both sides of the type 9 test); the entry under a new CInteger(id); found and its
    // received false: the listener's vt 0 (entry) (a null listener, the default-ctor closure's:
    // strict stop, the guard false), false: save_file; then remove_file(id); the CInteger deleted
    void received(const std::string& buf, FileReceiverOs& os = refusedFileReceiverOs());
    // remove_file(id) N 0x100e3dc0 / W 0x100e3e40: the entry removed and deleted
    void removeFile(int32_t id) { table.erase(id); }
};

}
