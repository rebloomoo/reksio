// ric's own IMAGE code (RiC-Patched/PIKLIB8.dll, read with rea ghidra against riwc's BlooMooDLL.dll and N / W):
// CMC_Image::done and the message box of CImage::Load. the rest of the IMAGE family is the shared image.cpp
//
#include <cstdio>
#include "objects/image.h"

#include "engine/engine.h"
#include "engine/game_core_ric.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/freedgfx.h"
#include "objects/sequence.h"

namespace bloomoo::objects {

// CMC_Image::done 0x10073020. riwc's 0x10077f40 (and N 0x100630f0) take remove's answer: a CImage it deleted
// clears +0x54 and nothing else runs. ric's CResourcesManager::remove 0x100caf80 returns nothing (it still
// deletes the CImage when the entry's count reaches 0) and +0x54 stays as it was, so then:
// - a clone (+0x24) or an IMAGE outside a scene (module interface not 0x3ea) deletes +0x54 (vt 0 with 1), also
//   when remove already did: a second delete of the same CImage
// - removeCollisionsMonitoring (vt 0x8c) for every IMAGE, the deleting branch too, with the +0x54 it still holds
//   (the scene's vt 0xec only compares the pointer)
// - +0x54 = 0, CMC_Object::done
void imageDoneRic(Image& im) {
    if (im.hasImg_) {
        auto* en = im.eng();
        UnitResources* ur = en ? &unitResources(*en) : nullptr;
        Image* p = im.img_;
        const bool gone = ur && ur->contains(p) && ur->remove(p);
        if (gone) {
            p->visible = false;
            p->dieAsImage();
        }
        if (im.isClone || !(im.container_ && im.container_->type() == TScene)) {
            if (gone) {
                // the CImage remove deleted, deleted again
                if (strictMode()) strictCrash("CMC_Image::done 0x10073020 (delete of the CImage remove 0x100caf80 deleted)");
            } else {
                touchFreedGfx(p, "CMC_Image::done 0x10073020 (delete of the CImage ~CButton deleted)");
                if (ur && ur->uses(p) > 0) {
                    // the list keeps a freed CImage in the dll
                    if (strictMode()) strictCrash("CMC_Image::done 0x10073020 (a listed CImage deleted)");
                    ur->forget(p);
                }
                p->dieAsImage();
            }
        } else if (!gone && p != &im && im.imgRef_.get() == p && !(ur && ur->contains(p))) {
            im.leaked_.push_back(im.imgRef_);
        }
        im.removeCollisionsMonitoring();
        im.leaveImage();
    }
    im.Object::done();
}

// CImage::Load(CXString, bool) 0x1002fb10: CFile::Open 0x10020270 sets the CFile's +8 to 2000 when neither the
// language file nor the plain one opens, and the load sets the CImage's +8 to 0x7d0 (0x1002fdbd); any +8 then goes to
// CWindow::QuitOnError(window, this, name) 0x100e1b30, which for 2000 only builds "Wystąpił błąd krytyczny, plik: "
// (0x1010fd88) + name + " nie został odnaleziony." (0x1010fd6c) and calls MessageBoxA(+0x10, text, "", 0x10); it
// quits nothing and the load goes on. the box goes to stderr in both modes, as World's and Sekai's MessageBoxA do
// (world_riwc.cpp, sekai/host.cpp): the dll does not crash here, so no strictCrash. the box is ric-core's
// quitOnErrorRic (engine/window_ric.cpp)
void imageFileMissingRic(const std::string& name) { engine::quitOnErrorRic(2000, name); }

}
