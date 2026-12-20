#include "engine/filereceiver.h"

#include "objects/behaviour.h"
#include "objects/net.h"

#include <algorithm>
#include <cstring>

namespace bloomoo::engine {

namespace {
void refuse(const char* what) {
    if (objects::strictMode()) objects::strictCrash(what);
}

std::string joinFolder(const std::string& cwd, const std::string& d) {
    if (d.size() > 1 && d[1] == ':') return d;
    return cwd.empty() ? d : cwd + "\\" + d;
}

int32_t dword(const std::string& b, size_t at) {
    uint32_t v = 0;
    for (size_t k = 0; k < 4; k++)
        if (at + k < b.size()) v |= (uint32_t)(uint8_t)b[at + k] << (8 * k);
    return (int32_t)v;
}
}  // namespace

int RefusedFileReceiverOs::chdir(const std::string& dir) {
    refuse("_chdir (refused: CFileReceiver_Entry::save_file 0x100e39d0)");
    std::string p = joinFolder(cwd, dir);
    if (!folders.count(p)) return -1;
    cwd = p;
    return 0;
}

int RefusedFileReceiverOs::mkdir(const std::string& dir) {
    refuse("_mkdir (refused: CFileReceiver_Entry::save_file 0x100e39d0)");
    std::string p = joinFolder(cwd, dir);
    if (!folders.insert(p).second) return -1;
    return 0;
}

bool RefusedFileReceiverOs::writeFile(const std::string&, const std::vector<uint8_t>&) {
    refuse("CFile(0, name, 0x16) (refused: CFileReceiver_Entry::save_file 0x100e39d0)");
    return false;
}

FileReceiverOs& refusedFileReceiverOs() {
    static RefusedFileReceiverOs o;
    return o;
}

FileMessage FileMessage::parse(const std::string& buf) {
    FileMessage m;
    m.type = dword(buf, 0);
    m.f24 = dword(buf, 8);
    m.f28 = dword(buf, 0xc);
    m.f2c = dword(buf, 0x10);
    m.f30 = dword(buf, 0x14);
    m.f34 = dword(buf, 0x18);
    if (buf.size() > 0x1c) m.data = buf.substr(0x1c);
    return m;
}

bool FileReceiverEntry::received(const FileMessage& m) {
    if (m.type == 9) {
        x18 = m.f28;
        x4c = m.f2c;
        size = m.f30;
        x54 = 0;
        // new[](size): the size as an unsigned count
        buffer.emplace((size_t)(uint32_t)size, 0);
        return true;
    }
    if (m.type == 10) {
        int32_t off = m.f30, n = m.f34;
        if (!buffer) {
            refuse("CFileReceiver_Entry::received 0x100e3940 (memcpy into a null buffer)");
        } else if (n != 0) {
            const uint64_t end = (uint64_t)(uint32_t)off + (uint32_t)n;
            if (off < 0 || n < 0 || end > buffer->size() || (size_t)n > m.data.size()) {
                refuse("CFileReceiver_Entry::received 0x100e3940 (memcpy past the buffer or the message)");
            } else {
                std::memcpy(buffer->data() + off, m.data.data(), (size_t)n);
            }
        }
        got = (int32_t)((uint32_t)got + (uint32_t)n);
        return got < size;
    }
    return true;
}

void FileReceiverEntry::saveFile(FileReceiverOs& os) {
    for (const std::string* d : {&a, &b}) {
        if ((int)d->size() > 0 && os.chdir(*d) != 0) {
            os.mkdir(*d);
            os.chdir(*d);
        }
    }
    std::vector<uint8_t> data;
    if (buffer && size > 0) data.assign(buffer->begin(), buffer->begin() + std::min<size_t>(buffer->size(), (size_t)size));
    if (!os.writeFile(c, data) && size > 0) {
        // Write's fwrite on the null FILE of a failed open
        refuse("CFile::Write 0x100f51a0 (fwrite of a failed open)");
    }
}

int32_t& FileReceiverManager::uniqueId() {
    static int32_t id = 0;
    return id;
}

int32_t FileReceiverManager::addFile(FileSenderSocket* socket, const std::string& a, const std::string& b, const std::string& c) {
    int32_t id = ++uniqueId();
    auto e = std::make_unique<FileReceiverEntry>();
    e->socket = socket;
    e->id = id;
    e->x18 = -1;
    e->a = a;
    e->b = b;
    e->c = c;
    table[id] = std::move(e);
    std::string msg = objects::net::fileRequestMessage(id, a, b, c);
    if (!socket)
        refuse("CFileReceiver_Manager::add_file 0x100e3bc0 (vt 0x3c of a null socket)");
    else
        socket->send(msg);
    return id;
}

void FileReceiverManager::received(const std::string& buf, FileReceiverOs& os) {
    FileMessage m = FileMessage::parse(buf);
    int32_t id = m.f24;
    auto it = table.find(id);
    if (it == table.end()) return;
    FileReceiverEntry* e = it->second.get();
    if (e->received(m)) return;
    bool keep;
    if (!listener) {
        refuse("CFileReceiver_Manager::received 0x100e3e90 (vt 0 of a null listener)");
        keep = false;
    } else {
        keep = listener->done(e);
    }
    if (!keep) e->saveFile(os);
    removeFile(id);
}

}
