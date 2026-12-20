#pragma once
// a TEXT's block of a save state (text_state.cpp), also what an EDITBOX writes for its label: a CMultilineText6
// with no script name. who: the text's name for a refusal
#include "engine/state/registry.h"

namespace bloomoo::objects {
class Text;
}

namespace bloomoo::engine::state {

void saveText(SaveCtx& c, Writer& w, const objects::Text& t, const std::string& who);
void loadText(LoadCtx& c, Reader& r, objects::Text& t, const std::string& who);

}
