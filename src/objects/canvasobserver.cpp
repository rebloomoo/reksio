#include "objects/canvasobserver.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/scene.h"
#include "formats/image.h"
#include "gfx/psd.h"
#include "gfx/wrap32.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/canvasobj.h"
#include "objects/container.h"
#include "objects/freedgfx.h"
#include "objects/gfxref.h"
#include "objects/image.h"
#include "objects/misc.h"
#include "objects/pattern.h"
#include "objects/vgo.h"
#include "platform/vfs.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace bloomoo::objects {

// CMC_ObjectsContainer::getGraphicsObject 0x10001785 / getGraphicsObjectName 0x10003850, the one
// port in objects/container.cpp
gfx::Drawable* graphicsObject(Container* c, const std::string& name) {
    return c ? c->getGraphicsObject(name) : nullptr;
}

std::string graphicsObjectName(Container* c, const gfx::Drawable* d, bool searchParents) {
    return c ? c->getGraphicsObjectName(d, searchParents) : "UNKNOWN";
}

// ---- the CRefreshScreen notifier list ------------------------------------------------

namespace {
std::vector<CanvasObserver*>& observers() {
    static std::vector<CanvasObserver*> v;
    return v;
}
}

bool& canvasNotify(gfx::Canvas& cv) { return cv.notify; }

// CRefreshScreen::onFocusOn 0x100cc420 / onFocusOff 0x100cc470, __redraw 0x100cc990
// (Update before, Updated after, only with something invalidated), the first draw of a
// scene 0x100cd0c0 (InitialUpdate gated, InitialUpdated not)
void fireCanvasEvent(const gfx::Canvas& cv, CanvasEvent e) {
    if (e != CanvasEvent::InitialUpdated && !cv.notify) return;
    auto list = observers();
    for (CanvasObserver* o : list)
        if (o->canvas() == &cv) o->onCanvasEvent(e);
}

void refreshScreenNotify(const gfx::Canvas& cv, int code) {
    static const int slot[6] = {(int)CanvasEvent::InitialUpdate, (int)CanvasEvent::Update,
                                (int)CanvasEvent::Updated,       (int)CanvasEvent::FocusOn,
                                (int)CanvasEvent::FocusOff,      (int)CanvasEvent::InitialUpdated};
    // the observers of every canvas share one list here; the dll's +0x180 is this canvas's
    // riwc's 0x100d2100 (listing 0x100d211f..0x100d2157) knows codes 0 to 4 (slots 0, 4, 8, 0xc, 0x10 of an
    // observer without ONINITIALUPDATED): 5 is nothing. reached in riwc: __redraw 0x100d2380 and
    // CRefreshScreen::Redraw 0x100d28c0 call it
    // risp's 0x1004c7a0: codes 0, 1, 2 only
    const int last = engine::game().observerEventsRisp ? 2 : engine::game().noInitialUpdated ? 4 : 5;
    auto& v = observers();
    for (size_t i = 0; i < v.size(); i++) {
        if (v[i]->canvas() != &cv) continue;
        if (code >= 0 && code <= last) v[i]->onCanvasEvent((CanvasEvent)slot[code]);
    }
}

// the dumps (SAVE, the checks' pixel compares) read the game's own picture: the surface the canvas draws
// into, at the game's size, before the window's scaling, aliasing or screen density. never the window
static void checkPreScale(const gfx::Canvas& cv) {
    if (cv.lastFrame->w == cv.width && cv.lastFrame->h == cv.height) return;
    std::fprintf(stderr, "canvas dump: a %dx%d surface, not the game's %dx%d\n", cv.lastFrame->w, cv.lastFrame->h, cv.width, cv.height);
    std::abort();
}

void refreshScreenSave(gfx::Canvas& cv, const std::string& path, int compression) {
    if (!cv.lastFrame) return;
    checkPreScale(cv);
    if (cv.lastFrameStale) cv.render(*cv.lastFrame);
    formats::Bitmap b;
    b.w = cv.lastFrame->w;
    b.h = cv.lastFrame->h;
    b.px = cv.lastFrame->px;
    // the screen's surface: no alpha (+0xb0 0), at 0,0, its clip rect empty so no crop
    platform::vfs().write(path, imgFileData(b, 0, 0, compression));
}

CanvasObserver::CanvasObserver(Container* c, std::string name) : Object(c, std::move(name), TCanvasObserver) {
    observers().push_back(this);
}

// ~CMC_CanvasObserver 0x10007b58: removeNotifier
CanvasObserver::~CanvasObserver() {
    auto& v = observers();
    v.erase(std::remove(v.begin(), v.end(), this), v.end());
}

gfx::Canvas* CanvasObserver::canvas() const {
    engine::Engine* en = container_ ? container_->engine() : nullptr;
    return en ? &en->canvas() : nullptr;
}

void CanvasObserver::enableNotify(bool b) {
    gfx::Canvas* cv = canvas();
    if (!cv) {
        // +0x4c is null: the store goes through it
        if (strictMode()) strictCrash("CMC_CanvasObserver::enableNotify 0x1001d0d0 (no screen)");
        return;
    }
    canvasNotify(*cv) = b;
}

// getBehavioursList 0x100075db: nine names. riwc's 0x1005da60 makes eight (new 0x24, the last slot null): no
// ONINITIALUPDATED, as its CRefreshScreen::Redraw 0x100d28c0 has no slot 1 (noInitialUpdated). so a riwc
// ONINITIALUPDATED handler is not attached and its addBehaviour writes flags[-1]
std::vector<std::string> CanvasObserver::signalNames() const {
    std::vector<std::string> n = {"ONINIT",    "ONDONE",          "ONSIGNAL",         "ONINITIALUPDATE", "ONUPDATE",
                                  "ONUPDATED", "ONWINDOWFOCUSON", "ONWINDOWFOCUSOFF", "ONINITIALUPDATED"};
    if (engine::game().noInitialUpdated) n.pop_back();
    // riu 0x10044490: new CXString*[7], the six names and a null
    if (engine::game().canvasObserverSixSignals) n.resize(6);
    return n;
}

void CanvasObserver::onCanvasEvent(CanvasEvent e) {
    static const char* names[] = {"ONINITIALUPDATE", "ONINITIALUPDATED", "ONUPDATE",
                                  "ONUPDATED",       "ONWINDOWFOCUSON",  "ONWINDOWFOCUSOFF"};
    // risp's CCanvasObserver part (vtable of 3, made by 0x1002d7e0) has onInitialUpdate 0x1002da90, onUpdate
    // 0x1002dac0 and onUpdated 0x1002daf0 only, each vt 0x38 with no flag test; CRefreshScreen::notify 0x1004c7a0
    // calls slots 0..2 for codes 0..2 and nothing else
    if (engine::game().observerEventsRisp) {
        if (e == CanvasEvent::InitialUpdate || e == CanvasEvent::Update || e == CanvasEvent::Updated)
            onSignal(names[(int)e]);
        return;
    }
    // onInitialUpdate 0x10002a4f ... onFocusOff 0x10003f76: each only with its +0x34 flag
    if (signalFlag(names[(int)e])) onSignal(names[(int)e]);
}

// ---- background copies -----------------------------------------------------------------

static void setSurface(gfx::Canvas& cv, gfx::Surface& s) {
    formats::Bitmap b;
    b.w = s.w;
    b.h = s.h;
    b.px = std::move(s.px);
    cv.setBackground(b, 0, 0);
}

void setBackgroundCopy(gfx::Canvas& cv, gfx::Drawable* d) {
    if (!d) {
        cv.clearBackground();
        return;
    }
    // Size 0x10002496 (+0x38 / +0x3c), not the bounding box
    gfx::Surface s;
    s.resize(std::max(0, d->gfxWidth()), std::max(0, d->gfxHeight()));
    // SetDestiny 0x10006654, Redraw 0x100058cb -> redraw(destiny) 0x10001933: drawn at its own
    // position (+0x7c/+0x80)
    d->setDestiny(s.w, s.h);
    d->redrawInto(s);
    setSurface(cv, s);
}

void setBackgroundCopy(gfx::Canvas& cv, const formats::Bitmap& bmp, int x, int y) {
    gfx::Surface s;
    s.resize(bmp.w, bmp.h);
    gfx::blit(s, bmp, x, y, 0xff);
    setSurface(cv, s);
}

namespace {
// risp: CWindow::QuitOnError 0x10063430 for a file the background's CImage / CTarga / CPSD could not open: the open's
// error 2000 with the CError type 1 (GameProfile::quitOnError, window_risp.cpp quitOnErrorRisp): the box, then
// PostQuitMessage ends the run
void quitOnMissingRisp(Container* c, const std::string& name) {
    engine::Engine* en = c ? c->engine() : nullptr;
    if (auto q = engine::game().quitOnError; q && en) q(*en, 2000, 1, name);
}
}  // namespace

static void setBackgroundOfFile(gfx::Canvas& cv, Container* cont, const std::string& n, const std::string& path);

void setBackgroundFile(gfx::Canvas& cv, Container* cont, const std::string& n, const std::string& path) {
    // (a save state's mark: every setter clears it, so a load that failed keeps the one of what stays)
    const std::string made = cv.bkgMade;
    cv.bkgMade = "?";
    setBackgroundOfFile(cv, cont, n, path);
    if (cv.bkgMade.empty()) cv.bkgMade = path, cv.bkgMadeName = n;
    else cv.bkgMade = made;
}

static void setBackgroundOfFile(gfx::Canvas& cv, Container* cont, const std::string& n, const std::string& path) {
    engine::Engine* en = cont ? cont->engine() : nullptr;
    // CPath::GetExtension, lowered (CXString::Lower): img and jpg make a CImage(window, name)
    // 0x10003e04, psd a CPSD, ann a CAnimo, anything else no object, and SetBackground reads
    // its +8 through null
    std::string ext;
    size_t dot = n.rfind('.');
    if (dot != std::string::npos && n.find_first_of("\\/", dot) == std::string::npos)
        ext = script::lower(n.substr(dot + 1));
    if (engine::game().imageFileTgaBmp && (ext == "tga" || ext == "bmp")) {
        // riwc 0x10034ee0: "tga" a new CTarga(window, name) (0x100e08a0), "bmp" a new
        // CXBitmap(window, name) (0x10014630)
        if (ext == "bmp") {
            // the CXBitmap ctor only runs the CGraphicsObject one: no load, +8 stays 0, so the
            // background becomes its empty 0 x 0 picture
            gfx::Surface s;
            setSurface(cv, s);
            return;
        }
        // CTarga::Load(CXString) 0x100e0a50: +8 = (CFile::Open gave 0, the success), so a file that
        // does not open leaves +8 0 and an empty CTarga becomes the background (as a CPSD does).
        // an opened one goes through Load(CFile*) 0x100e09b0, whose +8 the Close after it overwrites
        // with the CFile's own (0): the background is always replaced. SetBackground 0x100d1460 makes
        // a surface of its Size() and draws it in: no pixels draw nothing (the surface as made, 0 here)
        auto f = platform::vfs().read(path);
        // risp's CTarga::Load(CXString) 0x10057630: the Open error (no big file in the port) stays in the CError, so
        // LastError is set and CWindow::QuitOnError 0x10063430 (this, name) runs: the box and the end of the run
        if (!f && engine::game().imageFileRisp) quitOnMissingRisp(cont, n);
        formats::Bitmap t;
        if (f && engine::game().targaLoad) engine::game().targaLoad(*f, t);
        gfx::Surface s;
        s.resize(std::max(0, t.w), std::max(0, t.h));
        if (!t.px.empty() && t.px.size() == s.px.size()) s.px = t.px;
        setSurface(cv, s);
        return;
    }
    // risp's CImageFile::Load 0x100243f0 knows "tga" "bmp" "img" "psd" "ann" (0x100a1558 .. 0x100a1548), five
    // separate ifs and no "jpg": a jpg leaves the object null, and CRefreshScreen::SetBackground(CXString) 0x1004c8f0
    // reads CError::LastError at its +0x10
    const bool noJpg = engine::game().imageFileRisp;
    if (ext != "img" && (ext != "jpg" || noJpg) && ext != "psd" && ext != "ann") {
        if (strictMode()) strictCrash("CRefreshScreen::SetBackground 0x100cc870");
        return;
    }
    if (!en) return;
    if (ext == "img" || ext == "jpg") {
        // the CImage(CWindow*, CXString) ctor N 0x100c22d0: +0x14 = name, +8 = CImage::Load(name,
        // true) (0x10005a38), whose name test (the game profile's imageNameIsImg) picks the IMG
        // reader or CImage::load, the JPEG decoder, which returns 0. a load error (+8 non zero)
        // keeps the old background
        if (!engine::game().imageNameIsImg(n)) {
            auto j = formats::loadJpegFile(platform::vfs().read(path), 16);
            setBackgroundCopy(cv, j->bmp, 0, 0);
            return;
        }
        // the picture's surface is there already, the file as it was read for it: the one of the game this one took
        // over from (a state loaded into its scene, Resources::keepBackground), or this game's own canvas's for
        // another canvas (a save state drawing the file again to tell its changes). setBackgroundCopy below is a
        // function of the file alone, so these pixels are its result; the file loaded then and loads now
        const std::string key = platform::Vfs::normalize(path);
        if (cv.bkgPlain()) {
            if (gfx::KeptBackground k = en->resources().takeBackground(key)) {
                cv.setBackgroundPixels(k.w, k.h, std::move(k.px));
                cv.bkgPixelsOf = key, cv.bkgPixelsGen = k.gen;
                return;
            }
            gfx::Canvas& own = en->canvas();
            if (&cv != &own && own.background() && own.bkgPlain() && own.bkgPixelsOf == key &&
                own.bkgPixelsGen == platform::vfs().generation(key) && !platform::vfs().inSaveFolder(key)) {
                cv.setBackgroundPixels(own.background()->w, own.background()->h, std::vector<uint16_t>(own.bkgPixels()));
                cv.bkgPixelsOf = key, cv.bkgPixelsGen = own.bkgPixelsGen;
                return;
            }
        }
        auto img = en->resources().img(path);
        // ric's CImage::Load 0x1002fb10: a file that does not open is named in a message box (QuitOnError)
        if (!img && engine::game().imageFileRisp) {
            // risp: CImage(CWindow*, CXString) 0x10023630 -> Load(name, true) 0x10023bb0, whose missing file goes
            // to QuitOnError (image_risp.cpp)
            if (!platform::vfs().exists(path)) quitOnMissingRisp(cont, n);
        } else if (!img)
            if (auto f = engine::game().imageFileMissing; f && !platform::vfs().exists(path)) f(n);
        if (img && img->bmp) {
            setBackgroundCopy(cv, *img->bmp, img->x, img->y);
            cv.bkgPixelsOf = key, cv.bkgPixelsGen = img->gen;
        }
    } else if (ext == "psd") {
        // CPSD(window, name) 0x10003454 -> Load 0x10002644: the layers (Load(CFile*)
        // 0x100010fa) go to +0x158 as separate objects, the CPSD's own pixels and size stay
        // empty (CGraphicsObject::Load(CFile*) 0x100019e2 only returns +8), and an open
        // failure skips the parse with +8 = 0: either way a 0 x 0 background
        gfx::Psd psd;
        // risp's CPSD::Load(CXString) 0x1004a110: an open that fails leaves LastError set (no big file in the port):
        // QuitOnError(this, name) 0x10063430
        if (engine::game().quitOnError && !platform::vfs().exists(path)) quitOnMissingRisp(cont, n);
        psd.load(platform::vfs().read(path));
        gfx::Surface s;
        setSurface(cv, s);
    } else {
        // CAnimo(window, name) 0x1000739c -> CAnimo::Load 0x100020bd: the first event's
        // first frame (getFirstEvent / SetEventFrame); a load error keeps the old background
        Animo an(cont, nullptr);
        an.loadFile(n, true);
        if (an.currentBitmap()) setBackgroundCopy(cv, &an);
    }
}

void setBackgroundFill(gfx::Canvas& cv, uint16_t color) {
    gfx::Surface s;
    // CWindow::GetScreenSize 0x100057db
    s.resize(cv.width, cv.height);
    std::fill(s.px.begin(), s.px.end(), color);
    setSurface(cv, s);
}

void canvasRedrawFrame(gfx::Canvas& cv, bool initial, const std::function<void()>& onInitialUpdate,
                       const std::function<void()>& draw) {
    if (engine::game().canvasRedrawRiu) {
        // riu's CRefreshScreen::Redraw 0x1008bf60: notify 0x1008b800 has no +0x188 gate and reads the list again each
        // step; the observer's slots 0 / 4 / 8 (0x10044820 / 0x100448d0 / 0x10044980) are ONINITIALUPDATE /
        // ONUPDATE / ONUPDATED, each only with its handler. not updated yet: notify(0), onInitialUpdate (vt 0x24),
        // CWindow::Invalidate; else notify(1) and onCanvasRefreshed (empty). then __redraw 0x1008ba60 (no notify
        // inside) and notify(2), every frame; no ONINITIALUPDATED
        auto notifyRiu = [&](CanvasEvent e) {
            auto& v = observers();
            for (size_t i = 0; i < v.size(); i++)
                if (v[i]->canvas() == &cv) v[i]->onCanvasEvent(e);
        };
        if (initial) {
            notifyRiu(CanvasEvent::InitialUpdate);
            if (onInitialUpdate) onInitialUpdate();
            // CWindow::Invalidate (risp 0x10062e70 from CRefreshScreen::Redraw 0x1004ccf0, riu 0x100a49e0 from
            // 0x1008bf60): the whole screen; riu also sets the bool CWindow::Redraw invalidates with once more after
            // presenting
            if (gfx::regionsActive()) {
                cv.invalidate(nullptr);
                if (engine::game().refreshRegions == 2) cv.reinvalidate = true;
            }
        } else {
            notifyRiu(CanvasEvent::Update);
            if (auto f = engine::game().unitCanvasRefreshed) f();
        }
        if (draw) draw();
        notifyRiu(CanvasEvent::Updated);
        return;
    }
    if (initial) {
        fireCanvasEvent(cv, CanvasEvent::InitialUpdate);
        if (onInitialUpdate) onInitialUpdate();
        // model 3 CRefreshScreen::Redraw (ric 0x100ca210, riwc 0x100d28c0): a unit not yet updated: CWindow::Invalidate and the
        // bool CWindow::Redraw 0x100ea1d0 invalidates with once more after presenting
        if (gfx::regionDll() == 3) {
            cv.invalidate(nullptr);
            cv.reinvalidate = true;
        }
    }
    // __redraw: the first queue entry decides both notifications
    bool any = !cv.items().empty();
    if (any) fireCanvasEvent(cv, CanvasEvent::Update);
    if (draw) draw();
    if (any) fireCanvasEvent(cv, CanvasEvent::Updated);
    // riwc 0x100d28c0 returns straight after __redraw: no observer slot 1
    if (initial && !engine::game().noInitialUpdated) fireCanvasEvent(cv, CanvasEvent::InitialUpdated);
}

formats::Bitmap graphicsCopy(const formats::Bitmap& src, gfx::Rect& clip) {
    formats::Bitmap out;
    if (clip.x0 != clip.x1 && clip.y0 != clip.y1) {
        const int w = clip.x1 - clip.x0, h = clip.y1 - clip.y0;
        // the rows read src at (y0 + row) * src w + x0, w pixels each, with no test
        // the first index is one 32 bit imul and add (0x100b81d0); last is where the rows then end
        const int32_t first = wrap32::add32(wrap32::mul32(src.w, clip.y0), clip.x0);
        const int64_t last = first + (int64_t)(h - 1) * src.w + w;
        if (w < 0 || h < 0 || first < 0 || last > (int64_t)src.px.size()) {
            if (strictMode()) strictCrash("CGraphicsObject::Copy 0x100b81d0 (the clip outside the data)");
            clip = {};
            return out;
        }
        out.w = w;
        out.h = h;
        out.px.resize((size_t)w * h);
        for (int r = 0; r < h; r++)
            std::copy_n(src.px.begin() + first + (std::ptrdiff_t)r * src.w, w, out.px.begin() + (std::ptrdiff_t)r * w);
        if (src.hasAlpha()) {
            out.alpha.resize((size_t)w * h);
            for (int r = 0; r < h; r++)
                std::copy_n(src.alpha.begin() + first + (std::ptrdiff_t)r * src.w, w, out.alpha.begin() + (std::ptrdiff_t)r * w);
        }
        clip = {};
        return out;
    }
    return src;
}

std::string imgFileData(const formats::Bitmap& bmp, int x, int y, int compression) {
    std::string out;
    auto put = [&](uint32_t v) {
        for (int i = 0; i < 4; i++) out.push_back((char)((v >> (8 * i)) & 0xff));
    };
    uint32_t size = (uint32_t)bmp.w * bmp.h * 2;
    put(0x4b4950);  // "PIK"
    put((uint32_t)bmp.w);
    put((uint32_t)bmp.h);
    put(16);
    put(size);
    put(0);
    put((uint32_t)compression);
    put((uint32_t)bmp.alpha.size());
    put((uint32_t)x);
    put((uint32_t)y);
    for (uint16_t p : bmp.px) {
        out.push_back((char)(p & 0xff));
        out.push_back((char)(p >> 8));
    }
    out.append(bmp.alpha.begin(), bmp.alpha.end());
    return out;
}

// ---- CMC_CanvasObserver_Runner::run 0x10003a8f ------------------------------------------

// what a CMC_CanvasObserver_Runner::run case (body N 0x1004cde0, the 12 cases read) reads through
// getCanvas, the window's CRefreshScreen (+0x70), when a ~CButton (0x100a3130) deleted it
// (freedgfx.h). ENABLENOTIFY 0x10001870 does not read it (not listed)
static const FreedCase kFreedCanvasObserverCases[] = {
    {"ADD", "CMC_CanvasObserver_Runner::add 0x1004c480 (the screen ~CButton 0x100a3130 deleted)", 1},
    {"PASTE", "CMC_CanvasObserver_Runner::paste 0x1004cce0 (the screen ~CButton 0x100a3130 deleted)", 3},
    {"REMOVE", "CMC_CanvasObserver_Runner::remove 0x1004c540 (the screen ~CButton 0x100a3130 deleted)", 1},
    {"REDRAW", "CMC_CanvasObserver_Runner::redraw 0x1004cc70 (the screen ~CButton 0x100a3130 deleted)", 0},
    {"REFRESH", "CMC_CanvasObserver_Runner::refresh 0x1004c450 (the screen ~CButton 0x100a3130 deleted)", 0},
    {"SAVE", "CMC_CanvasObserver_Runner::save 0x1004c990 (the screen ~CButton 0x100a3130 deleted)", 1},
    {"GETGRAPHICSAT", "CMC_CanvasObserver_Runner::getGraphicsAt 0x1004c660 (the screen ~CButton 0x100a3130 deleted)", 2},
    {"SETBKGPOS", "CMC_CanvasObserver_Runner::setBkgPos 0x1004c870 (the screen ~CButton 0x100a3130 deleted)", 2},
    {"SETBACKGROUND", "CMC_CanvasObserver_Runner::setBackground 0x1004c5b0 (the screen ~CButton 0x100a3130 deleted)", 1},
    {"MOVEBKG", "CMC_CanvasObserver_Runner::moveBkg 0x1004c900 (the screen ~CButton 0x100a3130 deleted)", 2},
    {"GETBPP", "CMC_CanvasObserver_Runner::getBpp 0x1004ccb0 (the screen ~CButton 0x100a3130 deleted)", 0},
};

Value CanvasObserver::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    engine::Engine* en = container_ ? container_->engine() : nullptr;
    if (!en) return Object::call(ctx, m, a);
    gfx::Canvas& cv = en->canvas();
    touchFreedCase(&en->screenObject(), kFreedCanvasObserverCases, m, a.size());
    auto argInt = [&](size_t i) { return i < a.size() ? a[i].toInt() : 0; };
    auto argStr = [&](size_t i) { return i < a.size() ? a[i].toStr() : std::string(); };
    Container* cont = ctx.cont ? ctx.cont : container_;
    // getBackgroundIfc 0x10005efc is the manager's surface, null without a background
    auto background = [&](const char* fn) -> gfx::Surface* {
        gfx::Surface* b = cv.background();
        if (!b && strictMode()) strictCrash(fn);
        // (a save state's mark: its pixels may be written from here)
        cv.bkgFile.clear();
        return b;
    };
    if (auto own = engine::game().observerRunner)
        if (Value r; own(*this, ctx, m, a, r)) return r;
    // refresh 0x10002a90: Invalidate(NULL) (risp's run 0x1002dc80 "refresh", riu's refresh 0x10044c90): a region
    // while they run, else every frame is drawn whole anyway
    if (m == "REFRESH") {
        if (gfx::regionDll()) cv.invalidate(nullptr);
        return {};
    }
    if (m == "ADD") {
        // add 0x10001712: put(object, priority); the priority is integer argument 0 when
        // there are two or more, else 1000. a missing object is ignored by put 0x10004151
        // getParameterString 0, then with two or more getParameterInteger 0 again (rikn 0x1004c49f / 0x1004c4b3,
        // riwc 0x1005e6cc / 0x1005e6e0, ric 0x1005941c / 0x10059430)
        const std::string name = argStr(0);
        int prio = a.size() > 1 ? argInt(0) : 1000;
        cv.put(graphicsObject(cont, name), prio);
        return {};
    }
    if (m == "REMOVE") {
        // remove 0x10001c08: operator>> 0x100012d0, null ignored
        if (gfx::Drawable* d = graphicsObject(cont, argStr(0))) cv.remove(d);
        return {};
    }
    if (m == "SETBACKGROUND") {
        // setBackground 0x10004232: a graphics object by name (SetBackground 0x1000696a), else
        // a file (0x1000299b), then Invalidate(NULL). both end in a private copy
        std::string n = argStr(0);
        if (gfx::Drawable* d = graphicsObject(cont, n)) {
            setBackgroundCopy(cv, d);
            // ric's setBackground 0x100594f0 (riwc 0x1005e7a0): the screen's Invalidate(NULL) after, a region while they run
            if (gfx::regionDll() == 3) cv.invalidate(nullptr);
            return {};
        }
        setBackgroundFile(cv, cont, n, engine::resolveFile(n, cont ? cont->fileDir() : ""));
        if (gfx::regionDll() == 3) cv.invalidate(nullptr);
        return {};
    }
    if (m == "GETGRAPHICSAT" || m == "GETGRAPHICSAT2") {
        // getGraphicsAt 0x10003f0d: x, y [, onlyVisible [, min, max [, ignoreAlpha]]], min/max -1
        // when missing; case 13 (GETGRAPHICSAT2) passes true for the parent search 0x10004c0f. read in order:
        // getParameterInteger 0, 1, getParameterBool 2, getParameterInteger 3, 4, getParameterBool 5 (rikn
        // 0x1004c6a8..0x1004c710, riwc 0x1005e85a.., ric 0x100595aa..)
        const int x = argInt(0);
        const int y = argInt(1);
        bool onlyVisible = a.size() > 2 && a[2].toBool();
        int mn = a.size() > 4 ? a[3].toInt() : -1;
        int mx = a.size() > 4 ? a[4].toInt() : -1;
        // riu 0x10044e30 (listing 0x10044eae): more than 3 arguments read 3 and 4 (vt 0x34 with 3 and 4); with 4 the
        // second is CMC_Runner::getParameter 0x10061c40's read one past the vector
        if (engine::game().graphicsAtMinMaxFrom4 && a.size() == 4) {
            mn = a[3].toInt();
            if (strictMode()) strictCrash("CMC_Runner::getParameter 0x10061c40 (getGraphicsAt 0x10044e30, argument 4 of 4)");
            mx = 0;
        }
        bool ignoreAlpha = a.size() > 5 && a[5].toBool();
        gfx::Drawable* d = cv.graphicsAt(x, y, onlyVisible, mn, mx, ignoreAlpha);
        // riwc 0x1005e230 (from its runner 0x1005e820, the same arguments): the name in the observer's
        // own container (+0x3c, the one it was made in), the calling script's not passed
        Container* nameIn = engine::game().graphicsAtOwnContainer ? container_ : cont;
        std::string n = d ? graphicsObjectName(nameIn, d, m == "GETGRAPHICSAT2") : "";
        return Value::ofStr(n.empty() ? "NULL" : n);
    }
    if (m == "MOVEBKG") {
        // moveBkg 0x100058bc: Move(x, y) (vtable 0x6c) on the background surface, Invalidate
        // getParameterInteger 0, then 1, before the surface is asked for (0x1004c912 / 0x1004c920)
        const int x = argInt(0);
        const int y = argInt(1);
        if (background("CMC_CanvasObserver_Runner::moveBkg 0x1004c900")) cv.moveBackground(x, y);
        // riu's moveBkg 0x10045110 / ric's 0x100597e0 (riwc 0x1005ea90): Invalidate(NULL) after
        if (gfx::regionDll() >= 2) cv.invalidate(nullptr);
        return {};
    }
    if (m == "SETBKGPOS") {
        // setBkgPos 0x100041b5: setPosition(x, y) (vtable 0x58) on the surface, Invalidate
        // getParameterInteger 0, then 1, before the surface is asked for (0x1004c882 / 0x1004c890)
        const int x = argInt(0);
        const int y = argInt(1);
        if (background("CMC_CanvasObserver_Runner::setBkgPos 0x1004c870")) cv.setBackgroundPos(x, y);
        // riu's setBkgPos 0x100450a0 / ric's 0x10059770 (riwc 0x1005ea20): Invalidate(NULL) after
        if (gfx::regionDll() >= 2) cv.invalidate(nullptr);
        return {};
    }
    if (m == "SAVE") {
        // save 0x10002aa9: file [, sx, sy [, x0, y0, x1, y1]]. a CGraphicsObject Copy of the
        // surface last drawn into (+0x15c, set by __redraw), cropped when x1 - x0 and y1 - y0
        // are both non zero, then the game's scale (game_<game>.cpp), then Save(file, 0). the
        // position stays 0
        if (a.size() > 3 && a.size() < 7 && strictMode()) strictCrash("CMC_Runner::getParameter 0x1007e540");
        // every argument is read first, in order, before +0x15c is: getParameterString 0, getParameterDouble 1 and
        // 2 (1.0 without), getParameterInteger 3..6 with more than three (rikn 0x1004c9d5..0x1004caca, riwc
        // 0x1005eb3a.., ric 0x1005988a..)
        const std::string file = argStr(0);
        const double sx = a.size() > 1 ? a[1].toDbl() : 1.0, sy = a.size() > 2 ? a[2].toDbl() : 1.0;
        int l = 0, t = 0, r = 0, bt = 0;
        if (a.size() > 3) l = argInt(3), t = argInt(4), r = argInt(5), bt = argInt(6);
        if (!cv.lastFrame) {
            // +0x15c is 0 before the first redraw: Copy 0x100042fa reads through null
            if (strictMode()) strictCrash("CGraphicsObject::Copy 0x100b81d0");
            return {};
        }
        checkPreScale(cv);
        // the last redraw was a hidden pass's (Canvas::redrawState): the picture is composed
        // now, from the state as it is now
        if (cv.lastFrameStale) cv.render(*cv.lastFrame);
        formats::Bitmap whole;
        whole.w = cv.lastFrame->w;
        whole.h = cv.lastFrame->h;
        whole.px = cv.lastFrame->px;
        // the surface is raw (compression 0) and keeps no clip here: the whole branch
        gfx::Rect noClip;
        formats::Bitmap b = graphicsCopy(whole, noClip);
        if (a.size() > 3) {
            // CGraphicsObject::crop (gfxCrop): rikn 0x100b7fc0, rikwa 0x100b89d0 and riwc 0x1002d4c0 raise left / top
            // to 0 and right / bottom to the size; ric's 0x10028d10 (called at 0x100599eb) walks the rect as given,
            // so MIASTO's SAVE("$COMMON\ZOOM.IMG",2,2,100,100,500,400) copies 400 x 300 and does not overrun
            if (r - l != 0 && bt - t != 0) b = gfxCrop(b, gfx::Rect{l, t, r, bt});
        }
        if (auto f = engine::game().observerSaveScaleDbl) f(b, sx, sy);
        else engine::game().observerSaveScale(b, a.size() > 1 ? (float)sx : 1.0f, a.size() > 2 ? (float)sy : 1.0f);
        platform::vfs().write(engine::resolveFile(file, cont ? cont->fileDir() : ""), imgFileData(b, 0, 0));
        return {};
    }
    if (m == "ENABLENOTIFY") {
        // enableNotify 0x10001870 (N 0x1004cc40): argument 0 (push 0 at 0x1004cc49) through the
        // runner's vtable 0x34, getParameterBool 0x10005f10 -> getParameter 0x1000605f, which reads
        // past the vector when there is none; into CRefreshScreen+0x188
        if (a.empty() && strictMode()) strictCrash("CMC_Runner::getParameter 0x1007e540");
        canvasNotify(cv) = !a.empty() && a[0].toBool();
        return {};
    }
    // redraw 0x100021a3: Invalidate(NULL) (vtable 0x100), then CWindow::Redraw(false) (vtable
    // 0x28 of +0x5c) draws at once while the app is active
    // ric's redraw 0x10059ac0 (riwc 0x1005ed70): the screen's Invalidate(NULL) first, then the window's Redraw
    if (m == "REDRAW") {
        if (gfx::regionDll() == 3) cv.invalidate(nullptr);
        return en->windowRedraw(false), Value{};
    }
    // getBpp 0x10005fd8: CRefreshScreen+0x48, the window depth
    if (m == "GETBPP") return Value::ofInt(cv.bpp);
    if (m == "PASTE") {
        // paste 0x10001893: name, x, y; getPosition saved, setPosition(x, y), redraw into the
        // background surface (bitmap coordinates), setPosition(the saved point), which takes an
        // anchor off again (Drawable::pasteInto). no Invalidate
        // getParameterString 0, getParameterInteger 1 and 2, all before the object is looked up (0x1004ccf5..
        // 0x1004cd11)
        const std::string name = argStr(0);
        const int x = argInt(1);
        const int y = argInt(2);
        gfx::Drawable* d = graphicsObject(cont, name);
        if (!d) return {};
        if (gfx::Surface* b = background("CGraphicsObject::redraw 0x100be600")) {
            cv.backgroundWritten();
            d->pasteInto(*b, x, y);
        }
        return {};
    }
    return Object::call(ctx, m, a);
}

}
