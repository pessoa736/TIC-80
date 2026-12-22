// MIT License

// Copyright (c) 2020 Vadim Grigoruk @nesbox // grigoruk@gmail.com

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

// Several files in one cart. The main file runs from the start; a file in
// another language starts in a VM of its own the first time one requires it,
// and a file in the caller's language is a module of the caller's VM (the
// binding's require). The bindings keep reading core->currentVM: a call into
// another file swaps its VM in and back, so no binding knows the others exist.

#include "core.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

struct tic_vms
{
    tic_cart_file files[TIC_CART_FILES];
    s32 count;

    struct
    {
        void* vm;
        bool started;
    } state[TIC_CART_FILES];

    bool library;
    char* kept;
};

// A file's code behind as many line breaks as came before it, so an error
// names the line the code editor shows.
static char* copyFile(const char* start, const char* end, s32 lines)
{
    const size_t size = end - start;
    char* code = malloc(lines + size + 1);

    if(code)
    {
        memset(code, '\n', lines);
        memcpy(code + lines, start, size);
        code[lines + size] = '\0';
    }

    return code;
}

static void addFile(struct tic_vms* vms, const char* name, s32 size, const tic_script* main, const char* start, const char* end, s32 lines)
{
    if(vms->count == TIC_CART_FILES)
        return;

    char* code = copyFile(start, end, lines);

    if(!code)
        return;

    tic_cart_file* file = &vms->files[vms->count];
    *file = (tic_cart_file){.code = code, .lines = lines};

    if(vms->count == 0)
        snprintf(file->fileName, sizeof file->fileName, "main%s", main && main->fileExtension ? main->fileExtension : "");
    else
        snprintf(file->fileName, sizeof file->fileName, "%.*s", size, name);

    // a data file has no language: it is read, not run
    file->script = vms->count++ == 0 ? main : tic_script_data_file(name, size) ? NULL
                                                                               : tic_script_for_file(name, size, main, code);

    s32 length = size;

    for(s32 i = size - 1; i > 0; i--)
        if(name[i] == '.')
        {
            length = i;
            break;
        }

    memcpy(file->name, name, MIN(length, TIC_CART_FILE_NAME - 1));
}

static void splitFiles(struct tic_vms* vms, const char* code, const tic_script* main)
{
    const char* start = code;
    const char* name = "main";
    s32 nameSize = 4, line = 0, startLine = 0;

    for(const char* ptr = code;;)
    {
        s32 size = 0;
        const char* next = tic_script_file_line(ptr, &size);
        const char* end = strchr(ptr, '\n');

        if(next)
        {
            addFile(vms, name, nameSize, main, start, ptr, startLine);
            name = next;
            nameSize = size;
            start = end ? end + 1 : ptr + strlen(ptr);
            startLine = line + 1;
        }

        if(!end)
        {
            addFile(vms, name, nameSize, main, start, ptr + strlen(ptr), startLine);
            break;
        }

        ptr = end + 1;
        line++;
    }
}

static void swap(tic_core* core, void** vm, const tic_script** script)
{
    void* currentVM = core->currentVM;
    const tic_script* currentScript = core->currentScript;

    core->currentVM = *vm;
    core->currentScript = *script;

    *vm = currentVM;
    *script = currentScript;
}

static bool startFile(tic_core* core, s32 index)
{
    struct tic_vms* vms = core->vms;
    tic_cart_file* file = &vms->files[index];

    // a file that failed to start does not try again on the next require
    vms->state[index].started = true;

    void* vm = NULL;
    const tic_script* script = file->script;
    swap(core, &vm, &script);

    vms->library = true;
    const bool done = file->script->init(&core->memory, file->script->useBinarySection ? core->memory.cart.binary.data : file->code);
    vms->library = false;

    if(!done && core->currentVM)
    {
        file->script->close(&core->memory);
        core->currentVM = NULL;

        if(core->memory.ram == NULL)
            core->memory.ram = core->memory.base_ram;
    }

    vms->state[index].vm = core->currentVM;

    swap(core, &vm, &script);

    return done;
}

static void closeFile(tic_core* core, s32 index)
{
    struct tic_vms* vms = core->vms;

    core->currentVM = vms->state[index].vm;
    core->currentScript = vms->files[index].script;

    if(core->currentVM)
        core->currentScript->close(&core->memory);

    if(core->memory.ram == NULL)
        core->memory.ram = core->memory.base_ram;
}

void tic_core_vms_close(tic_core* core)
{
    struct tic_vms* vms = core->vms;

    if(!vms)
    {
        if(core->currentVM)
            core->currentScript->close(&core->memory);

        core->currentVM = NULL;
        return;
    }

    // the libraries first, the main file last
    for(s32 i = vms->count - 1; i >= 0; i--)
        if(vms->state[i].started)
            closeFile(core, i);

    for(s32 i = 0; i < vms->count; i++)
        free(vms->files[i].code);

    free(vms->kept);
    free(vms);

    core->vms = NULL;
    core->currentVM = NULL;
}

bool tic_core_vms_init(tic_core* core, const char* code, const tic_script* script)
{
    tic_core_vms_close(core);

    struct tic_vms* vms = core->vms = calloc(1, sizeof(struct tic_vms));

    if(!vms)
        return false;

    splitFiles(vms, code, script);

    if(vms->count == 0)
        return false;

    // The main file counts as started before its code runs: it can require
    // the others from its first line.
    vms->state[0].started = true;
    core->currentScript = script;

    const bool done = script->init(&core->memory, script->useBinarySection ? core->memory.cart.binary.data : vms->files[0].code);
    vms->state[0].vm = core->currentVM;

    return done;
}

const tic_cart_file* tic_core_find_file(tic_mem* memory, const char* name)
{
    struct tic_vms* vms = ((tic_core*)memory)->vms;

    for(s32 i = 1; vms && i < vms->count; i++)
        if(strcmp(vms->files[i].name, name) == 0)
            return &vms->files[i];

    return NULL;
}

const char* tic_core_read_file(tic_mem* memory, const char* fileName, s32* size)
{
    struct tic_vms* vms = ((tic_core*)memory)->vms;

    for(s32 i = 0; vms && i < vms->count; i++)
        if(strcmp(vms->files[i].fileName, fileName) == 0)
        {
            const char* text = vms->files[i].code + vms->files[i].lines;

            if(size)
                *size = (s32)strlen(text);

            return text;
        }

    return NULL;
}

const tic_cart_file* tic_core_require(tic_mem* memory, const char* name)
{
    tic_core* core = (tic_core*)memory;
    const tic_cart_file* file = tic_core_find_file(memory, name);

    if(!file)
        return NULL;

    const s32 index = (s32)(file - core->vms->files);

    if(!file->script)
        return NULL;

    if(core->vms->state[index].started)
        return core->vms->state[index].vm ? file : NULL;

    return startFile(core, index) ? file : NULL;
}

bool tic_core_call(tic_mem* memory, const tic_cart_file* file, const char* func, const tic_value* args, s32 argc, tic_value* ret)
{
    tic_core* core = (tic_core*)memory;
    struct tic_vms* vms = core->vms;

    *ret = (tic_value){.type = tic_value_nil};

    if(!vms || argc > TIC_CALL_ARGS || !file->script || !file->script->call)
        return false;

    void* vm = vms->state[file - vms->files].vm;

    if(!vm)
        return false;

    const tic_script* script = file->script;
    swap(core, &vm, &script);

    const bool done = file->script->call(memory, func, args, argc, ret);

    swap(core, &vm, &script);

    return done;
}

const char* tic_core_keep_string(tic_mem* memory, const char* string)
{
    struct tic_vms* vms = ((tic_core*)memory)->vms;

    if(!vms)
        return NULL;

    free(vms->kept);
    vms->kept = string ? strdup(string) : NULL;

    return vms->kept;
}

bool tic_core_starting_library(tic_mem* memory)
{
    const struct tic_vms* vms = ((tic_core*)memory)->vms;
    return vms && vms->library;
}

// Flattening: the files of a cart joined into one script an official TIC-80
// runs, which knows nothing of files. Possible when every file is in the main
// file's language and that language has a module system to rebuild:
// Lua 5.3 (package.preload) and JavaScript (a small require).

typedef struct
{
    char* data;
    size_t size;
    size_t used;
    bool failed;
} Text;

static void put(Text* text, const char* data, size_t size)
{
    if(text->failed)
        return;

    if(text->used + size + 1 > text->size)
    {
        const size_t grown = (text->used + size + 1) * 2;
        char* data2 = realloc(text->data, grown);

        if(!data2)
        {
            text->failed = true;
            return;
        }

        text->data = data2;
        text->size = grown;
    }

    if(!text->data)
    {
        text->failed = true;
        return;
    }

    memcpy(text->data + text->used, data, size);
    text->used += size;
    text->data[text->used] = '\0';
}

static void puts_(Text* text, const char* string)
{
    put(text, string, strlen(string));
}

// The code of a file without the line breaks that kept its cart lines.
static const char* body(const tic_cart_file* file)
{
    const char* code = file->code;

    while(*code == '\n')
        code++;

    return code;
}

// The main file's first lines that are comments (title, author, script...),
// which stay first; the rest goes after the modules.
static const char* headerEnd(const char* code, const char* comment)
{
    const char* line = code;
    const size_t size = comment ? strlen(comment) : 0;

    while(size && *line)
    {
        const char* start = line;

        while(*start == ' ' || *start == '\t')
            start++;

        if(strncmp(start, comment, size) != 0)
            break;

        const char* end = strchr(line, '\n');
        line = end ? end + 1 : line + strlen(line);
    }

    return line;
}

static void flattenLua(Text* out, const struct tic_vms* vms)
{
    for(s32 i = 1; i < vms->count; i++)
    {
        puts_(out, "package.preload[\"");
        puts_(out, vms->files[i].name);
        puts_(out, "\"] = function(...)\n");
        puts_(out, body(&vms->files[i]));
        puts_(out, "\nend\n");
    }
}

static void flattenJs(Text* out, const struct tic_vms* vms)
{
    puts_(out, "var __tic_files = {\n");

    for(s32 i = 1; i < vms->count; i++)
    {
        puts_(out, "\"");
        puts_(out, vms->files[i].name);
        puts_(out, "\": function(module, exports, require) {\n");
        puts_(out, body(&vms->files[i]));
        puts_(out, "\n},\n");
    }

    puts_(out,
          "};\n"
          "var require = (function() {\n"
          "  var cache = {};\n"
          "  return function(name) {\n"
          "    if (name in cache) return cache[name].exports;\n"
          "    var file = __tic_files[name];\n"
          "    if (!file) throw new Error(\"the cart has no file '\" + name + \"'\");\n"
          "    var module = cache[name] = {exports: {}};\n"
          "    file(module, module.exports, require);\n"
          "    return module.exports;\n"
          "  };\n"
          "})();\n");
}

char* tic_core_flatten(const char* code, const tic_script* main, const char** reason)
{
    *reason = NULL;

    struct tic_vms* vms = calloc(1, sizeof(struct tic_vms));

    if(!vms)
    {
        *reason = "out of memory";
        return NULL;
    }

    splitFiles(vms, code, main);

    char* result = NULL;

    // C runs as the WASM module the cart carries: an official player runs it
    // as a wasm cart, with the header of the C file
    if(vms->count && strcmp(main->name, "c") == 0)
    {
        for(s32 i = 1; i < vms->count && !*reason; i++)
        {
            const char* name = vms->files[i].fileName;
            const size_t size = strlen(name);
            const bool header = size > 2 && strcmp(name + size - 2, ".h") == 0;

            if(!header && vms->files[i].script != main)
                *reason = vms->files[i].script ? "its files are in more than one language" : "it has data files, which only this fork reads";
        }

        if(!*reason)
        {
            const char* mainCode = vms->files[0].code;
            const char* header = headerEnd(mainCode, main->singleComment);
            Text out = {0};
            bool script = false;

            for(const char* line = mainCode; line < header;)
            {
                const char* end = strchr(line, '\n');
                const char* next = end && end < header ? end + 1 : header;
                // every header line starts with the comment, after spaces
                const char* rest = strstr(line, main->singleComment) + strlen(main->singleComment);
                const char* text = rest;

                while(*text == ' ' || *text == '\t')
                    text++;

                if(strncmp(text, "script:", 7) == 0)
                {
                    puts_(&out, "-- script: wasm\n");
                    script = true;
                }
                else
                {
                    puts_(&out, "--");
                    put(&out, rest, (size_t)(next - rest));
                }

                line = next;
            }

            if(!script)
                puts_(&out, "-- script: wasm\n");

            if(out.failed)
            {
                free(out.data);
                *reason = "out of memory";
            }
            else
                result = out.data;
        }
    }
    else if(vms->count > 1)
    {
        for(s32 i = 1; i < vms->count && !*reason; i++)
            if(!vms->files[i].script)
                *reason = "it has data files, which only this fork reads";
            else if(vms->files[i].script != main)
                *reason = "its files are in more than one language";

        const bool lua = strcmp(main->name, "lua") == 0;
        const bool js = strcmp(main->name, "js") == 0;

        if(!*reason && !lua && !js)
            *reason = "only Lua 5.3 and JavaScript files can be joined into one";

        if(!*reason)
        {
            const char* mainCode = vms->files[0].code;
            const char* header = headerEnd(mainCode, main->singleComment);
            Text out = {0};

            put(&out, mainCode, header - mainCode);

            if(lua)
                flattenLua(&out, vms);
            else
                flattenJs(&out, vms);

            puts_(&out, header);

            if(out.failed)
            {
                free(out.data);
                *reason = "out of memory";
            }
            else
                result = out.data;
        }
    }

    for(s32 i = 0; i < vms->count; i++)
        free(vms->files[i].code);

    free(vms);

    return result;
}
