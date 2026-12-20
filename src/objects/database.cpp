#include "objects/database.h"

#include "engine/game.h"

#include "engine/paths.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

namespace bloomoo::objects {

Database::Database(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "", TDatabase) {
    if (!e) return;
    modelName = e->get("MODEL");
    initHandlers(c, e);
}

// CMC_Database::init 0x10007513 (body 0x10050880): the model looked up (+0x58), then
// CMC_Structure(NAME + "_CURSOR") 0x10006f28, a structure without fields (an empty vector of
// 0x65), added to the container. it gets fields only from map 0x10003a94 (the row's own), so
// before the first LOAD / SELECT / FIND that maps a row, a STRUCT SET from it reads past its
// empty list (WYKOPALISKA without its level file: the dll dies in STLEVEL^SET("DBLEVEL_CURSOR"))
void Database::init() {
    model = container_ ? dynamic_cast<Structure*>(container_->getObject(modelName)) : nullptr;
    if (container_)
        cursorStruct = static_cast<Structure*>(
            container_->adopt(std::make_unique<Structure>(container_, name_ + "_CURSOR")));
    Object::init();
}

std::string Database::resolve(const std::string& file) const {
    return engine::resolveFile(file, container_ ? container_->fileDir() : "");
}

void Database::mapCursor() {
    if (cursorStruct && cursor >= 0 && cursor < (int)rows.size()) cursorStruct->map(*rows[cursor]);
}

// load N 0x10051070 / W 0x100514f0 (same): CFile opened "rt" (mode 9); while !eof (feof != 0):
// getLine, a CXString(char*) of fgets(buf, 0x2800) ("" when fgets fails); stored length > 0: the
// model's clone (vt 0x18), fromString (vt 0xe8), added. rows add up to what is there; then with
// rows the cursor is row 0. text mode: CRLF reads as LF and 0x1A ends the file. a line of 10239
// bytes or more comes in two reads (two rows); a NUL ends the CXString there (a line starting with
// one makes no row); a null model is a call through null
void Database::load(const std::string& file) {
    auto data = platform::vfs().read(resolve(file));
    if (data) {
        std::string text;
        text.reserve(data->size());
        for (size_t i = 0; i < data->size(); i++) {
            const char c = (*data)[i];
            if (c == 0x1a) break;
            if (c == '\r' && i + 1 < data->size() && (*data)[i + 1] == '\n') continue;
            text += c;
        }
        size_t i = 0;
        bool eof = false;
        while (!eof) {
            // fgets 0x2800: at most 0x27ff bytes, through the newline; a read that runs into the end
            // sets the eof flag, and one with nothing left fails ("")
            std::string got;
            if (i >= text.size()) {
                eof = true;
            } else {
                while (got.size() < 0x27ff) {
                    if (i >= text.size()) {
                        eof = true;
                        break;
                    }
                    const char c = text[i++];
                    got += c;
                    if (c == '\n') break;
                }
            }
            const std::string line = got.c_str();  // CXString(char*): up to the first NUL
            if (line.empty()) continue;
            if (!model) {
                if (strictMode()) strictCrash("CMC_Database::load 0x10051070 (the model is null)");
                auto row = std::make_unique<Structure>(container_, "");
                row->fromString(line);
                rows.push_back(std::move(row));
                continue;
            }
            auto row = model->cloneStruct(container_, model->name());
            row->fromString(line);
            rows.push_back(std::move(row));
        }
    }
    // select(0) (N inlines it; riwc 0x10064550 calls it)
    if (!rows.empty()) select(0);
}

// save N 0x10050bc0 / W 0x10051040 (same): CFile opened "w+t" (mode 0xe); per row vt 0x1c
// toString, += "\n" (operator+=(char*)), Write(buffer, +4). text mode makes each LF a CRLF. past a
// padded field +4 runs over bytes the heap left (a NUL first): strict stops, the default writes 0
void Database::save(const std::string& file) {
    std::string out;
    bool foreign = false;
    for (auto& r : rows) {
        CxBuf b = r->toBuffer();
        cxAppendCStr(b, "\n");
        const std::string bytes = cxBytes(b);
        foreign = foreign || b.foreign;
        for (char c : bytes) {
            if (c == '\n') out += '\r';
            out += c;
        }
    }
    if (foreign && strictMode()) strictCrash("CMC_Database::save 0x10050bc0 / 0x10051040 (heap bytes after a padded field)");
    platform::vfs().write(resolve(file), out);
}

// next N 0x10050d80 / prev N 0x10050de0: the cursor stepped, then select's body inlined; riwc's next 0x10064870
// and prev 0x100648a0 call its select 0x10064840
void Database::next() {
    cursor = cursor == (int)rows.size() - 1 ? 0 : cursor + 1;
    select(cursor);
}

void Database::prev() {
    cursor = cursor == 0 ? (int)rows.size() - 1 : cursor - 1;
    select(cursor);
}

void Database::select(int i) {
    if (auto own = engine::game().databaseSelect) return own(*this, i);
    if (i < 0 || i >= (int)rows.size()) return;
    cursor = i;
    mapCursor();
}

// field lookup by getField(CXString) 0x10006785; a row without the field is a call through null
int Database::find(const std::string& fieldName, const Value& v, int start) {
    if (start < 0) {
        // rows[start] read before the vector
        if (strictMode()) strictCrash("CMC_Database::find 0x10050e40");
        start = 0;
    }
    for (int i = start; i < (int)rows.size(); i++) {
        Variable* f = rows[i]->getField(fieldName);
        if (!f) {
            if (strictMode()) strictCrash("CMC_Database::find 0x10050e40");
            continue;
        }
        if (f->value().equals(v)) {
            if (cursorStruct) cursorStruct->map(*rows[i]);
            return i;
        }
    }
    return -1;
}

// the rows of a copy of the list are tested, matches leave the real one (not deleted there)
void Database::remove(const std::string& fieldName, const Value& v) {
    for (size_t i = 0; i < rows.size();) {
        Variable* f = rows[i]->getField(fieldName);
        if (!f) {
            if (strictMode()) strictCrash("CMC_Database::remove 0x10050a90");
            i++;
            continue;
        }
        if (f->value().equals(v)) rows.erase(rows.begin() + (long)i);
        else i++;
    }
}

// removeAll N 0x10050b70 / W 0x10050ff0: every row deleted, the vector emptied; +0x5c and the
// cursor's field pointers stay (freed until the next map)
void Database::removeAll() {
    rows.clear();
    if (cursorStruct && cursorStruct->mapped) cursorStruct->dangling = true;
}

// getName of what getParameterString 0x10001730 gives: the argument itself when it is a string
// variable (its name, not its value); a literal or a converted argument is a pooled temporary,
// which resolve 0x10003364 gives a value and no name
std::string parameterStringName(const script::Value& arg) {
    return arg.var && arg.type == script::VType::Str ? arg.var->name() : "";
}

// the dll reads arguments past the parameter vector
static bool missing(const script::Args& a, size_t n, const char* fn) {
    if (a.size() >= n) return false;
    if (strictMode()) strictCrash(fn);
    return true;
}

// CMC_Database_Runner::run 0x100062a8
Value Database::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    auto argInt = [&](size_t i) { return i < a.size() ? a[i].toInt() : 0; };
    // load 0x10003bf2 / save 0x10006640
    if (m == "LOAD") {
        if (missing(a, 1, "CMC_Database_Runner::load 0x10051340")) return {};
        return load(a[0].toStr()), Value{};
    }
    if (m == "SAVE") {
        if (missing(a, 1, "CMC_Database_Runner::save 0x10051380")) return {};
        return save(a[0].toStr()), Value{};
    }
    if (m == "NEXT") return next(), Value{};
    if (m == "PREV") return prev(), Value{};
    // select 0x10005dee
    if (m == "SELECT") {
        if (missing(a, 1, "CMC_Database_Runner::select 0x10051470")) return {};
        return select(argInt(0)), Value{};
    }
    // run case 5
    if (m == "REMOVEALL") return removeAll(), Value{};
    // getRowsNo 0x10005d85 / getIndex 0x10005df3 (+0x5c)
    if (m == "GETROWSNO") return Value::ofInt((int)rows.size());
    if (m == "GETCURSORPOS") return Value::ofInt(cursor);
    // find 0x100014ec: (field, value, start row)
    if (m == "FIND") {
        if (missing(a, 3, "CMC_Database_Runner::find 0x100513e0")) {
            if (a.size() < 2) return Value::ofInt(-1);
        }
        // getParameterString 0, getParameterInteger 2, then getParameter 1 (rikn 0x100513fb / 0x10051409 /
        // 0x1005141d, riwc 0x10064ee8.., ric 0x1005fd48..)
        const std::string field = a[0].toStr();
        const int start = argInt(2);
        const Value value = a[1];
        return Value::ofInt(find(field, value, start));
    }
    // remove 0x100035f3: (field, value)
    if (m == "REMOVE") {
        if (missing(a, 2, "CMC_Database_Runner::remove 0x100512e0")) return {};
        // getParameterString 0, then getParameter 1 (rikn 0x100512f1 / 0x100512ff)
        const std::string field = a[0].toStr();
        const Value value = a[1];
        remove(field, value);
        return {};
    }
    // add 0x10001410 -> 0x100061bd: a copy of the named structure, renamed "", appended.
    // insertAt 0x100062f3 -> 0x10006276: (index, name). a missing structure is cloned through null.
    // the runner's insertAt N 0x10051540 / W 0x100519c0 (same) takes getName of getParameterString(1)
    // on both dlls, as RiKN's add does; add splits per game (W takes the value)
    if (m == "ADD" || m == "INSERTAT") {
        size_t ni = m == "ADD" ? 0 : 1;
        if (missing(a, ni + 1, "CMC_Database_Runner::add/insertAt")) return {};
        std::string sname = ni == 0 ? engine::game().databaseAddName(a[0]) : parameterStringName(a[1]);
        Structure* src = ctx.cont ? dynamic_cast<Structure*>(ctx.cont->getObject(sname)) : nullptr;
        if (!src) {
            if (strictMode()) strictCrash("CMC_Database::add/insertAt");
            return {};
        }
        auto row = src->cloneStruct(container_, "");
        if (m == "ADD") {
            rows.push_back(std::move(row));
            return {};
        }
        int at = argInt(0);
        if (at < 0 || at > (int)rows.size()) {
            if (strictMode()) strictCrash("CXVector::insertAt from CMC_Database::insertAt 0x10050f30");
            return {};
        }
        rows.insert(rows.begin() + at, std::move(row));
        return {};
    }
    // removeAt 0x10004a98 -> 0x10002cf2: rows[i] read unchecked, deleted and removed when set
    if (m == "REMOVEAT") {
        if (missing(a, 1, "CMC_Database_Runner::removeAt 0x10051510")) return {};
        int at = argInt(0);
        if (at >= 0 && at < (int)rows.size()) rows.erase(rows.begin() + at);
        else if (strictMode()) strictCrash("CMC_Database::removeAt 0x10050f80");
        return {};
    }
    return Object::call(ctx, m, a);
}

}
