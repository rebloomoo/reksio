#pragma once
// what RiU's Matrix.dll (RiU-piklib71, 69632 bytes) calls in PIKLIB71.dll. Matrix imports 218 PIKLIB71 symbols, most of
// them header classes it never runs; the ones its reached code calls are below, as an interface, so the module stays
// apart from the engine (src/objects/matrix_riu.cpp is the engine's side). each method names the import or the
// virtual slot Matrix goes through.
#include <optional>
#include <string>
#include <vector>

namespace bloomoo::matrix {

struct Element;  // CMElement, the script definition
struct Scene;    // CMC_Scene
struct Window;   // CWindow

class CMC_Matrix;

// a script value a handler returns: CMC_VariableFactory::allocInteger / allocBool, then setValue
struct Variable {
    enum Kind { Integer, Bool } kind = Integer;
    int i = 0;
    bool b = false;
    static Variable ofInt(int v) { return {Integer, v, false}; }
    static Variable ofBool(bool v) { return {Bool, 0, v}; }
};
// a handler's CMC_Variable*, or NULL
using Result = std::optional<Variable>;

// the CXVector of parameters a runner method gets
struct Params {
    virtual ~Params() = default;
    // vt +0x50, the element count
    virtual int count() const = 0;
};

// CXPoint by value
struct Point {
    int x = 0;
    int y = 0;
};

struct Host {
    virtual ~Host() = default;

    // a read or write the dll makes through a bad pointer (outside a heap block it owns, a null object): an access
    // violation or a heap corruption in the dll. strictCrash under BLOOMOO_STRICT=1, else it returns and the caller
    // takes the guard the port gives that spot
    virtual void fault(const char* where) = 0;

    // CMElement::getPropertyValue(CXString), getPropertyPointValue(CXString), getPropertyIntValue(CXString)
    virtual std::string getPropertyValue(Element* e, const std::string& name) = 0;
    virtual Point getPropertyPointValue(Element* e, const std::string& name) = 0;
    virtual int getPropertyIntValue(Element* e, const std::string& name) = 0;
    // CMC_Scene::getWindow(void)
    virtual Window* getWindow(Scene* s) = 0;
    // CMC_Object::initializeBehaviours(CMC_Scene*, CMElement*), the import CMC_Matrix's ctor calls (vt +0x44's body)
    virtual void initializeBehaviours(CMC_Matrix* self, Scene* s, Element* e) = 0;
    // CMC_Object::getBehaviour(CXString) (vt +0x58): the signal's CXPair; with one, its +0x18 vt +0x60
    // CMC_Behaviour::run(object, array, true) with a CXArray(0x65, 0.75) of the strings in args
    virtual void runBehaviour(CMC_Matrix* self, const std::string& signal, const std::vector<std::string>& args) = 0;

    // LOAD's reads: CConfig::GetString(section, key) on the window's +0x30 +0x18, CStringTokenizer(line, delims) with
    // hasMoreTokens / nextToken, CXString::toNumber
    virtual std::string configGetString(Window* w, const std::string& section, const std::string& key) = 0;
    virtual std::vector<std::string> tokenize(const std::string& s, const std::string& delims) = 0;
    virtual int toNumber(const std::string& s) = 0;

    // CMC_Runner::run(int, CMC_Object*, CMC_Scene*, CXVector*), the default case of the runner's switch
    virtual Result runnerBaseRun(int id, CMC_Matrix* obj, Scene* s, Params& p) = 0;
    // the runner's getParameterInteger (vt +0x34) then CMC_Integer::getValue, getParameterString (vt +0x38) then
    // CMC_String::getValue. any coercion or bad index is PIKLIB71's
    virtual int getParameterInteger(Params& p, int i) = 0;
    virtual std::string getParameterString(Params& p, int i) = 0;
};

}  // namespace bloomoo::matrix
