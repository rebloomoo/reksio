#pragma once
// riwc's CMC_SceneUpdate (RiWC-Patched/BlooMooDLL.dll, read with rea ghidra; vtable 0x10118000, 0x48 bytes) and
// CMC_Scene::createUpdates 0x1009f000. a scene's update interface (+0x130): a CNetListener / CFileReceiver_Listener
// on the application's network peer that has the peer's file receiver fetch the scene's "index.net" and, from what
// arrives, the version and the file names. the port refuses the network: no receiver is made, so nothing arrives.
// unreachable in riwc: createUpdates' callers are itself (vt 0x118 per sub) and CMC_StructureParser::load
// 0x100ae529, which calls it only when the application's getUpdateIfc (+0x130) is set, and only createUpdates sets
// one (the CMC_Scene ctor 0x1009af30 zeroes it); Wehikul.exe names it only in .rdata vtable copies (0x409bbc,
// 0x409d2c, 0x40a054 through its import thunk 0x4082c2) and has no vt 0x118 call in its .text
#include <string>
#include <vector>

namespace bloomoo::engine {

class SceneBase;

// the slots CMC_Application_Runner's UPGRADE / NEEDSUPGRADE / getUpgradeProgress call (runners_riwc.cpp, through
// game_riwc.h): 0x1c needsUpgrade 0x100a2f00, 0x20 the progress 0x100a2f30, 0x24 upgrade 0x100a2f50
struct SceneUpdateRiwc {
    virtual ~SceneUpdateRiwc() = default;
    virtual bool needsUpgrade() = 0;       // vt 0x1c
    virtual int getUpgradeProgress() = 0;  // vt 0x20
    virtual void upgrade() = 0;            // vt 0x24
};

// the 0x1c-byte version object (0x100e8030, CMC_Scene +0xec): three numbers at +0x10, +0x14, +0x18
struct UpdateVersion {
    int v[3] = {0, 0, 0};
    // 0x100e8030 (text): the three 0, a CStringTokenizer on "." and up to three tokens toNumber'd into
    // +0x10, +0x14, +0x18 (the scene's VERSION, scene_riwc.cpp, and the index's)
    static UpdateVersion parse(const std::string& text);
    // toString (vt 0x1c, 0x100e8230): CXString("") += +0x10, += "." (0x1016a148), += +0x14, += ".b"
    // (0x1016c4f8), += +0x18; each int by CXString::operator+=(int) (_itoa): "1.0.b3"
    std::string toString() const;
};

// the received file of CFileReceiver_Listener's slot (vt 0 of the second vtable 0x10117ffc): +0x3c the name,
// +0x50 the size, +0x58 the data
struct ReceivedFile {
    std::string name;
    std::string data;
};
// 0x100e83b0 (this, other): +0x10 then +0x14 compared (1 above, -1 below, else 0); then +0x18 above gives 1 and
// below -1 whatever the first two said
int updateVersionCompareRiwc(const UpdateVersion& self, const UpdateVersion& other);

struct SceneUpdate : SceneUpdateRiwc {
    // the ctor 0x100a2660 (peer, scene): +8 the peer, +0xc the scene, +0x10 / +0x18 / +0x24 / +0x30 / +0x38 /
    // +0x44 0, two empty CXStrings; addNotifier on the peer; a connected peer (+0x34 == 1) gets a
    // CFileReceiver_Manager at +0x10 and add_file of the scene's index (refused here: strict stops)
    SceneUpdate(SceneBase* scene, bool peerConnected);
    SceneBase* scene;                 // +0xc
    bool peerConnected;               // +8, the peer, its +0x34
    bool receiver = false;            // +0x10, the CFileReceiver_Manager
    bool hasIndexVersion = false;     // +0x24 set
    UpdateVersion indexVersion;       // +0x24, read from the index
    int total = 0;                    // +0x28
    std::vector<std::string> names;   // +0x30
    bool namesSet = false;            // +0x30 not null (an index arrived)
    bool namesFreed = false;          // +0x30 deleted by reset and left pointing at the freed list
    std::string description;          // +0x14, the index's DESCRIPTION
    int dataSize = 0;                 // +0x2c, the index's DATA_SIZE
    int done = 0;                     // +0x44
    // ~CMC_SceneUpdate 0x100a2870 (scalar deleting 0x100a2640): reset (0x100a2840), the receiver (+0x10)
    // deleted, the two CXStrings freed
    ~SceneUpdate() override;
    // vt 0x14, 0x100a2840: the list at +0x30 flushed (its items and the list deleted, the pointer left), the
    // version at +0x24 deleted (vt 0 with 1) and set 0
    void reset();
    // CNetListener's slots (vtable 0x10118000): onMessage 0x100a2900, CFileReceiver_Manager::received(+0x10,
    // message): no receiver is made here (the network refused), so the call goes through null
    void onMessage();
    // onConnected 0x100a2910: empty, the string argument freed (CNetListener's own N 0x100206c0 the same)
    void onConnected(const std::string&) {}
    // onConnectionClosed 0x100a2920: OutputDebugStringA("AidemMedia server has disconnected.\n") (no window,
    // no stderr: the debugger's), the receiver deleted and +0x10 0
    void onConnectionClosed();
    // CFileReceiver_Listener's file slot 0x100a2950, true. "index.net" (equalsIgnoreCase): a CTextFileReader on
    // the data, its properties (0x100cdcc0 = script::readProperties): DESCRIPTION into +0x14, a new version
    // (0x100e8030) of VERSION into +0x24, FILES' list into +0x30, PACKED_SIZE into +0x28, DATA_SIZE into +0x2c,
    // +0x44 0; a name missing is CMProperties::get's null read through. any other file: chdir to the exe path,
    // the data folder and the scene's desc, a CFile of the name with the data written (refused here: strict
    // stops, the guard writes nothing), chdir back; +0x44 += the size, and when +0x28 <= +0x44 the scene's
    // onSignal("ONUPGRADED") (vt 0x88)
    bool fileReceived(const ReceivedFile& f);
    // 0x100a2f00: +0x44 == 0, +0x24 set and 0x100e83b0(+0x24, the scene's +0xec) > 0
    bool needsUpgrade() override;
    // 0x100a2f30: 0 when +0x28 is 0, else +0x44 * 100 / +0x28 (idiv)
    int getUpgradeProgress() override;
    // 0x100a2f50: with needsUpgrade (vt 0x1c) and a non-empty +0x30, every name to the receiver's add_file
    // (0x10023430) with the scene's desc: refused (strict stops)
    void upgrade() override;
};

// CMC_Scene::createUpdates 0x1009f000 (vt 0x118): with subs (+0xf4) each sub's createUpdates; without, when +0x130
// is null, new CMC_SceneUpdate(getMCApplication (vt 0xd8)->getUpdateIfc (vt 0x11c)->+8, this) into +0x130. the
// application's +0x130 is null (only this sets one), so the +8 read is through null: strict stops
void createUpdatesRiwc(SceneBase& s);

}
