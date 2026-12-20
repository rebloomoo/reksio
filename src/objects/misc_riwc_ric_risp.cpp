// what riwc's and ric's dlls share and rikn's and rikwa's do not: a CMC_Text_Runner handler, CText6::Redraw and the
// CSimpleFont6 letter redraw (RiWC-Patched/BlooMooDLL.dll and RiC-Patched/PIKLIB8.dll, read with rea ghidra, decompile
// and instruction listing; ric's bodies are riwc's with the vtable slots moved). the shared ones are in misc.cpp
#include "engine/game_riwc.h"
#include "objects/behaviour.h"
#include "objects/gfxref.h"
#include "objects/misc.h"

#include <algorithm>

namespace bloomoo::engine {

using objects::Text;
using script::Value;

bool textCallRiwc(Text& t, const std::string& m, script::Args& a, Value& out) {
    // setPosition 0x100b2a50 (ric 0x100aa350, the same listing plus toDebug("SETPOSITION"), which only frees the
    // string): getParameterInteger(0) into edi and (1) into esi, then the text's vt 0x64,
    // CGraphicsObject::SetPosition(int, int) 0x1002e520, with getValue of edi pushed twice (0x100b2a81,
    // 0x100b2a89): x for both x and y, the second argument only flushed. no justify rect moved, unlike
    // rikn / rikwa's setPosition, which moves it to (x, y) and calls setJustify
    if (m == "SETPOSITION") {
        if (a.size() < 2 && objects::strictMode())
            objects::strictCrash("CMC_Runner::getParameter (CMC_Text_Runner::setPosition 0x100b2a50)");
        const int x = a.empty() ? 0 : a[0].toInt();
        objects::gfxSetPosition(&t, x, x);
        out = {};
        return true;
    }
    return false;
}

void textRedrawRiwc(objects::TextLine& t, gfx::Surface* dst) { t.redrawRiwc(dst); }
void fontRedrawRiwc(objects::SimpleFont& f, gfx::Surface& dst) { f.redrawRiwc(dst); }

}

namespace bloomoo::objects {

// CGraphicsObject::redraw(dest) 0x1002f230 for a riwc or ric CSimpleFont6: its ctors (ric 0x100ccd60, 0x100cce60,
// 0x100ccfd0 = riwc's) (0x100d52f0, 0x100d53f0,
// 0x100d5560) leave +0x50 at the 1 the CGraphicsObject ctor 0x1002ce80 put there, so the letter's
// clip goes through the +0x50 block: nothing when the strip is off the destination; else the part
// on it in strip coordinates, cut by the clip unless that is empty (x1 == x0 or y1 == y0), and the
// result written back into the clip. drawLetter restores its own clip after the redraw
void SimpleFont::redrawRiwc(gfx::Surface& dst) {
    if (bmp.px.empty()) return;
    const int w = bmp.w, h = bmp.h;
    if (!(0 < x + w && 0 < y + h && x < dst.w && y < dst.h)) return;
    int vx0 = x < 0 ? -x : 0, vy0 = y < 0 ? -y : 0;
    int vx1 = w, vy1 = h;
    if (dst.w < w + x) vx1 = dst.w - x;
    if (dst.h < h + y) vy1 = dst.h - y;
    if (vx1 <= vx0 || vy1 <= vy0) return;
    if (clip.x1 == clip.x0 || clip.y1 == clip.y0)
        clip = {vx0, vy0, vx1, vy1};
    else
        clip = {std::max(vx0, clip.x0), std::max(clip.y0, vy0), std::min(vx1, clip.x1), std::min(vy1, clip.y1)};
    // a cut with x1 <= x0 or y1 <= y0 copies nothing
    if (clip.x1 <= clip.x0 || clip.y1 <= clip.y0) return;
    gfx::blit(dst, bmp, x, y, opacity, &clip);
}

// CText6::Redraw 0x100e1020 (listing read; ric 0x100d8940 the same with the vtable slots 4 lower): SetOpacity(+0xf8) on the font, then
// - multi font (vt 0x130): from the base font, per code: 1 takes the code's font, 6 its colour
//   (setColor vt 0x12c, also for colour 0: no test as rikn / rikwa have), 2 its letters. a letter
//   with the clip empty is drawLetter'd; else its box {x - +0x7c, 0, + getRealLetterWidth, Height}
//   cut by the clip: an empty cut advances getLetterWidth(prev, c) + 2, a cut that is not the
//   whole box sets the font's clip to it (minus the box's x), then drawLetter and the font's clip
//   back to 0. no word ranges, no word colours
// - single font: SetDestiny, every letter drawLetter'd, the advance plus 2
// then SetOpacity(0xff). the font colour is not saved or restored
void TextLine::redrawRiwc(gfx::Surface* dst) {
    if (!font) return;
    font->setOpacity(opacity);
    if (font->isMultifont()) {
        SimpleFont* f = coll()->base;
        int x = posX;
        const bool clipped = clip.x1 - clip.x0 != 0 && clip.y1 - clip.y0 != 0;
        for (auto& c : codes) {
            if (c.mode == 1) {
                f = c.font;
                continue;
            }
            if (c.mode != 2 && c.mode != 6) continue;
            if (!f) {
                if (strictMode()) strictCrash("CText6::Redraw 0x100e1020 (null font)");
                continue;
            }
            if (c.mode == 6) {
                f->setColor(c.color);
                continue;
            }
            const std::string& s = c.text;
            for (size_t k = 0; k < s.size(); k++) {
                const char prev = k ? s[k - 1] : 0;
                if (!clipped) {
                    x += f->drawLetter(dst, x, posY, prev, s[k]);
                    continue;
                }
                const int lx = x - posX;
                const gfx::Rect lr{lx, 0, lx + f->getRealLetterWidth(s[k]), height};
                gfx::Rect cr = commonRect(lr, clip);
                if (cr.x1 - cr.x0 == 0 || cr.y1 - cr.y0 == 0) {
                    x += f->getLetterWidth(prev, s[k]) + 2;
                    continue;
                }
                if (cr.x0 != lr.x0 || cr.y0 != lr.y0 || cr.x1 != lr.x1 || cr.y1 != lr.y1) {
                    cr.x0 -= lx;
                    cr.x1 -= lx;
                    f->setClippingRect(s[k], cr);
                }
                x += f->drawLetter(dst, x, posY, prev, s[k]);
                f->clip = {};
            }
        }
    } else {
        int x = posX;
        for (size_t k = 0; k < text.size(); k++) {
            const char prev = k ? text[k - 1] : 0;
            x += font->drawLetter(dst, x, posY, prev, text[k]) + 2;
        }
    }
    font->setOpacity(0xff);
}

}
