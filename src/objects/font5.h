#pragma once
// CFont5: a font whose letters are the frames of an ann (a CAnimo of its own), and the
// application's default font slot that holds one
#include "gfx/surface.h"

#include <memory>
#include <string>
#include <utility>

namespace bloomoo::script {
struct CnvElement;
}

namespace bloomoo::objects {

class Animo;
class Container;

// unreachable in RiKN/RiKwA, every function of the class: no code of either dll makes a CFont5
// (the three ctors' stubs N 0x10002cd4, 0x1000489f, 0x10003e5e are named only by the export
// table) and the other members' callers are each other and the export table. N and W are the
// same listings but the CAnimo's size (0x258 / 0x260) and its vtable slots, one further in W
// (GetNOF 0x118 / 0x11c, GetFrame 0x11c / 0x120)
class Font5 {
public:
    // CFont5(window) N 0x100b3440 / W 0x100b3e50: +4 0, +8 0, +0xc 0, +0x10 the window, +0x14 and
    // +0x24 "", +0x34 (the animo) null; +0x38 (the destiny) is left as the memory was
    explicit Font5(Container* c);
    // CFont5(window, name) N 0x100b3a30 / W 0x100b4440: the same, then load(name) (+0x14 stays "")
    Font5(Container* c, const std::string& name);
    // CFont5(window, element) N 0x100b3b00 / W 0x100b4510: +0x14 = the element's FILENAME, then
    // load(+0x14)
    Font5(Container* c, const script::CnvElement* e);
    // ~CFont5 N 0x100b3490 / W 0x100b3ea0, riu 0x1001f6c0: the animo deleted (vt 0, 1), the two strings
    ~Font5();
    // the compiler's copy ctor N 0x10026e50 / W 0x100271a0, riu 0x1001fb30 and operator= N 0x10026ec0 / W
    // 0x10027210, riu 0x1001fc20: the CXObject part, the window, the two strings deep, the animo and the destiny
    // pointers as they are. the copy and the original share one CAnimo: the second dtor (or load) deletes it
    // again, and a member asked after the first delete reads freed memory (strict stops). operator= leaves its
    // own old animo undeleted. unreachable in every game: no caller but the export table
    Font5(const Font5& o);
    Font5& operator=(const Font5& o);

    // load N 0x100b35b0 / W 0x100b3fc0: the old animo deleted, new CAnimo(window, name)
    // (0x1000739c -> N 0x100af030), +0x24 = ""; per frame i < GetNOF: GetFrame(i)'s Size (vt 0xcc)
    // and alpha (+0xb0): with alpha, its four corners (0, w - 1, (h - 1) * w, h * w - 1) zeroed;
    // +0x24 += the name of event GetEventNo(0)'s frame record i (+0x1e0[0][i], read without a
    // check). then SetDestiny(the animo, the window's +0x70, the screen); true when the animo is
    // not null
    bool load(const std::string& name);
    // getAlphabetHeight N 0x100b3540 / W 0x100b3f50: the highest frame (vt 0xc8), 0 for none
    int getAlphabetHeight() const;
    // getLetterSize(char) N 0x100b3790 / W 0x100b41a0: (0, 0); i = +0x24's Find(c, 0)
    // (0x100fd530: up to the first nul, a nul never found); i != -1 and i < GetNOF: GetFrame(i)'s
    // Size
    std::pair<int, int> getLetterSize(char c) const;
    // getLetterWidth N 0x100b3830 / W 0x100b4240, getLetterHeight N 0x100b3850 / W 0x100b4260
    int getLetterWidth(char c) const { return getLetterSize(c).first; }
    int getLetterHeight(char c) const { return getLetterSize(c).second; }
    // drawLetter(CXPoint, char) N 0x100b3880 / W 0x100b4290 and the (int, int, char) one N
    // 0x100b3930 / W 0x100b4340 that calls it: i = Find(c, 0) first; SetDestiny(the animo, +0x38);
    // vt 0x60 SetPosition(p) (CAnimo::SetPosition(int, int) 0x10003eb3: every frame there, +0x7c
    // the current one's); the animo's +0x50 = 0; i != -1 and i < GetNOF: Seek(i) (0x10002bf3),
    // vt 0xac Redraw (CAnimo::Redraw 0x10014100: the frame at +0x7c onto the destiny, the global
    // position not added; a fresh CAnimo's is 0, as Animo::draw adds it), the animo's Width; else 0
    int drawLetter(int x, int y, char c);
    // getLengthInPixels(CXString, int spacing) N 0x100b3960 / W 0x100b4370: over the string's
    // length, ' ' adds getLetterSize('A')'s width, any other letter its own width + spacing
    int getLengthInPixels(const std::string& s, int spacing) const;
    // setDestiny N 0x10026e40 / W 0x10027190: +0x38
    void setDestiny(gfx::Surface* d) {
        destiny_ = d;
        destinySet_ = true;
    }

    const std::string& fileName() const { return fileName_; }  // +0x14
    const std::string& letters() const { return letters_; }    // +0x24
    Animo* animo() const { return animo_.get(); }               // +0x34
    gfx::Surface* destiny() const { return destiny_; }        // +0x38

private:
    Container* cont_ = nullptr;   // +0x10, the window
    std::string fileName_;        // +0x14
    std::string letters_;         // +0x24
    std::shared_ptr<Animo> animo_;  // +0x34
    // the animo was deleted by a copy that shares it (the pointer is left dangling)
    std::shared_ptr<bool> animoFreed_;
    // the animo deleted (vt 0, 1): a second delete of a shared one is a strict stop
    void deleteAnimo(const char* fn);
    gfx::Surface* destiny_ = nullptr;  // +0x38
    bool destinySet_ = false;
};

}  // namespace bloomoo::objects
