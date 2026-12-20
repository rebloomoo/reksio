#pragma once
// CMC_Integer / CMC_String / CMC_Bool / CMC_Double as script objects
#include "objects/archive.h"
#include "objects/object.h"
#include "script/xstring.h"

namespace bloomoo::objects {

class Variable : public Object {
public:
    Variable(Container* c, std::string name, VType t);

    bool isVariable() const override { return true; }
    Value value() const override { return v_; }
    CxBuf toStringBuf() const override;
    VType vtype() const { return v_.type; }

    std::vector<std::string> signalNames() const override;

    // CMC_*::set with conversion, fires onChange(changed)
    void set(const Value& v, bool tail = false);
    // raw assignment without signals
    void setRaw(const Value& v) { take(v); }
    void clear();
    void inc();
    void dec();
    void setDefault(const Value& v) { def_ = convertTo(v); }
    void resetIni();
    // CMC_Variable::onChange
    void onChange(bool changed, bool tail = false);
    // swap for bools (toggle)
    void toggle();
    // CMC_Double::swap: the first parameter unless it equals the value, else the second; raw +0x50 reads
    void swapDbl(const Value& p1, const Value& p2, bool tail = false);
    // CMC_Bool::restore: >> int over +0x50, so the default byte +0x51 and +0x52, +0x53 take the dword's upper bytes
    void restoreBoolDword(uint32_t dw);
    // CMC_Variable::init 0x10007a77: a TOINI variable takes its value from the ini first
    void init() override;

    // the typed setValue / getValue of one class used on an object of any type, like the
    // runner does (CMC_Integer::setValue on a DOUBLE writes the low dword of the double)
    void writeInt(int x);       // CMC_Integer::setValue 0x10003ca6
    void writeDbl(double x);    // CMC_Double::setValue 0x10001505
    // riwc's CMC_String::upper 0x100ac510: CXString::Upper of the text, no changed signal (vt 0xc4)
    void upperNoSignal() { v_.s = script::upper(v_.s); }
    int readInt() const;        // CMC_Integer::getValue 0x10005beb
    double readDbl() const;     // CMC_Double::getValue 0x10004f43

    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    // the run switch's later cases (sqrt on): two functions, each small enough for webkit's wasm omg tier, which takes a
    // gigabyte and more compiling an asyncify function past 25 kb (rikwa's RTYPE: 1.8 gb in the page's process, 5.2 gb
    // threaded; ios kills the page). virtual: the wasm optimizer puts a function with one direct caller back into it
    virtual Value callLater(script::Ctx& ctx, const std::string& method, script::Args& args, bool tail, script::VType t);
    std::unique_ptr<Object> cloneObject() override;

    // net and serialize (no element of either game is NETPEER or INTERNET, none has NETNOTIFY,
    // no ^STOREBINARY(): unreachable in RiKN / RiKWA)
    // getBufferLen: CMC_Integer N 0x100687e0 8, CMC_Bool 0x10046160 5, CMC_Double 0x100533a0 0xc,
    // CMC_String 0x1008ff40 +4 + 5
    int bufferLen() const;
    // netstore: CMC_Integer N 0x100687f0 {1, value}, CMC_Bool 0x10046170 {3, byte == 1}, CMC_Double
    // 0x100533b0 {4, the 8 bytes}, CMC_String 0x1008ff50 {2, strcpy of the text}; bufferLen bytes,
    // what the store leaves is the caller's buffer (0 here)
    std::string netstore() const;
    static std::string netstoreOf(const Value& v);
    // netrestore from p (the type id at p, the value at p + 4), no signal: CMC_Integer N 0x10068810,
    // CMC_Bool 0x10046190 (byte == 1), CMC_Double 0x100533d0, CMC_String 0x1008ff80 (operator=(char*))
    void netrestore(const std::string& buf, size_t off);
    // CMC_Variable::onNetChange N 0x1009a390: ONNETCHANGE when its flag ([5]) is set, then +0x4d
    // cleared around vt 0xa0 set(the variable), then put back
    void onNetChange(const Value& v);
    // CMC_Variable::serialize N 0x1009a7a0 (CMC_Object::serialize first, not part of the rewrite):
    // << / >> the bytes +0x4c, +0x4d; then CMC_Integer N 0x10068870 value and default ints, CMC_Bool
    // 0x10046200 (<< the two bytes, >> an int into +0x50 and an int into +0x51), CMC_Double
    // 0x10053440 (fixed point doubles), CMC_String 0x10090060 (value +0x50 and default +0x60)
    void serialize(XArchive& ar);
    // vt 0x98: CMC_Object::serialize 0x100016bd first, then the body above
    void archive(XArchive& ar) override {
        serializeBase(ar);
        serialize(ar);
    }

    bool toIni = false;
    bool netNotify = false;  // +0x4d: TOINI or NETNOTIFY
    Value def_;

private:
    template <class T>
    friend struct engine::state::StateIo;
    Value convertTo(const Value& v) const;
    // v_ = the converted value; a STRING's capacity moves as operator= 0x100fc5c0 moves it
    void take(const Value& v);
    Value v_;
    // what CMC_Integer::setValue and CMC_Double::setValue leave on a BOOL: +0x52, +0x53 and the four
    // bytes past the 0x54 byte object. the heap's until then, unknown, 0 here
    uint16_t boolPad_ = 0;
    uint32_t boolPast_ = 0;
};

// CMC_VariableFactory::netrestore N 0x1009f080: by the type id at off, 1 int, 2 string, 3 bool, 4
// double alloc'd (a pooled temporary) and its netrestore; false for another id (vt 0xdc on null:
// strict stops)
bool netrestoreValue(const std::string& buf, size_t off, Value& out);

std::unique_ptr<Variable> makeVariable(Container* c, const std::string& name, VType t, const script::CnvElement* e);

// CConfig on the ini bloomoo.ini names under [MAIN] INI (Nemo.ini, Bloomoo.ini when unset),
// GetPrivateProfileString / WritePrivateProfileString: TOINI variables and ARRAY SAVEINI/LOADINI
std::string iniGet(const std::string& section, const std::string& key);
void iniPut(const std::string& section, const std::string& key, const std::string& value);
// CConfig::GetInt 0x10019900: GetPrivateProfileIntA(section, key, 0, file)
int iniGetInt(const std::string& section, const std::string& key);
// the ini file the store reads and writes (logical vfs path)
std::string iniFile();
// [MAIN] INI of Bloomoo.ini, "Bloomoo.ini" when empty: the name in the start-up folder
std::string iniName();
// a [MAIN] key of Bloomoo.ini as nemo.exe reads TITLE / ICON / INI / SUBDIR, "" when unset
std::string bloomooIniMain(const std::string& key);
// Rex5.exe: the folder of [MAIN] PRODUCT (<AppData>\AidemMedia\<PRODUCT>\, in the port's save
// folder as appdata/aidemmedia/<product>), "" without one or on nemo.exe
std::string productFolder();

}
