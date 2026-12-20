#pragma once
// risp's CUnit6::resolveObjects 0x1005def0 and what it makes (PIKLib61.dll, read with rea ghidra on the p6 server).
// loadDynamicCnv 0x1005dbe0 hands it what CMC_Scene::resolveObjects
// 0x10039d60 left of the unit's cnv (the scene's own NAME.cnv). RiSP's cnvs leave MUSIC and CANVASOBSERVER, which no
// branch takes: the game's data makes nothing here; a unit cnv of the types below does (tests/test_risp_int2b.cpp)
#include <string>
#include <vector>

namespace bloomoo::script {
struct CnvElement;
}

namespace bloomoo::objects {
class Container;
class Object;
class SeqNode;
class SwitchButtonRicRiuRisp;
struct PlaylistItemRisp;
}

namespace bloomoo::engine {

class Engine;
class SoundPlayer;
struct UnitRisp;

// CUnit6::resolveObjects 0x1005def0: a copy of the list (vt 0x10); each element's "type" (CMProperties::get, both
// names Upper'd) compared with operator== (case sensitive): "_IMAGE" ("_" + "IMAGE"), "_ANIMO", "SOUND", "FONT",
// "_BUTTON", "SWITCHBUTTON", "TEXT", "MTEXT", "SEQUENCE", "SIMPLEFONT", "FONTSCOLLECTION". a match is made, taken
// out of the copy (vt 0x3c) and listed: graphics and fonts through addObject (vt 0x58, 0x1005da00), _ANIMO and SOUND
// added to the playables (+0xbc's CXArray::add, vt 0x28, no name test), a SEQUENCE inserted at 0 (vt 0x38). the copy
// is what it returns (what no branch took). window: the container the unit's objects are made in
std::vector<const script::CnvElement*> unitResolveObjectsRisp(Engine& e, objects::Container* window, UnitRisp& u,
                                                              const std::vector<const script::CnvElement*>& elements);

// what the unit's lists hold, for the tests: the kind the entry was made as ("_IMAGE", "_ANIMO", ...), or "" for an
// entry this file did not make
std::string unitEntryKindRisp(const objects::PlaylistItemRisp* item);
// its object (Image, Animo, Button) and its CSwitchButton, null for the other kinds
objects::Object* unitEntryObjectRisp(const objects::PlaylistItemRisp* item);
objects::SwitchButtonRicRiuRisp* unitEntrySwitchButtonRisp(const objects::PlaylistItemRisp* item);
// a SOUND's CSound4 (loop: its +0xc4), a SEQUENCE's root and the keys of that root's observers in order (the unit
// first)
SoundPlayer* unitEntrySoundRisp(const objects::PlaylistItemRisp* item, bool* loop = nullptr);
objects::SeqNode* unitEntrySequenceRisp(const objects::PlaylistItemRisp* item);
std::vector<const void*> unitEntrySequenceNotifiersRisp(const objects::PlaylistItemRisp* item);

}
