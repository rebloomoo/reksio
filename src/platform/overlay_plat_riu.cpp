#include "platform/overlay_plat_riu.h"

#include "gfx/canvas.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/image.h"

#include <algorithm>
#include <cstdio>

namespace bloomoo::platform {

uint16_t platColour(PlatKind k) {
    switch (k) {
    case PlatKind::Platform: return 0x07ff;     // cyan
    case PlatKind::Hazard: return 0xf800;       // red
    case PlatKind::Exit: return 0xffff;         // white
    case PlatKind::Rex: return 0xffe0;          // yellow
    case PlatKind::Enemy: return 0xfd20;        // orange
    case PlatKind::Collectible: return 0xf81f;  // magenta
    case PlatKind::Other: return 0x8410;        // grey
    default: return 0;
    }
}

const char* platKindName(PlatKind k) {
    switch (k) {
    case PlatKind::Platform: return "platform";
    case PlatKind::Hazard: return "hazard";
    case PlatKind::Exit: return "exit";
    case PlatKind::Rex: return "rex";
    case PlatKind::Enemy: return "enemy";
    case PlatKind::Collectible: return "collectible";
    case PlatKind::Other: return "other";
    default: return "-";
    }
}

// the code of every handler obj has for signal, named behaviours too
static std::string handlerCode(objects::Object* obj, const std::string& signal) {
    std::string all;
    if (auto* list = obj ? obj->handlersFor(signal) : nullptr)
        for (auto& h : *list)
            if (h.beh) all += h.beh->code();
    return all;
}

// what the handlers of a value or a name do: the bite rex plays, a scene change, an add to the inventory
static std::string handlersOf(objects::Object* var, const std::string& key) {
    return handlerCode(var, "ONBRUTALCHANGED^" + key) + handlerCode(var, "ONCHANGED^" + key);
}

static bool bites(const std::string& code) { return code.find("ANIMOPIOTRUS^PLAY(\"UGRYZIONY\")") != std::string::npos; }

PlatKind platTileKind(objects::Container* scene, int value) {
    if (value == 0 || !scene) return PlatKind::None;
    const std::string key = std::to_string(value);
    const std::string code = handlersOf(scene->getObject("VARALPHA"), key);
    if (bites(code)) return PlatKind::Hazard;
    if (code.find("^GOTO(") != std::string::npos) return PlatKind::Exit;
    // CONDMOVE: UFO^RUN(["ARRAYMOVE" + VARALPHA], "CONTAINS", VARDIRECTION)
    auto* moves = dynamic_cast<objects::Array*>(scene->getObject("ARRAYMOVE" + key));
    if (moves && !moves->items.empty()) return PlatKind::Platform;
    return PlatKind::Other;
}

PlatKind platGraphicKind(objects::Container* scene, const std::string& name) {
    if (!scene) return PlatKind::Other;
    const std::string code = handlersOf(scene->getObject("VAROBJECT"), name);
    if (bites(code)) return PlatKind::Enemy;
    // VAROBJECT:ONCHANGED^IMGGUPIDULA={ ARRAYPLATFORMOWKAPRZEDMIOTY^ADD("GUPIDULA"); ... }
    if (code.find("^ADD(") != std::string::npos) return PlatKind::Collectible;
    return PlatKind::Other;
}

bool platScene(objects::Container* scene) {
    if (!scene) return false;
    for (const char* n : {"VARALPHA", "VAROBJECT", "VARMASKDX", "VARMASKDY"})
        if (!scene->getObject(n)) return false;
    return dynamic_cast<objects::Image*>(scene->getObject("IMGALPHA")) &&
           dynamic_cast<objects::Animo*>(scene->getObject("ANIMOMASKA")) &&
           dynamic_cast<objects::Animo*>(scene->getObject("ANIMOPIOTRUS"));
}

// the map's kinds: per value once, then the runs of each row and the edges between kinds
static void buildMap(objects::Container* scene, const formats::Bitmap& b, PlatView& v) {
    v.runs.clear();
    for (auto& e : v.edge) e.clear();
    for (auto& l : v.values) l.clear();
    v.named.clear();
    if (b.w <= 0 || b.h <= 0 || b.alpha.size() < (size_t)b.w * b.h) return;
    // getAlpha's signed byte
    PlatKind byValue[256];
    bool seen[256] = {};
    for (int i = 0; i < 256; i++) byValue[i] = platTileKind(scene, (int8_t)i);
    std::vector<uint8_t> kind((size_t)b.w * b.h);
    for (size_t i = 0; i < kind.size(); i++) {
        const uint8_t a = b.alpha[i];
        seen[a] = true;
        kind[i] = (uint8_t)byValue[a];
    }
    for (int i = 0; i < 256; i++) {
        const int sv = (int8_t)i;
        if (seen[i] && byValue[i] != PlatKind::None) v.values[(int)byValue[i]].push_back(sv);
    }
    for (auto& l : v.values) std::sort(l.begin(), l.end());
    auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= b.w || y >= b.h ? (uint8_t)0 : kind[(size_t)y * b.w + x]; };
    for (int y = 0; y < b.h; y++) {
        int x = 0;
        while (x < b.w) {
            const uint8_t k = at(x, y);
            int x1 = x + 1;
            while (x1 < b.w && at(x1, y) == k) x1++;
            if (k) v.runs.push_back({(int16_t)y, (int16_t)x, (int16_t)x1, (PlatKind)k});
            x = x1;
        }
        for (x = 0; x < b.w; x++) {
            const uint8_t k = at(x, y);
            if (k && (at(x - 1, y) != k || at(x + 1, y) != k || at(x, y - 1) != k || at(x, y + 1) != k))
                v.edge[k].push_back({(int16_t)x, (int16_t)y});
        }
    }
}

// the first most values, "..." for the rest
static std::string valueList(const std::vector<int>& l, size_t most = 6) {
    std::string s;
    for (size_t i = 0; i < l.size() && i < most; i++) s += " " + std::to_string(l[i]);
    if (l.size() > most) s += " ...";
    return s.empty() ? " none" : s;
}

void platLook(objects::Container* scene, const std::vector<std::pair<const gfx::Drawable*, std::string>>& candidates,
              PlatView& v) {
    v.on = platScene(scene);
    v.boxes.clear();
    v.legend.clear();
    if (!v.on) {
        v.scene = nullptr;
        v.bmp = nullptr;
        return;
    }
    auto* img = static_cast<objects::Image*>(scene->getObject("IMGALPHA"));
    const formats::Bitmap* b = img->bitmap();
    if (v.scene != scene || v.bmp != b || ++v.age >= 30) {
        v.scene = scene;
        v.bmp = b;
        v.age = 0;
        if (b) buildMap(scene, *b, v);
        else {
            v.runs.clear();
            for (auto& e : v.edge) e.clear();
            for (auto& l : v.values) l.clear();
            v.named.clear();
        }
    }
    auto number = [&](const char* n) {
        objects::Object* o = scene->getObject(n);
        return o ? o->value().toInt() : 0;
    };
    // getPositionX / getPositionY (riu 0x1002f580 / 0x1002f5c0): GetPosition; getCenterX / getCenterY: GetPosition
    // plus half the size
    auto* mask = static_cast<objects::Animo*>(scene->getObject("ANIMOMASKA"));
    auto* rex = static_cast<objects::Animo*>(scene->getObject("ANIMOPIOTRUS"));
    v.mx = mask->drawnX() + number("VARMASKDX");
    v.my = mask->drawnY() + number("VARMASKDY");
    v.fx = v.mx;
    v.fy = mask->drawnY() + 53;
    v.hx = rex->drawnX() + rex->imageW() / 2;
    v.hy = rex->drawnY() + rex->imageH() / 2 + 5;
    v.alpha = number("VARALPHA");
    for (auto& [d, name] : candidates) {
        auto it = v.named.find(name);
        if (it == v.named.end()) it = v.named.emplace(name, platGraphicKind(scene, name)).first;
        const gfx::Rect r = d->boundingBox();
        v.boxes.push_back({d, it->second, r.x0, r.y0, r.x1, r.y1});
    }
    // the legend: a kind a line, in its colour
    auto has = [&](PlatKind k) {
        for (auto& bx : v.boxes)
            if (bx.kind == k) return true;
        return false;
    };
    v.legend.push_back({PlatKind::Platform, "platform: alpha" + valueList(v.values[(int)PlatKind::Platform])});
    v.legend.push_back({PlatKind::Hazard, "hazard: alpha" + valueList(v.values[(int)PlatKind::Hazard])});
    v.legend.push_back({PlatKind::Exit, "exit: alpha" + valueList(v.values[(int)PlatKind::Exit])});
    v.legend.push_back({PlatKind::Rex, "rex: m move f feet h hit, alpha " + std::to_string(v.alpha)});
    v.legend.push_back({PlatKind::Enemy, "enemy: box, h inside bites"});
    v.legend.push_back({PlatKind::Collectible, "collectible: box, h inside takes"});
    if (!v.values[(int)PlatKind::Other].empty() || has(PlatKind::Other))
        v.legend.push_back({PlatKind::Other, "other: alpha" + valueList(v.values[(int)PlatKind::Other]) + ", box"});
}

}  // namespace bloomoo::platform
