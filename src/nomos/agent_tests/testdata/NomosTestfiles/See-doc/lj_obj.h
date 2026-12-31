/*
** LuaJIT VM tags, values and objects.
** See Copyright Notice in luajit.h
*/

#ifndef _LJ_OBJ_H
#define _LJ_OBJ_H

#include "lua.h"
#include "lj_def.h"

typedef struct GCRef {
  unsigned int gcptr32;
} GCRef;

#endif
