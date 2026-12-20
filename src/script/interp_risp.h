#pragma once
// risp's script interpreter (RiSP-piklib61/PIKLib61.dll, read with rea ghidra on the p6 server). PIKLib61 is the line interpreter as riu's PIKLIB71 (interp_riu.h) one step older: a
// behaviour's lines run as text, each parsed again when it runs. what differs from riu:
// - no dummy runner and no @ lines: "@IF(..)" is looked up as an object "@IF" and finds none;
// - no BREAK: CMC_Behaviour::run 0x1002ab70 is void and runs every line;
// - one static runLine 0x1002ac90 / resolveParameter 0x1002b4d0 (no member twins, no '#' tables);
// - every runner compares the method name with CXString::equalsIgnoreCase 0x10054f80 in an if / else chain, and a
//   name no compare takes falls to CMC_Runner::run 0x10037f60 (send / addToGroup / addToArray only);
// - CMC_Scene::getObject 0x10038c90 looks the name up upper-cased.
// GameProfile::lineInterpRisp (with lineInterp)
#include "script/interp.h"

#include <string>
#include <vector>

namespace bloomoo::objects {
class Behaviour;
class Container;
class Object;
}

namespace bloomoo::script {

// CXString::equalsIgnoreCase 0x10054f80: both copies Upper'd (0x10053f50: a-z and the nine cp1250 letters), then ==
bool equalsIgnoreCaseRisp(const std::string& a, const std::string& b);

// CMC_Behaviour::run 0x1002ab70 past the condition test: the lines (fillParams 0x1002a300 when params), runLine on
// each, its answer flushed; no stop
void runLinesRisp(objects::Behaviour& b, objects::Object* self, const std::vector<std::string>& lines,
                  const std::vector<std::string>* params);
// CMC_Behaviour::runLine 0x1002ac90 (static): scene is the behaviour's +0x48
Value runLineRisp(objects::Container* scene, objects::Object* self, const std::string& line);
// CMC_Behaviour::resolveObject 0x1002af00
objects::Object* resolveObjectRisp(objects::Container* scene, objects::Object* self, const std::string& s,
                                   std::string& method);
// CMC_Behaviour::resolveParameter 0x1002b4d0
Value resolveParameterRisp(objects::Container* scene, std::string s);
// CMC_Behaviour::resolveParameters 0x1002b220: false for an empty text (no vector)
bool resolveParametersRisp(objects::Container* scene, const std::string& s, std::vector<Value>& out);
// CMC_Variable::resolve 0x10040810
Value resolveRisp(const std::string& s);
// CMC_Expression(scene, text) 0x10031170 + calculate 0x10031550: findOneOf("+-*/%"), one operator
Value expressionRisp(objects::Container* scene, const std::string& text);
// CMC_Expression::compare 0x100314d0: calculate (vt 0x6c); when the other's type is not the result's (+0x4c) the
// other converted to it (its vt 0x58), a null convert -1; then the result's compare (vt 0x54) of it, the converted
// copy flushed (false). a non variable other is called through another class's slot
int expressionCompareRisp(const Value& expr, const Value& other);
// CMC_Scene::getObject 0x10038c90: Upper(name) in the scene's table (+0x15c), then the parent's (+0x160)
objects::Object* sceneGetObjectRisp(const objects::Container* scene, const std::string& name);

// the runner an object of this type has (CMC_Object +0x44, set by each class's ctor); false: the object has none and
// runLine calls nothing
bool hasRunnerRisp(int type);
// CMC_X_Runner::run(CXString, CXVector*) by name: the runner's chain (methodnames_risp.cpp), else its tail (a group's
// members, the condition runner's nothing, CMC_Runner::run)
Value runMethodRisp(objects::Object& o, Ctx& ctx, const std::string& method, script::Args& args);
// the method names of the runner of an object of this type, in the chain's compare order; null for none
const std::vector<std::string>* runnerNamesRisp(int type);
// CMC_Runner::run 0x10037f60
Value runnerRunRisp(objects::Object& o, Ctx& ctx, const std::string& method, script::Args& args);

// what the shared code calls under GameProfile::lineInterpRisp (the _risp files build only into a build with risp)
struct RispInterp {
    void (*runLines)(objects::Behaviour& b, objects::Object* self, const std::vector<std::string>& lines,
                     const std::vector<std::string>* params);
    Value (*runLine)(objects::Container* scene, objects::Object* self, const std::string& line);
    Value (*resolveParameter)(objects::Container* scene, std::string s);
    Value (*expression)(objects::Container* scene, const std::string& text);
    Value (*resolve)(const std::string& s);
    objects::Object* (*sceneGetObject)(const objects::Container* scene, const std::string& name);
    Value (*runMethod)(objects::Object& o, Ctx& ctx, const std::string& method, script::Args& args);
    // objects/behaviour_risp.cpp: CMC_Behaviour::run 0x1002ab70 past the condition, CMC_Behaviour_Runner::run
    // 0x1002bbd0 for its two names
    bool (*behaviourRun)(objects::Behaviour& b, objects::Object* source, const std::vector<std::string>* params);
    Value (*behaviourCall)(objects::Behaviour& b, const std::string& m, script::Args& a);
    // CMC_Expression::compare 0x100314d0 (the condition's ops 3..6 with an expression on the left)
    int (*expressionCompare)(const Value& expr, const Value& other);
};
extern const RispInterp kRispInterp;

}

namespace bloomoo::objects {
bool behaviourRunRisp(Behaviour& b, Object* source, const std::vector<std::string>* params);
script::Value behaviourCallRisp(Behaviour& b, const std::string& m, script::Args& a);
}
