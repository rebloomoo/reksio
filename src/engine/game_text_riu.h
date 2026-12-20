#pragma once
// riu's text group: its GameProfile values
#include <string>
#include <vector>

namespace bloomoo::objects {
class Object;
class Text;
}
namespace bloomoo::script {
struct Value;
class Args;
struct Ctx;
}

namespace bloomoo::engine {

struct GameProfile;

// game_text_riu.cpp: the text group's fields of the riu row
void applyRiuText(GameProfile& g);
// the TEXT, FONT, EDITBOX and DIALOG runner names riu's prepareMthHashSet / run(CXString) do not have (for the
// riu row's runnerLacks, which riucore combines)
bool runnerLacksRiuText(int type, const std::string& m);
// objects/misc_riu_risp.cpp
bool textCallRiu(objects::Text& t, script::Ctx& ctx, const std::string& m, script::Args& a,
                 script::Value& out);
bool fontCallRiu(objects::Object& f, script::Ctx& ctx, const std::string& m, script::Args& a,
                 script::Value& out);

}
