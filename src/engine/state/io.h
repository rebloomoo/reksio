#pragma once
// a class's part of a save state (state/registry.h): StateIo<T> is specialized in T's own _state.cpp, and T names it
// a friend so it reaches the private fields. nothing else is needed in T's header
namespace bloomoo::engine::state {

template <class T>
struct StateIo;

}
