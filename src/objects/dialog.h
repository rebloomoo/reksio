#pragma once
// DIALOG: CMC_Dialog + its CXDialog, a set of graphics and buttons shown and hidden
// together over a background (CMC_Dialog_Runner: SHOW, HIDE, SETBACKGROUND, ADD)
#include "objects/object.h"

namespace bloomoo::gfx {
class Drawable;
}

namespace bloomoo::objects {

class Button;

class Dialog : public Object {
public:
    // CMC_Dialog ctor 0x10003526: type 0x7dd, a CXDialog 0x1000157d, handlers
    Dialog(Container* c, const script::CnvElement* e);
    // getBehavioursList 0x1000564b
    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL"}; }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    // CXDialog vtable 0x10197ae4, objects given by name (an IMAGE, ANIMO, TEXT or BUTTON)
    void setBackground(const std::string& name);  // +0x28, 0x10002a68
    void addButton(const std::string& name);      // +0x2c, 0x100031c5
    void addGraphics(const std::string& name);    // +0x30, 0x1000110e
    void show();                                  // +0x34, 0x10001b13
    void hide();                                  // +0x38, 0x100056c8

    // CXDialog+0x20 / +0x2c / +0x30, kept by object name and looked up on use
    std::string background;
    std::vector<std::string> graphics, buttons;
    // CMC_Dialog::getDialog N 0x1001e0c0 / W 0x1001e410: +0x48, the CXDialog (this object here).
    // unreachable in RiKN/RiKwA: the body's only reference is its stub, whose only one is the
    // export table
    Dialog* getDialog() { return this; }

private:
    gfx::Drawable* drawable(const std::string& name) const;
    Button* button(const std::string& name) const;
};

}
