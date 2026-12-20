#pragma once
// DATABASE (CMC_Database): rows of a STRUCT model loaded from '|' separated text,
// with a NAME_CURSOR structure that shares the current row's fields
#include "objects/structure.h"

namespace bloomoo::objects {

// getName of the variable getParameterString hands over ("" for a temporary): the structure name
// the database runner's INSERTAT (both dlls) and RiKN's ADD look up
std::string parameterStringName(const script::Value& arg);

class Database : public Object {
public:
    Database(Container* c, const script::CnvElement* e);
    // CMC_Database::init 0x10007513: finds the model, creates NAME_CURSOR
    void init() override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    // getBehavioursList 0x10003d3c
    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL"}; }

    void load(const std::string& path);   // 0x10003639
    void save(const std::string& path);   // 0x100065a5
    void next();                          // 0x1000428c, wraps
    void prev();                          // 0x10004cd2, wraps
    void select(int i);                   // 0x1000128a
    // 0x10002a22: the first row from start whose field equals v; the cursor structure is
    // mapped to it but the cursor index stays
    int find(const std::string& fieldName, const Value& v, int start);
    void remove(const std::string& fieldName, const Value& v);  // 0x10001e0b, every match
    void removeAll();                     // 0x10005506

    std::string modelName;                // +0x48
    Structure* model = nullptr;           // +0x58
    Structure* cursorStruct = nullptr;    // +0x60
    int cursor = 0;                       // +0x5c
    std::vector<std::unique_ptr<Structure>> rows;  // +0x64

private:
    void mapCursor();
    std::string resolve(const std::string& file) const;
};

}
