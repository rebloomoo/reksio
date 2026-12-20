#include "engine/filesender.h"

#include "objects/behaviour.h"
#include "objects/net.h"
#include "platform/vfs.h"

#include <vector>

namespace bloomoo::engine {

int32_t& FileSenderManager::uniqueId() {
    static int32_t id = 0;
    return id;
}

// add_file(socket, flags, a, b, c), the CXStrings by value: unique_id + 1 (the static); a new
// CFileSender_Entry; a first new CInteger(id) that nothing keeps or frees (a leak: no port
// effect); +0x14 the flags, +0x10 the socket, +0x18 the id, +0x1c = a, +0x2c = b, +0x3c = c;
// +0x4c a new CFile(0, c, 0x11 "rb") (no window: the name as given); +0x50..+0x60 0; put into the
// hashtable under a second new CInteger(id)
void FileSenderManager::addFile(FileSenderSocket* socket, int32_t flags, const std::string& a, const std::string& b,
                                const std::string& c) {
    int32_t id = ++uniqueId();
    auto e = std::make_unique<FileSenderEntry>();
    e->flags = flags;
    e->socket = socket;
    e->id = id;
    e->a = a;
    e->b = b;
    e->c = c;
    e->file = platform::vfs().readPlain(c);
    table[id] = std::move(e);
}

std::optional<std::string> FileSenderEntry::getMsg() {
    if (x50 == 0) {
        if (!file) {
            if (objects::strictMode()) objects::strictCrash("CFileSender_Entry::get_msg 0x100e4340 (Length of a null CFile)");
            return std::nullopt;
        }
        x54 = x50 = (int32_t)file->size();
        std::string msg = objects::net::fileResponseMessage(flags, id, x50, x54);
        x5c.assign(file->begin(), file->end());
        return msg;
    }
    int32_t n = x54 - x60;
    if (n > 0x2800) n = 0x2800;
    else if (n <= 0) return std::nullopt;
    std::string msg = objects::net::fileDataMessage(flags, id, 0, x60, n, x5c.data() + x60);
    x60 += n;
    return msg;
}

bool FileSenderEntry::send() {
    std::optional<std::string> m = getMsg();
    if (m) {
        if (!socket) {
            if (objects::strictMode()) objects::strictCrash("CFileSender_Entry::send 0x100e44d0 (vt 0x3c of a null socket)");
        } else {
            socket->send(*m);
        }
    }
    return m.has_value();
}

void FileSenderManager::tick() {
    std::vector<FileSenderEntry*> elements;
    for (auto& [k, e] : table) elements.push_back(e.get());
    for (FileSenderEntry* e : elements) {
        std::optional<std::string> m = e->getMsg();
        if (!m) {
            for (auto it = table.begin(); it != table.end(); ++it)
                if (it->second.get() == e) {
                    table.erase(it);
                    break;
                }
            continue;
        }
        if (!e->socket) {
            if (objects::strictMode()) objects::strictCrash("CFileSender_Manager::tick 0x100e4890 (vt 0x3c of a null socket)");
            continue;
        }
        e->socket->send(*m);
    }
}

}
