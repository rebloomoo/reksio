#pragma once
// ric's btn3 group (the text, font, edit box, dialog, file and path
// rows): its GameProfile values and the functions they point at
#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::objects {
class Text;
}
namespace bloomoo::script {
struct Value;
class Args;
struct Ctx;
}

namespace bloomoo::engine {

struct GameProfile;

// game_btn3_ric.cpp: the btn3 group's fields of the ric row
void applyRicBtn3(GameProfile& g);

// objects/misc_ric.cpp: ric's CMC_Text_Runner handlers, setRect 0x100aabf0 its own, setPosition 0x100aa350 riwc's
bool textCallRic(objects::Text& t, script::Ctx& ctx, const std::string& m, script::Args& a,
                 script::Value& out);

}
