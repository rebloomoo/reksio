#pragma once
// what the scripts hold now, read for the web's fetching ahead (platform/vfs_ahead.cpp): the values the
// goto targets the build could not name depend on (formats/reach.h's watch lines). reads only: no
// method runs, no signal, nothing a script can see; the same lookup a script's name takes
#include <string>
#include <vector>

namespace bloomoo::engine {

class Runtime;

// each watch: "var NAME" (its value), "store OBJ KEY" (in OBJ, or the class instance OBJ's databases: the
// other fields of each row with a field equal to KEY), "array OBJ" (every item), "field OBJ FIELD" (a
// structure's field). names are looked up from the current scene out (scene, episode, application).
// the values as text, in that order; what is not there gives nothing
std::vector<std::string> peekValues(Runtime& rt, const std::vector<std::string>& watches);

}
