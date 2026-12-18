/*
** C++ wrapper around the Lua C API.
** See Copyright Notice in state.hpp
*/

#ifndef LUA_WRAPPER_HPP
#define LUA_WRAPPER_HPP

extern "C" {
#include "lua.h"
}

class LuaState {
public:
  LuaState();
  ~LuaState();
};

#endif
