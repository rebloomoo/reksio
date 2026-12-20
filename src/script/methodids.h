#pragma once
// the method ids of every runner's prepareMthHashSet, for the "#c" method of CMC_Behaviour::runLine
// 0x10041eb0, which runs by id (vtable 0x44) instead of by name

namespace bloomoo::script {

// what the runner's run(int) (vtable 0x44) does with an id: a case, called by the name its
// prepareMthHashSet gives it; the one case without a name (ANIMO 14, isPaused); an id no switch
// takes, a null result; or a runner this port has no run(int) of (the dummy runner and the
// types getRunner has none for)
struct IdCall {
    enum Kind { NotRead, Call, Null, AnimoIsPaused } kind = NotRead;
    const char* name = nullptr;
};
IdCall methodById(int type, int id);
// methodids_rikwa.cpp: W's additions
const char* methodByIdRikwa(const char* runner, int id);
// CMC_Runner::resolveMethod N 0x1007e3d0 / W 0x1007e860 (vt 0x4c): the runner's hashtable get of the
// name, -1 when it has none. every prepareMthHashSet calls CMC_Runner's 0x1007db30 first, and a get
// takes the first put of a name, so CMC_Runner's ids come before the class's (GROUP's GETNAME,
// CLONE, GETCLONEINDEX). type 0 is the factory's dummy runner, CMC_Runner's set alone. a type this
// port has no table of (FILTER, STATICFILTER, the ones the factory has no runner for) gives -1
int resolveMethod(int type, const char* name);
// the runner table getRunner gives an object of this type, by the name the tables here use ("Animo"); null
// for a type with none here
const char* runnerName(int type);

}
