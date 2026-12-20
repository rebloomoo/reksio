#pragma once
// CMC_ObjectsContainer: name lookup with parent chain, used by scenes, episodes, classes
#include "objects/nametable.h"
#include "objects/object.h"

#include <unordered_map>

namespace bloomoo::engine {
class Engine;
}

namespace bloomoo::gfx {
class Drawable;
}

namespace bloomoo::objects {

class Variable;

class Container : public Object {
public:
    Container(Container* parent, std::string name, int type);
    ~Container() override;

    Container* parent() const { return parent_; }
    // the dll's export-only getters, each a field read: getParent N 0x100103d0 / W 0x10010570 (+0x58,
    // parent()), getObjects N 0x100103e0 / W 0x10010580 (+0x4c, the object vector: objects()),
    // getElementsNo N 0x100103f0 / W 0x10010590 (CHashtable::getSize of +0x54: the table's count,
    // tableSize()), getWindow N 0x10010400 / W 0x100105a0 (+0x5c, the window: engine()).
    // unreachable in RiKN/RiKwA: each body's only reference is its stub, whose only one is the
    // export table
    Container* getParent() const { return parent_; }
    const std::vector<Object*>& getObjects() const { return order_; }
    int getElementsNo() const { return table_.size(); }
    engine::Engine* getWindow() const { return engine(); }
    // CMC_ObjectsContainer::getObjectId(CXString) N 0x10023340 / W 0x10023690 (port-rikn-2, from the listing): the
    // index in +0x4c of the first object whose getName == the name, -1; the name freed. unreachable: no caller in
    // the dll, an export only
    int getObjectId(const std::string& n) const {
        for (size_t i = 0; i < order_.size(); i++)
            if (order_[i] && order_[i]->name() == n) return (int)i;
        return -1;
    }
    // CMC_ObjectsContainer::setParent 0x10026190: the old parent's parent and the old parent leave
    // this table (vt 0xa0), +0x58 is set, then the new parent's parent (when there is one) and the
    // new parent are added (vt 0xa4). addObject keeps their +0x3c
    void setParent(Container* p);

    // CMC_ObjectsContainer::getObject(char*) 0x100062a3: here, then "X_0" as "X", then the parent
    Object* getObject(const std::string& name) const;
    // the hashtable's own lookup (CHashtable::get 0x100070b8), local only
    Object* getLocal(const std::string& name) const;
    // CMC_ObjectsContainer::getObject(int) 0x100028a1: the vector slot, no bounds check in the dll
    Object* getObjectAt(int index) const;
    // CMC_ObjectsContainer::getVariable 0x10002dab: only variable typed objects
    Object* getVariable(const std::string& name) const;

    // CMC_ObjectsContainer::addObject 0x100054c5 (CMC_Class::addObject 0x1000376a in a class):
    // a previous object with the same name is removed and destroyed. the dll leaves +0x3c alone;
    // here the object's container is set unless `own` is false (the scene tree's entries)
    void addObject(Object* o, bool own = true);
    // takes ownership too
    Object* adopt(std::unique_ptr<Object> o);
    // CMC_ObjectsContainer::removeObject 0x10001a00: unregisters; returns ownership if this
    // container owned it
    std::unique_ptr<Object> removeObject(Object* o);
    bool contains(const Object* o) const;
    const std::vector<Object*>& objects() const { return order_; }
    // the name table's getElements 0x10002efa (+0x54 -> +0x34): what the dll walks for
    // getObjects, getPlayingAnimo, getRunningTimers, getPlayingSeq, resumeExcept, onSubSceneDone
    const std::vector<Object*>& elements() const { return table_.elements(); }
    int tableSize() const { return table_.size(); }
    // debug readout: what getGraphicsObjectName without parents answers for each graphics object
    // in here, in one walk. what is in the map already stays, as in the first hit of a search
    void graphicsNames(std::unordered_map<const gfx::Drawable*, std::string>& out, const std::string* as = nullptr) const;
    // CMC_ObjectsContainer::getObjectsOfType 0x10006cc6
    std::vector<Object*> objectsOfType(int type) const;

    // CMC_ObjectsContainer::getGraphicsObject 0x10001785: the drawable behind a script name
    gfx::Drawable* getGraphicsObject(const std::string& name) const;
    // CMC_ObjectsContainer::getGraphicsObjectName 0x10003850: "UNKNOWN" when not found
    std::string getGraphicsObjectName(const gfx::Drawable* d, bool searchParents) const;

    // CMC_ObjectsContainer::unload 0x100074eb: done in the original order, then destroyed
    void unloadObjects();
    // the table and vector emptied without done and without deleting (what ~CMC_ObjectsContainer
    // 0x10022f80 frees); the owned objects stay
    void dropEntries() {
        order_.clear();
        byName_.clear();
        table_ = NameTable();
        // riu's table emptied: an empty RiuTable answers as a reset one (put resets it first, get finds nothing)
        riu_ = RiuTable();
    }

    // directory of this container's files (scene PATH)
    std::string dir;
    // where relative file names of objects in here resolve (the scene folder)
    virtual std::string fileDir() const { return dir.empty() && parent_ ? parent_->fileDir() : dir; }
    // CMC_Object::getScene 0x10001fd7 (+0x3c) where it is kept apart from the container: a scene,
    // episode or application starts with itself (CMC_Scene ctor 0x10004ce6), and a scene's
    // initialize 0x10005407 makes itself the +0x3c of its episode and application (setScene
    // 0x10001bb8 at 0x100826e7 / 0x100826fd). null: not modelled, the caller decides
    virtual Container* sceneRef() { return nullptr; }
    // CMC_Scene::resolveDLLs 0x100837a0: a module of that name is loaded for this scene
    virtual bool hasModule(const std::string&) const { return false; }

    engine::Engine* engine() const;
    void setEngine(engine::Engine* e) { engine_ = e; }
    // objects it still owns (Engine::forgetScene keeps the scene's files while any are left after the unload)
    size_t ownedCount() const { return owned_.size(); }

protected:
    template <class T>
    friend struct engine::state::StateIo;
    Container* parent_;
    engine::Engine* engine_ = nullptr;
    // +0x4c, the object vector (an object can sit in it twice after a class rename)
    std::vector<Object*> order_;
    // +0x54, the hashtable: every put appends to the name's chain, a get takes the first
    // (byName_ answers the lookups, table_ keeps the bucket and element order)
    std::unordered_map<std::string, std::vector<Object*>> byName_;
    std::unordered_map<Object*, std::unique_ptr<Object>> owned_;
    NameTable table_;
    // riu (GameProfile::lineInterp): CMC_Scene's +0xac, PIKLIB71's CHashtable (container_riu.cpp): open addressing over
    // 0x2711 slots with linear probing, no growth. it answers getLocal there
    struct RiuTable {
        std::vector<std::string> keys;
        std::vector<Object*> values;
        std::vector<bool> used;
        void put(const std::string& key, Object* o);
        Object* get(const std::string& key) const;
        void remove(Object* o);
        void reset();
        // risp's CHashtable::getElements 0x100228a0: the values of the used slots, in slot order
        std::vector<Object*> slotOrder() const;
    } riu_;
    // ~CMC_ObjectsContainer 0x10022f80 as it is: no unload, the contents neither done nor deleted
    // (a derived destructor that leaves them sets it)
    bool keepOnDestroy_ = false;

private:
    void put(const std::string& key, Object* o);
    void hashRemove(Object* o);
    void classAddObject(Object* o);
};

}
