#pragma once
// risp's text group: what the risp row asks of it besides
// applyRispText
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace bloomoo::gfx {
class Drawable;
}
namespace bloomoo::script {
struct CnvElement;
struct Ctx;
struct Value;
class Args;
}
namespace bloomoo::objects {
class Object;
class Text;
class EditBox;
class SimpleFont;
class FontCollection;
// misc_risp.cpp: CMC_Text::resolveJustify 0x1003ef30, onCollision 0x1003f040 / onCollisionFinished 0x1003f070
int resolveJustifyRisp(const std::string& s);
void textCollisionRisp(Text& t, gfx::Drawable* a, const char* signal);
// editbox_risp.cpp: ~CMC_EditBox 0x10030100 (game().editBoxDtor)
void editBoxDtorRisp(EditBox& b);
// the unit's vt 0x50 (CUnit6::getObject 0x1005d8d0: its object of that name, upper cased; null when none), taken as
// a font
using UnitObjectRisp = std::function<SimpleFont*(const std::string& name)>;
// editbox_risp.cpp: CFontCollection(CWindow*, CUnit6*, CMElement*) 0x1001cbd0, for CUnit6::resolveObjects
// 0x1005def0's FONTSCOLLECTION element (risp-core's unit): the unit's fonts by the children's names, not owned
std::unique_ptr<FontCollection> makeFontCollectionUnitRisp(const script::CnvElement& e, const UnitObjectRisp& unitObject);
}

namespace bloomoo::engine {

struct VfsFile;
// filemisc_risp.cpp: CFile::Read 0x1001a730 / Write 0x1001a770 (game().fileRead / fileWrite)
int32_t fileReadRisp(VfsFile& f, void* buf, int32_t n, size_t cap);
int32_t fileWriteRisp(VfsFile& f, const void* buf, int32_t n);

// the text group's slot of the risp row's runner dispatch (GameProfile::runnerRisp[4], risp-scene's ef8bbde9; the
// integration merge plugs it in): TEXT (textCallRiu, CMC_Text_Runner::run 0x1003f4a0), FONT (fontCallRiu,
// CMC_Font_Runner::run 0x10031d80) and DIALOG's SHOW (CMC_Dialog_Runner::run 0x1002f440, an empty body); true when it
// took the call, the answer in out
bool runnerRispText(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                    script::Value& out);

// the TEXT, FONT, EDITBOX and DIALOG names PIKLib61's run(CXString, CXVector*) chains do not compare (they fall to
// CMC_Runner::run 0x10037f60), for the risp row's runner dispatch (the scene group's)
bool runnerLacksRispText(int type, const std::string& m);

}
