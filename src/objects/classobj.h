#pragma once
// CLASS (CMC_Class): a definition file under $COMMON\CLASSES; NEW makes instances, which are
// containers of their own whose behaviours act as methods
#include "objects/container.h"

namespace bloomoo::objects {

class ClassObj : public Container {
public:
    ClassObj(Container* c, const script::CnvElement* e);
    // an instance (CMC_Class::newInstance 0x10006dde)
    ClassObj(Container* owner, std::string name, const ClassObj& cls);
    // ~CMC_Class N 0x1004de50 / W 0x1004e2d0: DEF / BASE freed, then ~CMC_ObjectsContainer
    // 0x10022f80 (the table and vectors freed; the contents neither done nor deleted)
    ~ClassObj() override;
    // CMC_Class::done N 0x1004dfd0 / W 0x1004e450: runClass(this, +0x3c, null, "DESTRUCTOR"),
    // CMC_ObjectsContainer::unload on itself (vt 0xb0), then CMC_Object::done
    void done() override;

    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    std::string fileDir() const override { return parent_ ? parent_->fileDir() : dir; }
    // CMC_Object::getScene 0x10001fd7, CMC_Class's vtable 0x38 (0x101971bc): +0x3c, for a definition
    // the container it was made in (ctor 0x1004db40), for an instance the definition's +0x3c
    // (newInstance 0x1004dea0 passes it)
    Container* sceneRef() override { return scene3c_; }

    std::string defFile;   // DEF
    std::string base;      // BASE, comma separated classes imported first
    bool isInstance = false;

    // CMC_Class_Runner::runClass 0x10007a9f: the behaviour named like the method, then __RETURN__
    Value runMethod(const std::string& method, const script::Args& args, bool& found);

private:
    template <class T>
    friend struct engine::state::StateIo;
    // CMC_Class::import 0x1000262b / import_base 0x10002266
    void import(const std::string& file);
    std::vector<Object*> created_;
    Container* scene3c_ = nullptr;
};

}
