// MIT License

// Copyright (c) 2017 Vadim Grigoruk @nesbox // grigoruk@gmail.com

// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:

// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.

// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

// Lua 5.5, next to the 5.3 every other cart runs on. A cart opts in with
// "-- lua: 5.5" in its header (script.c).
//
// The Lua core, the TIC-80 binding (luaapi.c) and the script config (lua.c)
// are compiled here as one translation unit: every Lua function is static and
// every binding function is renamed, so this library links into the same
// binary as the 5.3 one, which exports the same names, without a clash.

// The Lua sources are vendor code with their own habits; they are compiled
// here, in a file under src/, only to make their symbols static.
#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wcast-function-type"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#pragma GCC diagnostic ignored "-Wuninitialized"
#pragma GCC diagnostic ignored "-Wstringop-overflow"
#pragma GCC diagnostic ignored "-Wclobbered"
#pragma GCC diagnostic ignored "-Wrestrict"
#endif

#include "luaconf.h"

#undef LUA_API
#undef LUALIB_API
#undef LUAMOD_API
#define LUA_API    static
#define LUALIB_API static
#define LUAMOD_API static
#define lua_ident  lua55_ident

// os.tmpname is taken out of every cart's os (luaapi.c): no temporary file
// name, and no tmpnam for the linker to warn about.
#define LUA_TMPNAMBUFSIZE 2
#define lua_tmpnam(b, e) \
    {                    \
        (b)[0] = '\0';   \
        (e) = 1;         \
    }

#define MAKE_LIB
#include "onelua.c"

#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

// The names luaapi.c and parse_note.c export, taken by the 5.3 library.
#define luaapi_init        lua55api_init
#define luaapi_tick        lua55api_tick
#define luaapi_boot        lua55api_boot
#define luaapi_scn         lua55api_scn
#define luaapi_bdr         lua55api_bdr
#define luaapi_menu        lua55api_menu
#define luaapi_close       lua55api_close
#define luaapi_open        lua55api_open
#define luaapi_files       lua55api_files
#define luaapi_call        lua55api_call
#define callLuaIntCallback lua55IntCallback
#define parse_note         lua55_parse_note

// Lua's own helper macros, which the TIC-80 headers define again.
#undef MAX
#undef MIN
#undef cast
#undef UNUSED

#include "parse_note.c"
#include "luaapi.c"

#define TIC_LUA55
#include "lua.c"
