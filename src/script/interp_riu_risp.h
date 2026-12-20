#pragma once
// riu's script interpreter (RiU-piklib71/PIKLIB71.dll, read with rea ghidra).
// PIKLIB71 keeps a behaviour's code as text lines and parses each line again when it runs: there is no
// CMC_Behaviour_Entry. a line is "OBJECT^METHOD(args)" or "@BUILTIN(args)"; an argument is a name, a literal, a
// "[left op right]" CMC_Expression or a nested call, resolved anew on every run. GameProfile::lineInterp
#include "script/interp.h"

#include <string>
#include <vector>

namespace bloomoo::objects {
class Behaviour;
class Container;
class Object;
}

namespace bloomoo::script {

// CMC_Behaviour(scene, element) 0x1003db00: the code's lines, CStringTokenizer(code, ";") 0x10095e30 (getToken
// 0x10096160: separators skipped, no paren or quote counts); spaces stay
std::vector<std::string> codeLinesRiu(const std::string& code);
// CMC_Behaviour::fillParams 0x1003d330: per parameter i, CXString::replace 0x100956e0 of "$<i+1>" (Format "$%d")
// with its text, one pass each, in parameter order
std::string fillParamsRiu(const std::string& line, const std::vector<std::string>& params);
// CXString::replace 0x100956e0: left to right, a match is replaced and skipped, the rest copied
std::string replaceRiu(const std::string& s, const std::string& from, const std::string& to);

// CMC_Behaviour::run 0x1003e4c0 past the condition test: the lines (filled when params), runLine on each, stopping
// at the first that answers -1 (BREAK), which makes it true
bool runLinesRiu(objects::Behaviour& b, objects::Object* self, const std::vector<std::string>& lines,
                 const std::vector<std::string>* params);

// CMC_Behaviour::runLine: the member 0x1003e6d0 (beh set) or the static 0x1003eaa0 (beh null: a call nested in an
// argument, a condition's or an expression's operand); scene is the behaviour's +0x30. last: the behaviour's last
// line, run by runLinesRiu (a RUN / RUNC of a behaviour there may hop, behaviour_riu_risp.cpp)
Value runLineRiu(objects::Container* scene, objects::Behaviour* beh, objects::Object* self, const std::string& line,
                 bool last = false);
// CMC_Behaviour::resolveParameter, member 0x1003fcb0 / static 0x1003fa00
Value resolveParameterRiu(objects::Container* scene, objects::Object* self, std::string s, bool isStatic);
// CMC_Behaviour::resolveParameters, member 0x1003f760 / static 0x1003f4c0: false for an empty text (no vector)
bool resolveParametersRiu(objects::Container* scene, objects::Object* self, const std::string& s, bool isStatic,
                          std::vector<Value>& out);
// CMC_Condition::valid(scene, a, b, op) 0x100477b0: @IF / @WHILE's test
bool conditionValidRiu(objects::Container* scene, const std::string& a, const std::string& b, const std::string& op);
// CMC_Expression(scene, text) 0x1004cce0 + calculate 0x1004d330: "left op right", one operator
Value expressionRiu(objects::Container* scene, const std::string& text);
// calculate 0x1004d330 on operand texts and an operator (1 ADD .. 5 MOD): the EXPRESSION object's (condition.cpp)
Value expressionOperandsRiu(objects::Container* scene, objects::Object* self, const std::string& a,
                            const std::string& b, int op);

// CMC_Variable::resolve 0x100775a0: TRUE / FALSE a BOOL, "" a STRING, "..." a STRING without the quotes, '-' or a
// digit first an INTEGER (a DOUBLE with a '.'), anything else null
Value resolveRiu(const std::string& s);
// CMC_Scene::getObject 0x100644c0: the scene's table, then its parent's (+0xb0), and so on
objects::Object* sceneGetObjectRiu(const objects::Container* scene, const std::string& name);
// CMC_RunnerFactory::getRunner 0x10062c10: the types with a runner
bool factoryRunnerRiu(int type);

}
