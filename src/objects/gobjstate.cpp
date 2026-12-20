#include "objects/gobjstate.h"

#include "objects/canvasobj.h"
#include "objects/misc.h"
#include "objects/object.h"
#include "objects/pattern.h"
#include "objects/vgo.h"

namespace bloomoo::objects {

bool gobjOther(const gfx::Drawable* d) {
    return dynamic_cast<const Text*>(d) || dynamic_cast<const CanvasObject*>(d) ||
           dynamic_cast<const PatternObject*>(d) || dynamic_cast<const VirtualGfx*>(d) ||
           dynamic_cast<const gfx::ScreenObject*>(d);
}

void gobjSize(const gfx::Drawable* d, int& w, int& h) {
    w = h = 0;
    if (auto* t = dynamic_cast<const Text*>(d)) w = t->width, h = t->height;
    else if (auto* c = dynamic_cast<const CanvasObject*>(d)) w = c->img.w, h = c->img.h;
    else if (auto* p = dynamic_cast<const PatternObject*>(d)) w = p->width, h = p->height;
    else if (auto* v = dynamic_cast<const VirtualGfx*>(d)) w = v->w, h = v->h;
    else if (auto* s = dynamic_cast<const gfx::ScreenObject*>(d)) w = s->gfxWidth(), h = s->gfxHeight();
}

int gobjWidth(const gfx::Drawable* d) {
    // CVirtualGraphicsObject Width 0x100049a8 / Height 0x1000791e: the mask's, null without one
    if (auto* v = dynamic_cast<const VirtualGfx*>(d)) return v->gfxWidth();
    int w, h;
    gobjSize(d, w, h);
    return w;
}

int gobjHeight(const gfx::Drawable* d) {
    if (auto* v = dynamic_cast<const VirtualGfx*>(d)) return v->gfxHeight();
    int w, h;
    gobjSize(d, w, h);
    return h;
}

formats::Bitmap* gobjData(gfx::Drawable* d) {
    if (auto* t = dynamic_cast<Text*>(d)) return t->gobjData.get();
    if (auto* c = dynamic_cast<CanvasObject*>(d)) return &c->img;
    if (auto* p = dynamic_cast<PatternObject*>(d)) return p->gobjData.get();
    if (auto* v = dynamic_cast<VirtualGfx*>(d)) return v->gobjData.get();
    if (auto* s = dynamic_cast<gfx::ScreenObject*>(d)) return s->data44.get();
    return nullptr;
}

std::shared_ptr<formats::Bitmap> gobjDataRef(gfx::Drawable* d) {
    if (auto* t = dynamic_cast<Text*>(d)) return t->gobjData;
    if (auto* c = dynamic_cast<CanvasObject*>(d)) return std::make_shared<formats::Bitmap>(c->img);
    if (auto* p = dynamic_cast<PatternObject*>(d)) return p->gobjData;
    if (auto* v = dynamic_cast<VirtualGfx*>(d)) return v->gobjData;
    if (auto* s = dynamic_cast<gfx::ScreenObject*>(d)) return s->data44;
    return nullptr;
}

void gobjSetData(gfx::Drawable* d, std::shared_ptr<formats::Bitmap> b) {
    if (auto* t = dynamic_cast<Text*>(d)) t->gobjData = std::move(b);
    else if (auto* c = dynamic_cast<CanvasObject*>(d)) c->img = b ? *b : formats::Bitmap{};
    else if (auto* p = dynamic_cast<PatternObject*>(d)) p->gobjData = std::move(b);
    else if (auto* v = dynamic_cast<VirtualGfx*>(d)) v->gobjData = std::move(b);
    else if (auto* s = dynamic_cast<gfx::ScreenObject*>(d)) s->data44 = std::move(b);
}

void gobjSetSize(gfx::Drawable* d, int w, int h) {
    if (auto* t = dynamic_cast<Text*>(d)) t->width = w, t->height = h;
    else if (auto* p = dynamic_cast<PatternObject*>(d)) p->width = w, p->height = h;
    else if (auto* v = dynamic_cast<VirtualGfx*>(d)) v->w = w, v->h = h;
    else if (auto* s = dynamic_cast<gfx::ScreenObject*>(d)) s->sizeSet = true, s->w38 = w, s->h3c = h;
    else if (auto* c = dynamic_cast<CanvasObject*>(d)) {
        // the CCanvas's size is its buffer's here: every setSize the filters make follows a data
        // of that size, so only a different one is told
        if ((c->img.w != w || c->img.h != h) && strictMode())
            strictCrash("CGraphicsObject::setSize 0x100bb8f0 (a CCanvas size apart from its buffer)");
    }
}

void gobjPosition(const gfx::Drawable* d, int& x, int& y) {
    x = y = 0;
    if (auto* t = dynamic_cast<const Text*>(d)) x = t->posX, y = t->posY;
    else if (auto* c = dynamic_cast<const CanvasObject*>(d)) x = c->x, y = c->y;
    else if (auto* p = dynamic_cast<const PatternObject*>(d)) x = p->x, y = p->y;
    else if (auto* v = dynamic_cast<const VirtualGfx*>(d)) x = v->x, y = v->y;
    else if (auto* s = dynamic_cast<const gfx::ScreenObject*>(d)) x = s->posX, y = s->posY;
}

void gobjSetPosition(gfx::Drawable* d, int x, int y) {
    if (auto* t = dynamic_cast<Text*>(d)) t->posX = x, t->posY = y;
    else if (auto* c = dynamic_cast<CanvasObject*>(d)) c->x = x, c->y = y;
    else if (auto* p = dynamic_cast<PatternObject*>(d)) p->x = x, p->y = y;
    else if (auto* s = dynamic_cast<gfx::ScreenObject*>(d)) s->posX = x, s->posY = y;
    else if (auto* v = dynamic_cast<VirtualGfx*>(d)) {
        v->x = x;
        v->y = y;
        v->positionChanged();
    }
}

void gobjMove(gfx::Drawable* d, int dx, int dy) {
    if (auto* t = dynamic_cast<Text*>(d)) {
        // the rect moved whatever its size, setJustify(rect, +0x184, +0x180): the lines laid out
        // again on Width / Height (+0x38 / +0x3c)
        t->setJustify({t->rect.x0 + dx, t->rect.y0 + dy, t->rect.x1 + dx, t->rect.y1 + dy}, t->hjust, t->vjust);
        return;
    }
    int x, y;
    gobjPosition(d, x, y);
    if (auto* v = dynamic_cast<VirtualGfx*>(d)) {
        v->x = x + dx;
        v->y = y + dy;
        v->positionChanged();
        return;
    }
    gobjSetPosition(d, x + dx, y + dy);
}

gfx::Rect gobjClip(const gfx::Drawable* d) {
    if (auto* t = dynamic_cast<const Text*>(d)) return t->clip;
    if (auto* v = dynamic_cast<const VirtualGfx*>(d)) return v->clip;
    if (auto* s = dynamic_cast<const gfx::ScreenObject*>(d)) return s->clip();
    // CCanvas and CPattern: the CGraphicsObject ctor's empty rect, no runner method sets it
    return {};
}

void gobjSetOpacity(gfx::Drawable* d, uint8_t o) {
    if (auto* t = dynamic_cast<Text*>(d)) t->opacity = o;
    else if (auto* c = dynamic_cast<CanvasObject*>(d)) c->opacity = o;
    else if (auto* p = dynamic_cast<PatternObject*>(d)) p->opacity = o;
    else if (auto* v = dynamic_cast<VirtualGfx*>(d)) v->opacity = o;
    else if (auto* s = dynamic_cast<gfx::ScreenObject*>(d)) s->opacity = o;
}

}
