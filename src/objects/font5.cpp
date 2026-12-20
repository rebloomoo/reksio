#include "objects/font5.h"

#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "script/cnv.h"

namespace bloomoo::objects {

Font5::Font5(Container* c) : cont_(c) {}

Font5::Font5(Container* c, const std::string& name) : cont_(c) { load(name); }

Font5::Font5(Container* c, const script::CnvElement* e) : cont_(c) {
    fileName_ = e ? e->get("FILENAME") : "";
    load(fileName_);
}

Font5::~Font5() { deleteAnimo("~CFont5 0x100b3490 (the animo a copy deleted, deleted again)"); }

Font5::Font5(const Font5& o)
    : cont_(o.cont_), fileName_(o.fileName_), letters_(o.letters_), animo_(o.animo_), animoFreed_(o.animoFreed_),
      destiny_(o.destiny_), destinySet_(o.destinySet_) {}

Font5& Font5::operator=(const Font5& o) {
    if (this == &o) return *this;
    cont_ = o.cont_;
    fileName_ = o.fileName_;
    letters_ = o.letters_;
    // the old pointer is overwritten: the old animo is not deleted (memory only)
    animo_ = o.animo_;
    animoFreed_ = o.animoFreed_;
    destiny_ = o.destiny_;
    destinySet_ = o.destinySet_;
    return *this;
}

void Font5::deleteAnimo(const char* fn) {
    if (!animo_) return;
    if (animoFreed_ && *animoFreed_) {
        if (strictMode()) strictCrash(fn);
    } else if (animoFreed_) {
        *animoFreed_ = true;
    }
    animo_.reset();
    animoFreed_.reset();
}

bool Font5::load(const std::string& name) {
    deleteAnimo("CFont5::load 0x100b35b0 (the animo a copy deleted, deleted again)");
    animo_ = std::make_shared<Animo>(cont_, nullptr);
    animoFreed_ = std::make_shared<bool>(false);
    animo_->loadFile(name, true);
    letters_.clear();
    for (int i = 0; i < animo_->numImages(); i++) {
        if (formats::Bitmap* f = animo_->writableImage(i)) {
            if (!f->alpha.empty()) {
                const long long w = f->w, h = f->h;
                for (long long k : {0LL, w - 1, (h - 1) * w, h * w - 1}) {
                    if (k < 0 || k >= (long long)f->alpha.size()) {
                        if (strictMode()) strictCrash("CFont5::load 0x100b35b0 (a corner outside the alpha)");
                        continue;
                    }
                    f->alpha[(size_t)k] = 0;
                }
            }
        }
        // CXString::operator+=(char*) 0x100046ab of the record's +0
        const formats::AnnFrameRef* rec = animo_->frameRecord(0, i);
        if (!rec || !rec->namePtr) {
            if (strictMode()) strictCrash("CFont5::load 0x100b35b0 (the frame record's name through null)");
            continue;
        }
        letters_ += rec->name;
    }
    // SetDestiny(the animo, the window's +0x70): the screen. drawLetter sets +0x38 over it, and
    // nothing else of the class draws
    return animo_ != nullptr;
}

// +0x34 null (a CFont5(window) with no load): every member calls through it
static bool noAnimo(const Animo* a, const std::shared_ptr<bool>& freed, const char* fn) {
    if (a && !(freed && *freed)) return false;
    if (strictMode()) strictCrash(fn);
    return true;
}

int Font5::getAlphabetHeight() const {
    if (noAnimo(animo_.get(), animoFreed_, "CFont5::getAlphabetHeight 0x100b3540 (no animo)")) return 0;
    int best = 0;
    for (int i = 0; i < animo_->numImages(); i++) {
        int h = animo_->imageH(i);
        if (best < h) best = h;
    }
    return best;
}

// CXString::Find(char, 0) 0x100fd530: from 0 to the first nul; c itself never a nul
static int findLetter5(const std::string& s, char c) {
    for (size_t i = 0; i < s.size() && s[i] != '\0'; i++)
        if (s[i] == c) return (int)i;
    return -1;
}

std::pair<int, int> Font5::getLetterSize(char c) const {
    int i = findLetter5(letters_, c);
    if (i != -1 && noAnimo(animo_.get(), animoFreed_, "CFont5::getLetterSize 0x100b3790 (no animo)")) return {0, 0};
    if (i == -1 || i >= animo_->numImages()) return {0, 0};
    return {animo_->imageW(i), animo_->imageH(i)};
}

int Font5::drawLetter(int x, int y, char c) {
    int i = findLetter5(letters_, c);
    // SetDestiny(+0x38): uninitialised until setDestiny
    if (!destinySet_ && strictMode()) strictCrash("CFont5::drawLetter 0x100b3880 (+0x38 never set)");
    if (noAnimo(animo_.get(), animoFreed_, "CFont5::drawLetter 0x100b3880 (no animo)")) return 0;
    animo_->setFramePositions(x, y);
    if (i == -1 || i >= animo_->numImages()) return 0;
    animo_->setFrame(i);
    if (destiny_) {
        animo_->draw(*destiny_);
    } else if (destinySet_ && strictMode()) {
        // a null destiny: CGraphicsObject::Redraw's own queue onto the window's screen, which
        // nothing here models
        strictCrash("CFont5::drawLetter 0x100b3880 (a null destiny)");
    }
    return animo_->imageW();
}

int Font5::getLengthInPixels(const std::string& s, int spacing) const {
    int len = 0;
    for (char c : s) {
        if (c == ' ') len += getLetterSize('A').first;
        else len += getLetterSize(c).first + spacing;
    }
    return len;
}

}  // namespace bloomoo::objects
