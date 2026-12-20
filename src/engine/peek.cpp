#include "engine/peek.h"

#include "engine/runtime.h"
#include "engine/scene.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/database.h"
#include "objects/structure.h"
#include "objects/variable.h"

#include <cctype>
#include <sstream>

namespace bloomoo::engine {

namespace {
bool sameText(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++)
        if (std::toupper((unsigned char)a[i]) != std::toupper((unsigned char)b[i])) return false;
    return true;
}

// the rows of a database with a field equal to `key`: their other fields
void rowsUnder(const objects::Database* db, const std::string& key, std::vector<std::string>& out) {
    for (auto& row : db->rows) {
        if (!row) continue;
        bool hit = false;
        for (auto& f : row->fields)
            if (f.var && sameText(f.var->value().toStr(), key)) hit = true;
        if (!hit) continue;
        for (auto& f : row->fields)
            if (f.var && !sameText(f.var->value().toStr(), key)) out.push_back(f.var->value().toStr());
    }
}
}

std::vector<std::string> peekValues(Runtime& rt, const std::vector<std::string>& watches) {
    std::vector<std::string> out;
    SceneBase* sc = rt.currentScene();
    objects::Container* from = sc ? static_cast<objects::Container*>(sc) : rt.currentEpisode();
    if (!from) return out;
    for (auto& w : watches) {
        std::istringstream ws(w);
        std::string kind, name, key;
        ws >> kind >> name >> key;
        objects::Object* o = from->getObject(name);
        if (!o) continue;
        if (kind == "var") {
            if (auto* v = dynamic_cast<objects::Variable*>(o)) out.push_back(v->value().toStr());
        } else if (kind == "array") {
            if (auto* a = dynamic_cast<objects::Array*>(o))
                for (auto& it : a->items) out.push_back(it.toStr());
        } else if (kind == "field") {
            if (auto* s = dynamic_cast<objects::Structure*>(o))
                for (auto& f : s->fields)
                    if (f.var && sameText(f.name, key)) out.push_back(f.var->value().toStr());
        } else if (kind == "store") {
            if (auto* db = dynamic_cast<objects::Database*>(o)) rowsUnder(db, key, out);
            else if (auto* c = dynamic_cast<objects::Container*>(o))
                for (auto* x : c->objects())
                    if (auto* db2 = dynamic_cast<objects::Database*>(x)) rowsUnder(db2, key, out);
        }
    }
    return out;
}

}
