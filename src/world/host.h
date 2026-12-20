#pragma once
// what World.dll calls in RiWC's BlooMooDLL.dll. World imports 390 BlooMooDLL symbols, most of them header classes it
// never runs; the ones its reached code calls are below, as interfaces, so the module stays apart from the engine until
// it is wired (after the final recheck). each method names the BlooMooDLL import or virtual slot World goes through.
#include "engine/x87nan.h"
#include "sekai/num.h"

#include <cstdint>
#include <optional>
#include <string>

namespace bloomoo::riwc::world {

struct ISekai;

// a script value a handler returns: CMC_VariableFactory::allocInteger/allocDouble/allocBool, then setValue
struct Variable {
    enum Kind { Integer, Double, Bool } kind = Integer;
    int i = 0;
    double d = 0;
    bool b = false;
    static Variable ofInt(int v) { return {Integer, v, 0, false}; }
    // world and sekai compute on the host's floats: a nan reaches the script as the x87's (engine/x87nan.h). a world
    // of the x87 nan build (sekai/num.h, strict mode) has the x87's nans already
    static Variable ofDouble(double v) { return {Double, 0, sekaiX87() ? v : engine::x87Nan(v), false}; }
    static Variable ofBool(bool v) { return {Bool, 0, 0, v}; }
};
// a handler's CMC_Variable* or NULL
using Result = std::optional<Variable>;

// the CXVector of parameters a runner method gets
struct Params {
    virtual ~Params() = default;
    // the element count at +0x1c
    virtual int count() const = 0;
    // CMC_Object::getType on element i (element array +0x14), SETACTIVE 0x1000e9a0
    virtual int typeAt(int i) const = 0;
    // CMC_Double::setValue called straight on element i, GETMOVEDISTANCE 0x1000eaf0 (no type check in World)
    virtual void setDoubleAt(int i, double v) = 0;
};

// a CGraphicsObject a LINK record moves: the two virtuals MOVEOBJECTS calls (RiWC CGraphicsObject vtable 0x1011242c,
// CAnimo 0x10112a40)
struct GraphicsObject {
    virtual ~GraphicsObject() = default;
    // +0x104 Invalidate(void) 0x1002fbd0
    virtual void invalidate() = 0;
    // +0x58 setPosition(int, int) (CAnimo 0x10003ab0, CGraphicsObject 0x10030830)
    virtual void setPosition(int x, int y) = 0;
};

// the CMC_Object a LINK record signals: +0x88 CMC_Object::onSignal(CXString) 0x1008c3b0, the CXString by value
struct SignalTarget {
    virtual ~SignalTarget() = default;
    virtual void onSignal(const std::string& signal) = 0;
};

struct Element;    // CMElement, the script definition
struct Container;  // CMC_ObjectsContainer

class CMC_World;

// the rest of BlooMooDLL as World reaches it
struct Host {
    virtual ~Host() = default;

    // new(4) + ??0ISekai@@QAE@XZ (0x10001115), the instance CMC_World keeps at +0x48
    virtual ISekai* newSekai() = 0;

    // CMC_Object::CMC_Object(container, element, 0x2713) and ~CMC_Object, the 0x48-byte base
    virtual void objectCtor(CMC_World* self, Container* container, Element* element, int type) = 0;
    virtual void objectDtor(CMC_World* self) = 0;
    // CMC_Object::initializeBehaviours(container, element)
    virtual void initializeBehaviours(CMC_World* self, Container* container, Element* element) = 0;
    // CMElement::getPropertyValue(name)
    virtual std::string getPropertyValue(Element* element, const std::string& name) = 0;
    // USER32 MessageBoxA(0, text, caption, 0)
    virtual void messageBox(const std::string& text, const std::string& caption) = 0;

    // CMC_ObjectsContainer::getGraphicsObject(CXString) and getObject(char*)
    virtual GraphicsObject* getGraphicsObject(Container* container, const std::string& name) = 0;
    virtual SignalTarget* getObject(Container* container, const std::string& name) = 0;

    // the runner's base: CMC_Runner::CMC_Runner, CMC_Runner::prepareMthHashSet, ~CMC_Runner (through the World copy of
    // ~CMC_Scene_Runner 0x100045e0), and CMC_Runner::run(int, ...) 0x10099130 for the default case
    virtual void runnerCtor() = 0;
    virtual void runnerPrepareBase() = 0;
    virtual void runnerDtor() = 0;
    virtual Result runnerBaseRun(int id, CMC_World* obj, Container* container, Params& params) = 0;

    // the runner's getParameter* virtuals and the value read after each: +0x3c getParameterInteger then
    // CMC_Integer::getValue, +0x38 getParameterDouble then CMC_Double::getValue, +0x34 getParameterBool then
    // CMC_Bool::getValue, +0x40 getParameterString then CMC_String::getValue. any coercion or bad index is BlooMoo's
    virtual int getParameterInteger(Params& params, int i) = 0;
    virtual double getParameterDouble(Params& params, int i) = 0;
    virtual bool getParameterBool(Params& params, int i) = 0;
    virtual std::string getParameterString(Params& params, int i) = 0;
};

}  // namespace bloomoo::riwc::world
