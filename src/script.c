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

#include "script.h"
#include "tools.h"
#include "runtime_versions.h"

#include <stdio.h>
#include <ctype.h>
#include <string.h>

#if defined(TIC_RUNTIME_STATIC)

#if defined(TIC_BUILD_WITH_LUA)
extern tic_script EXPORT_SCRIPT(Lua);
#endif

#if defined(TIC_BUILD_WITH_LUA55)
extern tic_script EXPORT_SCRIPT(Lua55);
#endif

#if defined(TIC_BUILD_WITH_RUBY)
extern tic_script EXPORT_SCRIPT(Ruby);
#endif

#if defined(TIC_BUILD_WITH_JS)
extern tic_script EXPORT_SCRIPT(Js);
#endif

#if defined(TIC_BUILD_WITH_TS)
extern tic_script EXPORT_SCRIPT(Ts);
#endif

#if defined(TIC_BUILD_WITH_MOON)
extern tic_script EXPORT_SCRIPT(Moon);
#endif

#if defined(TIC_BUILD_WITH_YUE)
extern tic_script EXPORT_SCRIPT(Yue);
#endif

#if defined(TIC_BUILD_WITH_FENNEL)
extern tic_script EXPORT_SCRIPT(Fennel);
#endif

#if defined(TIC_BUILD_WITH_SQUIRREL)
extern tic_script EXPORT_SCRIPT(Squirrel);
#endif

#if defined(TIC_BUILD_WITH_SCHEME)
extern tic_script EXPORT_SCRIPT(Scheme);
#endif

#if defined(TIC_BUILD_WITH_WREN)
extern tic_script EXPORT_SCRIPT(Wren);
#endif

#if defined(TIC_BUILD_WITH_WASM)
extern tic_script EXPORT_SCRIPT(Wasm);
#endif

#if defined(TIC_BUILD_WITH_C)
extern tic_script EXPORT_SCRIPT(C);
#endif

#if defined(TIC_BUILD_WITH_JANET)
extern tic_script EXPORT_SCRIPT(Janet);
#endif

#if defined(TIC_BUILD_WITH_PYTHON)
extern tic_script EXPORT_SCRIPT(Python);
#endif

#if defined(TIC_BUILD_WITH_MINISCRIPT)
extern tic_script EXPORT_SCRIPT(MiniScript);
#endif

#if defined(TIC_BUILD_WITH_FORTH)
extern tic_script EXPORT_SCRIPT(Forth);
#endif

#if defined(TIC_BUILD_WITH_GRAVITY)
extern tic_script EXPORT_SCRIPT(Gravity);
#endif

#endif

static const tic_script* Scripts[MAX_SUPPORTED_LANGS + 1] =
    {
#if defined(TIC_RUNTIME_STATIC)
#if defined(TIC_BUILD_WITH_C)
        &EXPORT_SCRIPT(C),
#endif

#if defined(TIC_BUILD_WITH_FENNEL)
        &EXPORT_SCRIPT(Fennel),
#endif

#if defined(TIC_BUILD_WITH_FORTH)
        &EXPORT_SCRIPT(Forth),
#endif

#if defined(TIC_BUILD_WITH_GRAVITY)
        &EXPORT_SCRIPT(Gravity),
#endif

#if defined(TIC_BUILD_WITH_JANET)
        &EXPORT_SCRIPT(Janet),
#endif

#if defined(TIC_BUILD_WITH_JS)
        &EXPORT_SCRIPT(Js),
#endif

#if defined(TIC_BUILD_WITH_LUA)
        &EXPORT_SCRIPT(Lua),
#endif

#if defined(TIC_BUILD_WITH_LUA55)
        &EXPORT_SCRIPT(Lua55),
#endif

#if defined(TIC_BUILD_WITH_MINISCRIPT)
        &EXPORT_SCRIPT(MiniScript),
#endif

#if defined(TIC_BUILD_WITH_MOON)
        &EXPORT_SCRIPT(Moon),
#endif

#if defined(TIC_BUILD_WITH_PYTHON)
        &EXPORT_SCRIPT(Python),
#endif

#if defined(TIC_BUILD_WITH_RUBY)
        &EXPORT_SCRIPT(Ruby),
#endif

#if defined(TIC_BUILD_WITH_SCHEME)
        &EXPORT_SCRIPT(Scheme),
#endif

#if defined(TIC_BUILD_WITH_SQUIRREL)
        &EXPORT_SCRIPT(Squirrel),
#endif

#if defined(TIC_BUILD_WITH_TS)
        &EXPORT_SCRIPT(Ts),
#endif

#if defined(TIC_BUILD_WITH_WASM)
        &EXPORT_SCRIPT(Wasm),
#endif

#if defined(TIC_BUILD_WITH_WREN)
        &EXPORT_SCRIPT(Wren),
#endif

#if defined(TIC_BUILD_WITH_YUE)
        &EXPORT_SCRIPT(Yue),
#endif

#endif

        NULL,
};

static struct LangRuntimeVersion LangRuntimeVersions[MAX_SUPPORTED_LANGS + 1] =
    {
#if defined(TIC_RUNTIME_STATIC)

#if defined(TIC_BUILD_WITH_LUA)
        {"lua", TIC_RUNTIME_VERSION_LUA},
#endif

#if defined(TIC_BUILD_WITH_LUA55)
        {"lua55", TIC_RUNTIME_VERSION_LUA55},
#endif

#if defined(TIC_BUILD_WITH_RUBY)
        {"ruby", TIC_RUNTIME_VERSION_RUBY},
#endif

#if defined(TIC_BUILD_WITH_JS)
        {"js", TIC_RUNTIME_VERSION_JS},
#endif

#if defined(TIC_BUILD_WITH_TS)
        {"ts", TIC_RUNTIME_VERSION_TS},
#endif

#if defined(TIC_BUILD_WITH_MOON)
        {"moon", TIC_RUNTIME_VERSION_MOON},
#endif

#if defined(TIC_BUILD_WITH_YUE)
        {"yue", TIC_RUNTIME_VERSION_YUE},
#endif

#if defined(TIC_BUILD_WITH_FENNEL)
        {"fennel", TIC_RUNTIME_VERSION_FENNEL},
#endif

#if defined(TIC_BUILD_WITH_SCHEME)
        {"scheme", TIC_RUNTIME_VERSION_SCHEME},
#endif

#if defined(TIC_BUILD_WITH_SQUIRREL)
        {"squirrel", TIC_RUNTIME_VERSION_SQUIRREL},
#endif

#if defined(TIC_BUILD_WITH_WREN)
        {"wren", TIC_RUNTIME_VERSION_WREN},
#endif

#if defined(TIC_BUILD_WITH_WASM)
        {"wasm", TIC_RUNTIME_VERSION_WASM},
#endif

#if defined(TIC_BUILD_WITH_C)
        {"c", TIC_RUNTIME_VERSION_WASM},
#endif

#if defined(TIC_BUILD_WITH_JANET)
        {"janet", TIC_RUNTIME_VERSION_JANET},
#endif

#if defined(TIC_BUILD_WITH_PYTHON)
        {"python", TIC_RUNTIME_VERSION_PYTHON},
#endif

#if defined(TIC_BUILD_WITH_MINISCRIPT)
        {"miniscript", TIC_RUNTIME_VERSION_MINISCRIPT},
#endif

#if defined(TIC_BUILD_WITH_FORTH)
        {"forth", TIC_RUNTIME_VERSION_FORTH},
#endif

#if defined(TIC_BUILD_WITH_GRAVITY)
        {"gravity", TIC_RUNTIME_VERSION_GRAVITY},
#endif

#endif
        {NULL, NULL},
};

static int compareScripts(const void* a, const void* b)
{
    const tic_script* script1 = *(const tic_script**)a;
    const tic_script* script2 = *(const tic_script**)b;

    return strcmp(script1->name, script2->name);
}

void tic_add_script(const tic_script* script)
{
    s32 index = 0;
    FOREACH_LANG(it)
    {
        if(it->id == script->id || strcmp(it->name, script->name) == 0)
        {
            // script already exists
            return;
        }

        index++;
    }

    if(index < MAX_SUPPORTED_LANGS)
    {
        Scripts[index] = script;
        qsort((void*)Scripts, index + 1, sizeof Scripts[0], compareScripts);
    }
}

void tic_add_script_version(const tic_script* script, const char* version)
{
    s32 index = 0;
    while(LangRuntimeVersions[index].script)
    {
        if(strcmp(LangRuntimeVersions[index].script, script->name) == 0)
        {
            // script version already exists
            return;
        }

        ++index;
    }

    if(index < MAX_SUPPORTED_LANGS)
    {
        LangRuntimeVersions[index].script = script->name;
        LangRuntimeVersions[index].version = version;
    }
}

const tic_script** tic_scripts()
{
    return Scripts;
}

struct LangRuntimeVersion* tic_runtime_versions()
{
    return LangRuntimeVersions;
}

// A cart can ask for another version of its language with a header line named
// after it, like "-- lua: 5.5": the script named "lua55" runs it when the build
// has one. The value has to read as a version, digits and dots.
const char* tic_script_file_line(const char* line, s32* size)
{
    static const char Tag[] = "@@@";
    static const char Key[] = "file:";

    while(*line == ' ' || *line == '\t')
        line++;

    // the comment mark: anything but letters, digits, blanks and the tag
    const char* mark = line;
    while(*line && *line != '@' && !isspace((u8)*line) && !isalnum((u8)*line))
        line++;

    if(line == mark)
        return NULL;

    while(*line == ' ' || *line == '\t')
        line++;

    if(strncmp(line, Tag, sizeof Tag - 1) != 0)
        return NULL;

    line += sizeof Tag - 1;

    while(*line == ' ' || *line == '\t')
        line++;

    if(strncmp(line, Key, sizeof Key - 1) != 0)
        return NULL;

    line += sizeof Key - 1;

    while(*line == ' ' || *line == '\t')
        line++;

    const char* end = line;
    while(*end && !isspace((u8)*end))
        end++;

    *size = (s32)(end - line);
    return *size ? line : NULL;
}

// The start of the first file after the main one, or the end of the code: a
// header line of another file says nothing about the main one.
static const char* mainEnd(const char* code)
{
    for(const char* line = code; *line;)
    {
        s32 size = 0;

        if(tic_script_file_line(line, &size))
            return line;

        const char* end = strchr(line, '\n');

        if(!end)
            break;

        line = end + 1;
    }

    return code + strlen(code);
}

static const tic_script* versionedTag(const tic_script* script, const char* code, bool* tagged)
{
    *tagged = false;

    char tag[64];
    snprintf(tag, sizeof tag, "%s %s:", script->singleComment ? script->singleComment : "", script->name);

    const char* limit = mainEnd(code);
    const char* start = strstr(code, tag);

    while(start && start != code && start[-1] != '\n')
        start = strstr(start + 1, tag);

    if(!start || start >= limit)
        return script;

    start += strlen(tag);

    while(*start == ' ' || *start == '\t')
        start++;

    // "5.5" and "5.5.1" both name lua55: the release number does not count.
    char name[64];
    s32 size = snprintf(name, sizeof name, "%s", script->name);
    s32 digits = 0, dots = 0;

    for(; isdigit((u8)*start) || *start == '.'; start++)
        if(*start == '.')
            dots++;
        else if(dots < 2 && size < (s32)sizeof name - 1)
        {
            name[size++] = *start;
            digits++;
        }

    name[size] = '\0';

    while(*start == ' ' || *start == '\t' || *start == '\r')
        start++;

    if(digits == 0 || (*start && *start != '\n'))
        return script;

    *tagged = true;

    FOREACH_LANG(it)
    if(strcmp(it->name, name) == 0)
        return it;

    return script;
}

static const tic_script* versioned(const tic_script* script, const char* code)
{
    bool tagged = false;
    return versionedTag(script, code, &tagged);
}

const tic_script* tic_get_script(tic_mem* memory)
{
    const char* code = memory->cart.code.data;

    FOREACH_LANG(script)
    {
        if(script->id == memory->cart.lang || strcmp(tic_tool_metatag(code, "script", script->singleComment), script->name) == 0)
            return versioned(script, code);
    }

    static const tic_script empty = {0};

    // The default is the lowest id (Lua), not the first name in the menu.
    const tic_script* fallback = NULL;

    FOREACH_LANG(script)
    if(!fallback || script->id < fallback->id)
        fallback = script;

    return fallback ? versioned(fallback, code) : &empty;
}

const tic_script* tic_script_for_file(const char* name, s32 size, const tic_script* main, const char* code)
{
    s32 dot = size;

    while(dot > 0 && name[dot - 1] != '.')
        dot--;

    const tic_script* script = main;

    if(dot > 1)
    {
        char ext[16] = {0};
        memcpy(ext, name + dot - 1, MIN(size - dot + 1, (s32)sizeof ext - 1));

        // the lowest id of the languages that claim it: "lua" before "lua55"
        const tic_script* found = NULL;

        FOREACH_LANG(it)
        if(it->fileExtension && strcmp(it->fileExtension, ext) == 0 && (!found || it->id < found->id))
            found = it;

        if(found)
        {
            bool tagged = false;
            const tic_script* version = versionedTag(found, code, &tagged);

            // without a version line of its own, a file in the main file's
            // language runs on the main file's version
            return !tagged && main->fileExtension && strcmp(main->fileExtension, ext) == 0 ? main : version;
        }
    }

    return script;
}

bool tic_script_data_file(const char* name, s32 size)
{
    // a C header is compiled with the .c files, never run on its own
    static const char* const Data[] = {".txt", ".json", ".csv", ".h"};

    for(s32 i = 0; i < COUNT_OF(Data); i++)
    {
        const s32 len = (s32)strlen(Data[i]);

        if(size > len && memcmp(name + size - len, Data[i], len) == 0)
            return true;
    }

    return false;
}
