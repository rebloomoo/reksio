#pragma once
// riu's object inspector dialog and the scene's VERSION text (RiU-piklib71/PIKLIB71.dll, read with rea ghidra).
// unreachable in riu: the two dialog functions are called only from a dialog procedure Ghidra made no function for
// (calls at 0x100a528c / 0x100a529f, the kind byte 0x102b55b8 written at 0x100a51b7 / 0x100a51ef), which no
// reached code refers to (census closure); the VERSION object's toString is its vtable 0x100b78e0's slot 0x14 only.
// the window calls (GetDlgItem, SendMessageA, CreateDialogParamA, SetWindowTextA) are not made: what they would
// show is returned
#include <string>
#include <vector>

namespace bloomoo::objects {
class Object;
class Container;
class Behaviour;
}

namespace bloomoo::engine {

class SceneBase;

// 0x100a2030: the objects the list box (item 1000) gets, as LB_ADDSTRING(name) + LB_SETITEMDATA(object): kind 5
// (the byte 0x102b55b8) the types 3, 4, 1, 2 one after the other, any other kind that type alone; each type's
// objects in getObjectsOfType order of the current scene
std::vector<objects::Object*> debugObjectListRiu(objects::Container* scene, int kind);

// 0x100a1d30: for a selected item (index != -1) the behaviour of its item data, a new dialog (resource 0x6f)
// shown with its name (item 0x3e9), its condition name (0x3ec) and its code (0x3eb) as the tokens of
// CStringTokenizer(code, "{};"), each followed by "\r"
struct DebugBehaviourTexts {
    std::string name, condition, code;
};
DebugBehaviourTexts debugBehaviourRiu(const objects::Behaviour& b);

// the VERSION object's toString 0x100a1ae0 (vt 0x14): "" += +0xc, ".", +0x10, ".", +0x14 (the numbers by
// CXString::operator+=(int))
std::string sceneVersionTextRiu(const SceneBase& s);

}
