#pragma once
// a structure's field variables in a save state (structure_state.cpp). they are in no container, so a place names
// them: "<structure path>|<field>" for a STRUCTURE of the tree, "<database path>|<row>|<field>" for a row. a
// variable several structures hold (a cursor mapped onto a row) has one place: the row's, else that of the
// structure it is declared in, else the first structure of the tree that holds it
#include "objects/structure.h"
#include "objects/variable_state.h"

namespace bloomoo::engine::state {

// "" for what is no field of a structure of the tree (only the address is looked at)
std::string fieldRef(Ctx& c, const objects::Object* v);
// null for a place the loaded game does not have
std::shared_ptr<objects::Variable> fieldAt(Ctx& c, const std::string& ref);

// a field with its variable: the type, CMC_Object's part as a text, the variable's block
void saveField(SaveCtx& c, Writer& w, const objects::Variable& v);
// into have when it is of the saved type, else into a new variable of cont named name, as declare makes it
std::shared_ptr<objects::Variable> loadField(LoadCtx& c, Reader& r, objects::Container* cont, const std::string& name,
                                             std::shared_ptr<objects::Variable> have);

}
