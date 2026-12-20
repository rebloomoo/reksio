#include "objects/container_state.h"

#include "objects/object_state.h"

namespace bloomoo::engine::state {

using objects::Container;
using objects::Object;

void StateIo<Container>::save(SaveCtx& c, Writer& w, const Container& box) {
    w.u32((uint32_t)box.order_.size());
    for (Object* o : box.order_) w.str(pathFor(c, o, "an entry of " + box.name()));
    const objects::NameTable& t = box.table_;
    w.i32(t.n_);
    w.f64(t.lf_);
    w.i32(t.count_);
    w.u32((uint32_t)t.b_.size());
    for (auto& [idx, bucket] : t.b_) {
        w.i32(idx);
        w.u32((uint32_t)bucket.size());
        for (auto& [key, o] : bucket) {
            w.str(key);
            w.str(pathFor(c, o, box.name() + "'s table entry " + key));
        }
    }
    w.u32((uint32_t)t.elements_.size());
    for (Object* o : t.elements_) w.str(pathFor(c, o, "a table element of " + box.name()));
    const auto& riu = box.riu_;
    uint32_t used = 0;
    for (bool u : riu.used) used += u ? 1 : 0;
    w.u32((uint32_t)riu.used.size());
    w.u32(used);
    for (size_t i = 0; i < riu.used.size(); i++)
        if (riu.used[i]) {
            w.u32((uint32_t)i);
            w.str(riu.keys[i]);
            w.str(pathFor(c, riu.values[i], box.name() + "'s slot " + riu.keys[i]));
        }
}

void StateIo<Container>::load(LoadCtx& c, Reader& r, Container& box) {
    std::vector<Object*> order;
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) order.push_back(c.object(r.str()));
    objects::NameTable t;
    t.n_ = r.i32();
    t.lf_ = r.f64();
    t.count_ = r.i32();
    std::unordered_map<std::string, std::vector<Object*>> byName;
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
        auto& bucket = t.b_[r.i32()];
        for (uint32_t k = 0, m = r.u32(); k < m && !r.bad; k++) {
            std::string key = r.str();
            Object* o = c.object(r.str());
            // a name's chain is in put order inside its bucket: the first answers a get
            byName[key].push_back(o);
            bucket.push_back({std::move(key), o});
        }
    }
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) t.elements_.push_back(c.object(r.str()));
    Container::RiuTable riu;
    uint32_t size = r.u32();
    if (size > 0x100000) r.bad = true;
    if (!r.bad && size) {
        riu.keys.assign(size, std::string());
        riu.values.assign(size, nullptr);
        riu.used.assign(size, false);
    }
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
        uint32_t slot = r.u32();
        std::string key = r.str();
        Object* o = c.object(r.str());
        if (slot >= size) {
            r.bad = true;
            break;
        }
        riu.used[slot] = true;
        riu.keys[slot] = std::move(key);
        riu.values[slot] = o;
    }
    if (r.bad || !c.ok()) return;
    // what the container owns has to be listed still (an owner's unique_ptr with no entry is a leak the unload skips)
    box.order_ = std::move(order);
    box.table_ = std::move(t);
    box.byName_ = std::move(byName);
    box.riu_ = std::move(riu);
}

}
