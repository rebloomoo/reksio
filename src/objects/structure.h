#pragma once
// STRUCT (CMC_Structure): typed fields addressed as OBJ|FIELD, rows of a DATABASE
#include "objects/container.h"
#include "objects/variable.h"

namespace bloomoo::objects {

// where CXString::operator+=(CXString&) copies the other's text when it fits: RiKN 0x100fc8e0 at
// buffer + stored length, RiKWA 0x100fd130 at the first NUL (strcat). -(at + 1) when the strlen
// read a heap byte first
int cxAppendAtRikn(const CxBuf& acc);
int cxAppendAtRikwa(const CxBuf& acc);
// operator+=(char*) N 0x100fc9d0 / W 0x100fd250 (the same code)
void cxAppendCStr(CxBuf& a, const std::string& p);
// CXString(char*) 0x1000efd0 with the stored length and the capacity given: the text and its NUL in
// a block of the capacity
CxBuf cxOfText(const std::string& text, int len, int cap);
// CXString(char*) of a plain text: length and capacity as CXString(char*) gives them
CxBuf cxOfText(const std::string& text);
// operator+=(CXString&) N 0x100fc8e0 / W 0x100fd130 (cxAppendAt per game)
void cxAppend(CxBuf& a, const CxBuf& o);
// operator+=(char) N 0x100fcad0 / W 0x100fd350 (the same)
void cxAppendChar(CxBuf& a, char c);
// the text up to the block's NUL, as strcpy reads it; a heap byte read sets foreign
std::string cxText(CxBuf& a);
// the stored length's bytes from the buffer, as Write(buffer, +4) takes them; a heap byte is 0
// and sets foreign
std::string cxBytes(CxBuf& a);

class Structure : public Object {
public:
    // FIELDS=NAME<TYPE>,... (CMC_Structure::CMC_Structure 0x10004ee4 / declare 0x10003558)
    Structure(Container* c, std::string name, const std::string& fieldsSpec = "");

    // getBehavioursList 0x100054d9
    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL"}; }

    struct Field {
        std::string name;
        std::shared_ptr<Variable> var;
    };
    std::vector<Field> fields;
    bool mapped = false;  // +0x54, the fields belong to another structure (map)
    // CMC_Variable(c, e, 0xbba) under CMC_Structure(container, element) N 0x10091350: +0x4c TOINI,
    // +0x4d TOINI or NETNOTIFY (the name ctor 0x100905c0: both 0). only serialize reads them
    bool toIni = false, netNotify = false;
    // vt 0x98 is CMC_Variable::serialize N 0x1009a7a0 / W 0x1009aec0 (CMC_Structure's vtable N
    // 0x1019683c shares it with CMC_Variable and CMC_Expression): CMC_Object::serialize 0x100016bd,
    // then << / >> the bytes +0x4c, +0x4d. no field is written. unreachable in RiKN/RiKwA: only
    // CMC_Scene::serialize calls it, only STOREBINARY reaches that (no ^STOREBINARY( in either game)
    void archive(XArchive& ar) override;
    // the rows the fields belong to were deleted (REMOVEALL), the next map clears it
    bool dangling = false;
    // strict stops when the fields are freed memory in the dll
    void touchFields(const char* fn) const;

    // name lookup for OBJ|FIELD in expressions: getField, as the entry does
    Variable* field(const std::string& fieldName) const;
    // CMC_Structure::getField(CXString) 0x10006785: the field variables are named
    // STRUCT_FIELD (ctor 0x10004ee4); the text after the last '_' is compared case
    // sensitively (operator== 0x10005ffb), null when none matches
    Variable* getField(const std::string& fieldName) const;
    // CMC_Structure::clone 0x10001118: same fields at their declare defaults (the values
    // are not copied: the source field is set from itself)
    std::unique_ptr<Structure> cloneStruct(Container* c, const std::string& name) const;
    // CMC_Structure::map 0x10003a94: share the other's field variables (database cursors)
    void map(const Structure& other);
    // CMC_Structure::set 0x10003c97: field by field from another structure
    void setFrom(const Structure& other);
    // fromString 0x10005cdb: '|' / '\n' separated, empty pieces skipped, fields in order
    void fromString(const std::string& line);
    // clear N 0x10090b40 / W 0x10090fd0: each field's vt 0xa4 clear
    void clearFields();
    // equals N 0x10090b80 / W 0x10091010: another type is false; else each own field vt 0xb4
    // equals the other's field i (the other's count not checked)
    bool equals(const Object& other) const;
    // setDefault N 0x10090c10 / W 0x100910a0: each field's vt 0xcc with the same variable
    void setDefaultFields(const Value& v);
    // resetINI N 0x10090c60 / W 0x100910f0: each field's vt 0xd0
    void resetIniFields();
    // store N 0x10090cd0 / W 0x10091160: each field's vt 0xe0 store (type id and value)
    void store(std::string& d) const;
    // restore N 0x10090d20 / W 0x100911b0: each field's vt 0xe4 restore, the value only, so what
    // store wrote reads back one type id off
    void restore(const std::string& d, size_t& off);

    // toString 0x10002518: values joined with '|'
    std::string toString() const;
    // toString N 0x10091020 / W 0x100914b0 as the block the dll builds: CXString("") += each
    // field's vt 0x1c copy (operator+=(CXString&)), += '|' between (operator+=(char))
    CxBuf toBuffer() const;

    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    std::unique_ptr<Object> cloneObject() override { return cloneStruct(container_, name_); }

private:
    void declare(const std::string& fieldName, const std::string& type);
};

}
