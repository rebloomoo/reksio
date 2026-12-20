// the running game's address of a strict message's function. shared code names one dll's address (rikn's N for
// most of it); when another game runs, strictCrash adds that game's address of the same function from
// strictaddr_table.inc, made from the function lists of the six dlls
#include "objects/strictaddr.h"

#include <cstdio>
#include <cstring>

#include "engine/game.h"

namespace bloomoo::objects {

namespace {

struct Other {
    const char* game;
    unsigned addr;
    const char* name;
};

struct Entry {
    const char* key;   // "Name 0xaddr" as the message writes it
    const char* game;  // whose dll the address is
    unsigned func;     // the function there (a thunk's body, or the one an inner address is in)
    bool inner;        // the message names an address inside the function or a thunk
    bool named;        // the function list carries the name (else placed by the file's game)
    Other other[5];
};

const Entry kTable[] = {
#include "objects/strictaddr_table.inc"
};

}

int strictAddrNotes(const char* msg, const char* running, char* out, int size) {
    int len = 0;
    if (size > 0) out[0] = 0;
    for (const Entry& e : kTable) {
        const char* at = std::strstr(msg, e.key);
        if (!at) continue;
        // the key must end at a word boundary: "0x10001523" is not "0x100015230"
        const char end = at[std::strlen(e.key)];
        if ((end >= '0' && end <= '9') || (end >= 'a' && end <= 'f')) continue;
        if (std::strcmp(e.game, running) == 0) continue;
        const Other* hit = nullptr;
        for (const Other& o : e.other)
            if (o.game && std::strcmp(o.game, running) == 0) hit = &o;
        int n;
        if (hit)
            n = std::snprintf(out + len, size - len, "  %s is %s's address%s; in %s's dll: %s%s0x%08x\n", e.key, e.game,
                              e.named ? "" : " (by position)", running, hit->name, *hit->name ? " " : "", hit->addr);
        else
            n = std::snprintf(out + len, size - len, "  %s is %s's address; %s's dll has no row paired with it\n", e.key,
                              e.game, running);
        if (n < 0 || len + n >= size) break;
        len += n;
    }
    return len;
}

void strictAddrPrint(const char* msg) {
    char buf[2048];
    if (strictAddrNotes(msg, engine::game().key, buf, sizeof buf) > 0) std::fputs(buf, stderr);
}

}
