#include "objects/container.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "gfx/canvas.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/image.h"
#include "script/xstring.h"

#include <algorithm>
#include <unordered_set>

namespace bloomoo::objects {

Container::Container(Container* parent, std::string name, int type)
    : Object(parent, std::move(name), type), parent_(parent) {}

Container::~Container() {
    if (!keepOnDestroy_) unloadObjects();
}

engine::Engine* Container::engine() const {
    for (const Container* c = this; c; c = c->parent_)
        if (c->engine_) return c->engine_;
    return nullptr;
}

// risp's CHashtable::getElements 0x100228a0: a CXVector of the non-null values (+0x28) from slot 0 to the size
// (+0x18), so slot order, not put order (null when the count +0x1c is 0: the callers' loops then read through null
// only when the table never had a put, which no scene reaches after its initialize)
std::vector<Object*> Container::RiuTable::slotOrder() const {
    std::vector<Object*> out;
    for (size_t i = 0; i < used.size(); i++)
        if (used[i] && values[i]) out.push_back(values[i]);
    return out;
}

Object* Container::getLocal(const std::string& name) const {
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    // risp: CMC_Scene::getObject 0x10038c90 looks the Upper'd name up
    if (engine::game().lineInterp) return riu_.get(engine::game().lineInterpRisp ? script::upper(name) : name);
#endif
    auto it = byName_.find(name);
    return it == byName_.end() || it->second.empty() ? nullptr : it->second.front();
}

// CMC_ObjectsContainer::getObject 0x100062a3
Object* Container::getObject(const std::string& name) const {
    if (Object* o = getLocal(name)) return o;
    Object* o = nullptr;
    // riu's CMC_Scene::getObject 0x100644c0 has no "_0" step: the table, then the parent
    if (script::endsWith(name, "_0") && !engine::game().lineInterp) o = getObject(name.substr(0, name.size() - 2));
    if (o) return o;
    if (parent_) return parent_->getObject(name);
    return nullptr;
}

// CMC_ObjectsContainer::setParent 0x10026190
void Container::setParent(Container* p) {
    // riu's CMC_Scene::setParent 0x100643f0: +0xb0 = p, nothing put (the scene's initialize puts its parents)
    if (engine::game().sceneTablesAtInit) {
        parent_ = p;
        return;
    }
    if (parent_) {
        if (parent_->parent_) removeObject(parent_->parent_).release();
        removeObject(parent_).release();
    }
    parent_ = p;
    if (p) {
        if (p->parent_) addObject(p->parent_, false);
        addObject(p, false);
    }
}

// CMC_ObjectsContainer::getObject(int) 0x10023190
Object* Container::getObjectAt(int index) const {
    if (index >= 0 && index < (int)order_.size()) return order_[index];
    if (guardsOn()) return nullptr;
    strictCrash("CMC_ObjectsContainer::getObject(int) 0x10023190 (out of range)");
}

// CMC_ObjectsContainer::getVariable 0x10002dab
Object* Container::getVariable(const std::string& name) const {
    Object* o = getObject(name);
    if (!o) return nullptr;
    int t = o->type();
    if (t == TBool || t == TDouble || t == TInteger || t == TString) return o;
    return nullptr;
}

// CHashtable::put 0x100062b7: never replaces, the name's chain grows
void Container::put(const std::string& key, Object* o) {
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    // risp: CMC_Scene::addObject 0x10038bc0 puts the object under its Upper'd name (MOUSE's own name is "Mouse")
    if (engine::game().lineInterp) riu_.put(engine::game().lineInterpRisp ? script::upper(key) : key, o);
#endif
    byName_[key].push_back(o);
    table_.put(key, o);
}

// CHashtable::remove 0x10004c46: the first entry holding the object, by value. the dll walks
// its buckets in hash order; an object is under two names only after a class rename, and then
// the chain of its own name is taken first here, then the chain of the name the table gave up, then the
// first name in order (never the order of byName_'s own buckets: that is the c++ library's)
void Container::hashRemove(Object* o) {
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    if (engine::game().lineInterp) riu_.remove(o);
#endif
    std::string tableKey = table_.remove(o);
    auto drop = [&](std::unordered_map<std::string, std::vector<Object*>>::iterator it) {
        auto& v = it->second;
        auto p = std::find(v.begin(), v.end(), o);
        if (p == v.end()) return false;
        v.erase(p);
        if (v.empty()) byName_.erase(it);
        return true;
    };
    auto own = byName_.find(o->name());
    if (own != byName_.end() && drop(own)) return;
    auto other = byName_.find(tableKey);
    if (other != byName_.end() && drop(other)) return;
    const std::string* first = nullptr;
    for (auto& [key, v] : byName_)
        if ((!first || key < *first) && std::find(v.begin(), v.end(), o) != v.end()) first = &key;
    if (first) drop(byName_.find(*first));
}

// CMC_ObjectsContainer::addObject 0x10023050: an old object of that name goes through
// removeObject (vtable 0xa0) and is deleted, then put and push_back
void Container::addObject(Object* o, bool own) {
    if (type_ == TClass) {
        classAddObject(o);
        return;
    }
    // riu's CMC_Scene::addObject 0x10064410: put and the vector's add, no look for an old one of the name
    if (Object* old = engine::game().lineInterp ? nullptr : getLocal(o->name())) {
        if (old == o) {
            // the dll deletes the object it is adding and keeps the dangling pointer
            if (!guardsOn()) strictCrash("CMC_ObjectsContainer::addObject 0x10023050 (object added twice)");
            removeObject(o).release();
        } else {
            int t = old->type();
            // a scene, episode or the application (the parser made it, every scene, episode and
            // the application is in its own table) is deleted too: the tree keeps the freed one
            if ((t == TScene || t == TEpisode || t == TApplication) && !guardsOn())
                strictCrash("CMC_ObjectsContainer::addObject 0x10023050 (deletes a scene)");
            auto gone = removeObject(old);
            // destroyed with its unique_ptr (one not owned here belongs to someone else)
        }
    }
    put(o->name(), o);
    order_.push_back(o);
    if (own) o->setContainer(this);
}

// CMC_Class::addObject 0x1000376a: the old object of that name is renamed SUPER_<name> and
// added again (so a SUPER_ chain can grow), nothing is deleted. the dll removes the new object
// (not the old one) from the hashtable and vector before that, so the old one stays first in
// its name's chain and keeps answering to the name, and sits in the vector twice
void Container::classAddObject(Object* o) {
    if (Object* existing = getLocal(o->name())) {
        hashRemove(o);
        auto it = std::find(order_.begin(), order_.end(), o);
        if (it != order_.end()) order_.erase(it);
        existing->setName("SUPER_" + existing->name());
        addObject(existing);
    }
    put(o->name(), o);
    order_.push_back(o);
    o->setContainer(this);
}

Object* Container::adopt(std::unique_ptr<Object> o) {
    Object* p = o.get();
    addObject(p);
    owned_[p] = std::move(o);
    return p;
}

// CMC_ObjectsContainer::removeObject 0x10001a00: the vector's contains, then the hashtable and
// the vector each lose one entry
std::unique_ptr<Object> Container::removeObject(Object* o) {
    auto it = std::find(order_.begin(), order_.end(), o);
    if (it == order_.end()) return nullptr;
    hashRemove(o);
    order_.erase(it);
    // still listed (a renamed class member): ownership stays
    if (std::find(order_.begin(), order_.end(), o) != order_.end()) return nullptr;
    auto ow = owned_.find(o);
    if (ow == owned_.end()) return nullptr;
    auto r = std::move(ow->second);
    owned_.erase(ow);
    return r;
}

bool Container::contains(const Object* o) const {
    return std::find(order_.begin(), order_.end(), o) != order_.end();
}

// CMC_ObjectsContainer::getObjectsOfType 0x10006cc6: over the hashtable's elements
std::vector<Object*> Container::objectsOfType(int type) const {
    std::vector<Object*> v;
    for (Object* o : elements())
        if (o->type() == type) v.push_back(o);
    return v;
}

// the graphics object a type keeps: CMC_Image::getImage, CMC_Animo::getAnimo, CMC_Text::getText,
// +0x4c of CANVAS / PATTERN, +0x54 of VIRTUALGRAPHICSOBJECT
static gfx::Drawable* drawableOf(Object* o) {
    if (o->type() == TAnimo)
        if (auto* a = dynamic_cast<Animo*>(o)) return a->player();
    // getImage N 0x10062490: +0x54, in a scene the CImage it shares with the IMAGEs of its file
    if (o->type() == TImage)
        if (auto* i = dynamic_cast<Image*>(o)) return i->cimage();
    return dynamic_cast<gfx::Drawable*>(o);
}

// CMC_ObjectsContainer::getGraphicsObject 0x10001785: "NAME!FRAME" splits at the first '!'
gfx::Drawable* Container::getGraphicsObject(const std::string& name) const {
    if (name.empty()) return nullptr;
    // riu's CMC_Scene::getGraphicsObject 0x10065100: Find('#'), Left / Right of it
    size_t bang = name.find(engine::game().graphicsFrameSep);
    std::string base = bang == std::string::npos ? name : name.substr(0, bang);
    std::string frame = bang == std::string::npos ? "" : name.substr(bang + 1);
    Object* o = getObject(base);
    if (!o) return nullptr;
    // risp's CMC_Scene::getGraphicsObject 0x10039300: ANIMO (0x7d0) and IMAGE (0x7d8) only
    if (engine::game().graphicsAnimoImageOnly && o->type() != TAnimo && o->type() != TImage) return nullptr;
    switch (o->type()) {
    case TImage:
    case TText:
    case TCanvas:
    case TPattern:
    case TVirtualGfx:
        return drawableOf(o);
    case TAnimo:
        // a frame part: CAnimo::getFrame 0x100012bc (N 0x100a8880) on getAnimo, the frame object
        if (!frame.empty()) {
            auto* a = dynamic_cast<Animo*>(o);
            if (!a) return nullptr;
            // getAnimo (+0x58) is null before a load: getFrame reads through it
            if (!a->hasPlayer()) {
                if (strictMode()) strictCrash("CAnimo::getFrame 0x100a8880 (no CAnimo)");
                return nullptr;
            }
            return a->player()->getFrame(frame);
        }
        return drawableOf(o);
    case TCanvasObserver:
        // the container's window (+0x5c), its CRefreshScreen (+0x70)
        if (!engine()) {
            if (strictMode()) strictCrash("CMC_ObjectsContainer::getGraphicsObject 0x10023520 (no window)");
            return nullptr;
        }
        return &engine()->screenObject();
    default:
        return nullptr;
    }
}

// CMC_ObjectsContainer::getGraphicsObjectName 0x100237c0: a class instance (type 0xbbc) is
// searched inside without its parents, and a hit answers with the instance's name
std::string Container::getGraphicsObjectName(const gfx::Drawable* d, bool searchParents) const {
    // risp's CMC_Scene::getGraphicsObjectName 0x100394e0: getElements of the table (slot order), ANIMO's getAnimo or
    // IMAGE's image equal to the object answers its name; no parent, no class
    if (engine::game().graphicsAnimoImageOnly) {
        for (Object* o : riu_.slotOrder())
            if ((o->type() == TAnimo || o->type() == TImage) && drawableOf(o) == d) return o->name();
        return "UNKNOWN";
    }
    const auto& els = elements();
    for (size_t i = 0; i < els.size(); i++) {
        Object* o = els[i];
        switch (o->type()) {
        case TCanvas:
            // riwc's 0x1008ec50 has no CANVAS (0x7e4) case
            if (engine::game().graphicsNameNoCanvasNoParent) break;
            [[fallthrough]];
        case TAnimo:
        case TText:
        case TImage:
        case TPattern:
        case TVirtualGfx:
            if (drawableOf(o) == d) return o->name();
            break;
        case TClass:
            if (auto* inst = dynamic_cast<Container*>(o)) {
                // an instance listed in itself would recurse for ever in the dll
                if (inst == this) {
                    if (guardsOn()) break;
                    strictCrash("CMC_ObjectsContainer::getGraphicsObjectName 0x100237c0 (self)");
                }
                if (inst->getGraphicsObjectName(d, false) != "UNKNOWN") return o->name();
            }
            break;
        default:
            break;
        }
    }
    // riwc's 0x1008ec50 takes no bool and never asks the parent
    if (searchParents && parent_ && !engine::game().graphicsNameNoCanvasNoParent) return parent_->getGraphicsObjectName(d, true);
    return "UNKNOWN";
}

void Container::graphicsNames(std::unordered_map<const gfx::Drawable*, std::string>& out, const std::string* as) const {
    for (Object* o : elements()) {
        switch (o->type()) {
        case TAnimo:
        case TText:
        case TImage:
        case TCanvas:
        case TPattern:
        case TVirtualGfx:
            if (const gfx::Drawable* d = drawableOf(o)) out.emplace(d, as ? *as : o->name());
            break;
        case TClass:
            if (auto* inst = dynamic_cast<Container*>(o); inst && inst != this) inst->graphicsNames(out, as ? as : &o->name());
            break;
        default:
            break;
        }
    }
}

// CMC_ObjectsContainer::unload 0x10025f10: classes done first, then the doneFirst objects, then
// the rest, each pass over the live vector; then everything but scenes, episodes and the
// application is deleted in vector order and the vector and hashtable are emptied (the kept
// ones leave the lookup too; their owner here is the scene tree, so ownership stays)
void Container::unloadObjects() {
    for (size_t i = 0; i < order_.size(); i++)
        if (order_[i]->type() == TClass) order_[i]->doneOnUnload();
    for (size_t i = 0; i < order_.size(); i++)
        if (order_[i]->type() != TClass && order_[i]->doneFirst()) order_[i]->doneOnUnload();
    for (size_t i = 0; i < order_.size(); i++)
        if (order_[i]->type() != TClass && !order_[i]->doneFirst()) order_[i]->doneOnUnload();
    auto list = order_;
    order_.clear();
    byName_.clear();
    // the dll deletes the table and makes a new one (0x2711 buckets)
    table_ = NameTable();
    riu_ = RiuTable();  // as dropEntries: an empty table answers as a reset one
    std::vector<std::unique_ptr<Object>> dying;
    std::unordered_set<Object*> seen;
    for (Object* o : list) {
        int t = o->type();
        if (t == TScene || t == TEpisode || t == TApplication) continue;
        if (!seen.insert(o).second) {
            // listed twice after a class rename: the dll deletes it twice
            if (guardsOn()) continue;
            strictCrash("CMC_ObjectsContainer::unload 0x10025f10 (double delete)");
        }
        auto it = owned_.find(o);
        if (it == owned_.end()) continue;
        dying.push_back(std::move(it->second));
        owned_.erase(it);
    }
    for (auto& d : dying) d.reset();
    // then ONDONE on the container itself when its signal flag is set (a scene clears its flags
    // first; a CLASS has CMC_Object's empty behaviours list, so no flag); the handler behaviour was
    // normally in here and is gone already (freed memory)
    if (signalFlag("ONDONE")) {
        if (!guardsOn()) strictCrash("CMC_ObjectsContainer::unload 0x10025f10 (ONDONE after delete)");
    }
}

}
