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

#include "core/core.h"
#include "luaapi.h"

#include <stdlib.h>
#include <string.h>
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#include <ctype.h>
#include <stdio.h>

// lua55.c compiles this file a second time, against Lua 5.5: the same editor
// support under the identity below. A cart picks it with "-- lua: 5.5".
#if defined(TIC_LUA55)
#define LUA_SCRIPT       Lua55
#define LUA_SCRIPT_ID    23
#define LUA_SCRIPT_NAME  "lua55"
#define LUA_VERSION_TAG  "5.5"
#define LUA_RUNTIME_NAME TIC_RUNTIME_VERSION_LUA55
#else
#define LUA_SCRIPT       Lua
#define LUA_SCRIPT_ID    10
#define LUA_SCRIPT_NAME  "lua"
#define LUA_VERSION_TAG  "5.3"
#define LUA_RUNTIME_NAME TIC_RUNTIME_VERSION_LUA
#endif

// The value of a "-- lua:" line, when it reads as a version: digits and dots.
static bool luaVersionTag(const char* code, const char** version)
{
    static const char Tag[] = "\n-- lua:";
    const char* start = strstr(code, Tag + 1) == code ? code : strstr(code, Tag);

    if(!start)
        return false;

    start = strchr(start, ':') + 1;

    while(*start == ' ' || *start == '\t')
        start++;

    // Major and minor only: "5.5.1" asks for 5.5, like "5.5".
    static char value[16];
    s32 size = 0, length = 0, dots = 0;

    for(; isdigit((u8)start[length]) || start[length] == '.'; length++)
    {
        if(start[length] == '.' && ++dots == 2)
            continue;

        if(dots < 2 && size < (s32)sizeof value - 1)
            value[size++] = start[length];
    }

    value[size] = '\0';

    const char* rest = start + length;

    while(*rest == ' ' || *rest == '\t' || *rest == '\r')
        rest++;

    if(size == 0 || (*rest && *rest != '\n'))
        return false;

    *version = value;
    return true;
}

static bool initLua(tic_mem* tic, const char* code)
{
    tic_core* core = (tic_core*)tic;

    // script.c sends a cart with "-- lua: 5.5" to the 5.5 runtime when the
    // build has it; a version this runtime is not is an error, not a run on
    // the wrong Lua.
    const char* version = NULL;

    if(luaVersionTag(code, &version) && strcmp(version, LUA_VERSION_TAG) != 0)
    {
        char message[64];
        snprintf(message, sizeof message, "Lua %s is not in this build", version);
        core->data->error(core->data->data, message);
        return false;
    }

    luaapi_close(tic);

    lua_State* lua = core->currentVM = luaL_newstate();
    luaapi_open(lua);

    luaapi_init(core);
    luaapi_files(core);

    {
        lua_State* vm = core->currentVM;

        lua_settop(vm, 0);

        // Named after the cart: a file of a cart with several is the cart's
        // text from its own line on, and an error in it points at the cart.
        const char* chunk = *tic->cart.code.data ? tic->cart.code.data : code;

        if(luaL_loadbuffer(vm, code, strlen(code), chunk) != LUA_OK || lua_pcall(vm, 0, LUA_MULTRET, 0) != LUA_OK)
        {
            core->data->error(core->data->data, lua_tostring(vm, -1));
            return false;
        }
    }

    return true;
}

static const char* const LuaKeywords[] =
    {
        "and", "break", "do", "else", "elseif",
        "end", "false", "for", "function", "goto", "if",
        "in", "local", "nil", "not", "or", "repeat",
        "return", "then", "true", "until", "while",
#if defined(TIC_LUA55)
        "global",
#endif
        "self"};

static inline bool isalnum_(char c)
{
    return isalnum((u8)c) || c == '_';
}

static const tic_outline_item* getLuaOutline(const char* code, s32* size)
{
    enum
    {
        Size = sizeof(tic_outline_item)
    };

    *size = 0;

    static tic_outline_item* items = NULL;

    if(items)
    {
        free(items);
        items = NULL;
    }

    const char* ptr = code;

    while(true)
    {
        static const char FuncString[] = "function ";

        ptr = strstr(ptr, FuncString);

        if(ptr)
        {
            ptr += sizeof FuncString - 1;

            const char* start = ptr;
            const char* end = start;

            while(*ptr)
            {
                char c = *ptr;

                if(isalnum_(c) || c == ':' || c == '.')
                    ;
                else if(c == '(')
                {
                    end = ptr;
                    break;
                }
                else
                    break;

                ptr++;
            }

            if(end > start)
            {
                items = realloc(items, (*size + 1) * Size);

                items[*size].pos = start;
                items[*size].size = (s32)(end - start);

                (*size)++;
            }
        }
        else
            break;
    }

    return items;
}

static void evalLua(tic_mem* tic, const char* code)
{
    tic_core* core = (tic_core*)tic;
    lua_State* lua = core->currentVM;

    if(!lua) return;

    lua_settop(lua, 0);

    if(luaL_loadstring(lua, code) != LUA_OK || lua_pcall(lua, 0, LUA_MULTRET, 0) != LUA_OK)
    {
        core->data->error(core->data->data, lua_tostring(lua, -1));
    }
}

// Whether a Lua message line carries a source position: chunk:line: <text>.
static bool luaHasPosition(const char* line, const char* end)
{
    for(const char* ptr = line; ptr < end; ptr++)
        if(*ptr == ':' && ptr + 1 < end && isdigit((u8)ptr[1]))
        {
            const char* num = ptr + 1;

            while(num < end && isdigit((u8)*num))
                num++;

            if(num + 1 < end && num[0] == ':' && num[1] == ' ')
                return true;
        }

    return false;
}

// The line's position when its chunk id is the cart's own. A cut chunk id has
// "..."; one Lua did not cut can only be a one-line source, the whole code.
static bool luaCartPosition(const char* line, const char* end, const char* code, s32 codeSize, bool codeSingle, s32* value)
{
    static const char Prefix[] = "[string \"";
    const char* chunk = strstr(line, Prefix);

    if(!chunk || chunk >= end)
        return false;

    const char* body = chunk + sizeof Prefix - 1;
    const char* close = strstr(body, "\"]:");

    if(!close || close >= end)
        return false;

    const bool truncated = close - body >= 3 && memcmp(close - 3, "...", 3) == 0;
    const s32 size = (s32)(close - body) - (truncated ? 3 : 0);

    if(size <= 0 || size > codeSize || memcmp(body, code, size) != 0)
        return false;

    if(!truncated && (!codeSingle || size != codeSize))
        return false;

    const char* num = close + 3;
    s32 lineValue = 0;

    while(num < end && isdigit((u8)*num))
        lineValue = lineValue * 10 + (*num++ - '0');

    if(num == close + 3 || num >= end || *num != ':')
        return false;

    *value = lineValue;
    return true;
}

// A Lua message names its source by the chunk id: [string "<first line>"...].
// Only the cart's own chunk starts with the cart's first line, so an eval
// snippet or a file cannot point into the cart's code.
static s32 luaErrorLine(tic_mem* memory, const char* text)
{
    const char* code = memory->cart.code.data;
    const char* codeEnd = strchr(code, '\n');
    const s32 codeSize = codeEnd ? (s32)(codeEnd - code) : (s32)strlen(code);
    const bool codeSingle = codeEnd == NULL;

    const char* firstEnd = strchr(text, '\n');
    if(!firstEnd)
        firstEnd = text + strlen(text);

    s32 value = 0;

    // A position in the message is the error's own: when it names another
    // chunk, the error is not in the cart and the traceback is not consulted.
    if(luaHasPosition(text, firstEnd))
        return luaCartPosition(text, firstEnd, code, codeSize, codeSingle, &value) ? value : 0;

    // No position in the message: the first traceback frame of the cart.
    for(const char* line = *firstEnd ? firstEnd + 1 : firstEnd; *line;)
    {
        const char* end = strchr(line, '\n');
        if(!end)
            end = line + strlen(line);

        if(luaCartPosition(line, end, code, codeSize, codeSingle, &value))
            return value;

        line = *end ? end + 1 : end;
    }

    return 0;
}

#if defined(TIC_LUA55)

static const u8 DemoRom[] =
    {
#include "../build/assets/lua55demo.tic.dat"
};

static const u8 MarkRom[] =
    {
#include "../build/assets/lua55mark.tic.dat"
};

#define LUA_MARK_NAME "lua55mark.tic"

#else

static const u8 DemoRom[] =
    {
#include "../build/assets/luademo.tic.dat"
};

static const u8 MarkRom[] =
    {
#include "../build/assets/luamark.tic.dat"
};

static const u8 DemoFire[] =
    {
#include "../build/assets/fire.tic.dat"
};

static const u8 DemoP3d[] =
    {
#include "../build/assets/p3d.tic.dat"
};

static const u8 DemoSfx[] =
    {
#include "../build/assets/sfx.tic.dat"
};

static const u8 DemoPalette[] =
    {
#include "../build/assets/palette.tic.dat"
};

static const u8 DemoPattern[] =
    {
#include "../build/assets/pattern.tic.dat"
};

static const u8 DemoFont[] =
    {
#include "../build/assets/font.tic.dat"
};

static const u8 DemoMusic[] =
    {
#include "../build/assets/music.tic.dat"
};

static const u8 DemoQuest[] =
    {
#include "../build/assets/quest.tic.dat"
};

static const u8 DemoTetris[] =
    {
#include "../build/assets/tetris.tic.dat"
};

static const u8 DemoBenchmark[] =
    {
#include "../build/assets/benchmark.tic.dat"
};

static const u8 DemoBpp[] =
    {
#include "../build/assets/bpp.tic.dat"
};

static const u8 DemoCar[] =
    {
#include "../build/assets/car.tic.dat"
};

#define LUA_MARK_NAME "luamark.tic"

#endif

TIC_EXPORT const tic_script EXPORT_SCRIPT(LUA_SCRIPT) =
    {
        .id = LUA_SCRIPT_ID,
        .name = LUA_SCRIPT_NAME,
        .fileExtension = ".lua",
        .projectComment = "--",
        {
            .init = initLua,
            .close = luaapi_close,
            .tick = luaapi_tick,
            .boot = luaapi_boot,

            .callback =
                {
                    .scanline = luaapi_scn,
                    .border = luaapi_bdr,
                    .menu = luaapi_menu,
                },
        },

        .call = luaapi_call,
        .getOutline = getLuaOutline,
        .eval = evalLua,
        .errorLine = luaErrorLine,

        .blockCommentStart = "--[[",
        .blockCommentEnd = "]]",
        .blockCommentStart2 = NULL,
        .blockCommentEnd2 = NULL,
        .singleComment = "--",
        .blockStringStart = "[[",
        .blockStringEnd = "]]",
        .stdStringStartEnd = "\'\"",
        .blockEnd = "end",

        .keywords = LuaKeywords,
        .keywordsCount = COUNT_OF(LuaKeywords),

        .demo = {DemoRom, sizeof DemoRom, NULL},
        .mark = {MarkRom, sizeof MarkRom, LUA_MARK_NAME},

#if !defined(TIC_LUA55)
        .demos = (struct tic_demo[]){
            {DemoFire, sizeof DemoFire, "fire.tic"},
            {DemoP3d, sizeof DemoP3d, "p3d.tic"},
            {DemoSfx, sizeof DemoSfx, "sfx.tic"},
            {DemoPalette, sizeof DemoPalette, "palette.tic"},
            {DemoPattern, sizeof DemoPattern, "pattern.tic"},
            {DemoFont, sizeof DemoFont, "font.tic"},
            {DemoMusic, sizeof DemoMusic, "music.tic"},
            {DemoQuest, sizeof DemoQuest, "quest.tic"},
            {DemoTetris, sizeof DemoTetris, "tetris.tic"},
            {DemoBenchmark, sizeof DemoBenchmark, "benchmark.tic"},
            {DemoBpp, sizeof DemoBpp, "bpp.tic"},
            {DemoCar, sizeof DemoCar, "car.tic"},
            {0},
        },
#endif
};

#if !defined(TIC_RUNTIME_STATIC)

#include "../../build/runtime_versions.h"
TIC_EXPORT const char* SCRIPT_RUNTIME_VERSION = LUA_RUNTIME_NAME;

#endif