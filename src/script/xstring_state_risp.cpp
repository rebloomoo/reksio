// risp's strtok place (xstring_risp.cpp, getTokenRisp) in a save state (engine/state/registry.h): a "first" call of
// one pass and a "next" call of a later one share it
#include "engine/state/registry.h"
#include "script/xstring.h"

namespace bloomoo::engine::state {

// version 1: the text, the place of the next token (-1: none left)
void registerTokenStateRisp(Registry& reg) {
    GameIo g;
    g.name = "xstring_risp";
    g.game = "risp";
    g.save = [](SaveCtx&, Writer& w) {
        const script::TokenPlaceRisp& p = script::tokenPlaceRisp();
        w.str(p.buf);
        w.i64(p.pos == std::string::npos ? -1 : (int64_t)p.pos);
    };
    g.load = [](LoadCtx&, Reader& r) {
        script::TokenPlaceRisp& p = script::tokenPlaceRisp();
        std::string buf = r.str();
        int64_t pos = r.i64();
        if (r.bad) return;
        p.buf = std::move(buf);
        p.pos = pos < 0 ? std::string::npos : (size_t)pos;
    };
    reg.game(std::move(g));
}

}
