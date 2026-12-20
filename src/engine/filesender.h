#pragma once
// CFileSender_Manager and the entry it makes (net's file sender): add_file, remove_file, tick and
// the entry's get_msg and send, over the CNetMessage forms of objects/net.h. N and W the same code.
// unreachable in RiKN/RiKwA: every function has no reference but the export table (Difference
// 8F); the socket is an interface (no port code opens one for it)
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bloomoo::engine {

// the CXSocket an entry sends through: vt 0x3c send(CNetMessage*), the message's buffer here
struct FileSenderSocket {
    virtual ~FileSenderSocket() = default;
    virtual void send(const std::string& buf) = 0;
};

// CFileSender_Entry (100 bytes): +0x10 the socket, +0x14 the flags, +0x18 the id, the CXStrings
// +0x1c, +0x2c, +0x3c, +0x4c the CFile (its read: null when the open failed), +0x50..+0x60 0
struct FileSenderEntry {
    FileSenderSocket* socket = nullptr;
    int32_t flags = 0;
    int32_t id = 0;
    std::string a, b, c;
    std::optional<std::string> file;
    int32_t x50 = 0, x54 = 0, x58 = 0, x60 = 0;
    std::vector<char> x5c;  // +0x5c, new[] of +0x54 bytes the file is read into

    // get_msg N 0x100e4340 / W 0x100e43c0: +0x50 0: +0x54 = +0x50 = the file's Length (vt 0x28),
    // a CNetFileResponseMessage(socket, +0x14, +0x18, +0x50, +0x54), +0x5c a new[+0x54], the file
    // read into it (vt 0x3c), the response returned (an empty file leaves +0x50 0: every call is
    // another response and another buffer); else n = +0x54 - +0x60 capped at 0x2800, n <= 0:
    // null, else a CNetFileDataMessage(socket, +0x14, +0x18, 0, +0x60, n, +0x5c + +0x60) and
    // +0x60 += n. a failed open (+0x4c null) is a call through null: strictCrash, the guard null
    std::optional<std::string> getMsg();
    // send N 0x100e44d0 / W 0x100e4550: get_msg; a message: the socket's vt 0x3c with it; true
    // when there was one (a null socket: strictCrash, the guard sends nothing)
    bool send();
};

struct FileSenderManager {
    // CFileSender_Manager() N 0x100e4500: +0 a new CHashtable(0x65, ...); ~ N 0x100e45b0 deletes it
    std::map<int32_t, std::unique_ptr<FileSenderEntry>> table;
    // CFileSender_Manager::unique_id (0x1024b26c, 0 in the image)
    static int32_t& uniqueId();
    // CFileSender_Manager::add_file N 0x100e45d0 / W 0x100e4650
    void addFile(FileSenderSocket* socket, int32_t flags, const std::string& a, const std::string& b, const std::string& c);
    // CFileSender_Manager::remove_file(id) N 0x100e47c0 / W 0x100e4840: the entry under a new
    // CInteger(id) (CHashtable::get), removed by value (CHashtable::remove) and deleted; the
    // CInteger deleted. unreachable in RiKN/RiKwA: no reference but the export table
    void removeFile(int32_t id) { table.erase(id); }
    // tick N 0x100e4890 / W 0x100e4910: the hashtable's elements (getElements, +0x34, cloned by
    // its vt 0x18: put order, the ids rising), each one's get_msg: null: removed from the table
    // by value and deleted (vt 0 (1)); a message: the entry's socket vt 0x3c with it (the
    // message never freed); the clone deleted
    void tick();
};

}
