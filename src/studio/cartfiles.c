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

#include "cartfiles.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

s32 cartfiles_list(const char* code, const tic_script* main, CartFile* files, s32 max)
{
    if(max <= 0)
        return 0;

    s32 count = 1;
    files[0] = (CartFile){.script = main, .line = -1, .start = 0, .firstLine = 0};
    snprintf(files[0].name, CARTFILES_NAME, "main%s", main && main->fileExtension ? main->fileExtension : "");

    s32 lineNumber = 0;

    for(const char* line = code; *line;)
    {
        const char* next = strchr(line, '\n');
        next = next ? next + 1 : line + strlen(line);

        s32 size = 0;
        const char* name = tic_script_file_line(line, &size);

        if(name && count < max)
        {
            files[count - 1].end = (s32)(line - code);

            CartFile* file = &files[count++];
            *file = (CartFile){.line = (s32)(line - code), .start = (s32)(next - code), .firstLine = lineNumber + 1};
            snprintf(file->name, CARTFILES_NAME, "%.*s", size, name);
            file->script = tic_script_data_file(name, size) ? NULL : tic_script_for_file(name, size, main, next);
        }

        line = next;
        lineNumber++;
    }

    files[count - 1].end = (s32)strlen(code);
    return count;
}

bool cartfiles_name_ok(const char* code, const tic_script* main, const char* name, s32 self)
{
    const size_t size = strlen(name);

    if(size == 0 || size >= CARTFILES_NAME || name[0] == '.' || strncmp(name, "main.", 5) == 0)
        return false;

    s32 dots = 0;

    for(const char* c = name; *c; c++)
        if(*c == '.')
            dots++;
        else if(!isalnum((u8)*c) && *c != '_' && *c != '-')
            return false;

    if(dots > 1 || name[size - 1] == '.')
        return false;

    CartFile files[CARTFILES_MAX];
    const s32 count = cartfiles_list(code, main, files, CARTFILES_MAX);

    for(s32 i = 1; i < count; i++)
        if(i != self && strcmp(files[i].name, name) == 0)
            return false;

    return true;
}

// [from, to) of the code becomes text, if the code stays within limit.
static bool splice(char* code, size_t limit, s32 from, s32 to, const char* text, size_t size)
{
    const size_t length = strlen(code);

    if(length - (size_t)(to - from) + size > limit)
        return false;

    memmove(code + from + size, code + to, length - to + 1);
    memcpy(code + from, text, size);
    return true;
}

// The comment that starts a file line after the file at index: its
// language's, the main file's after a data file.
static const char* commentAfter(const CartFile* files, s32 index, const tic_script* main)
{
    const tic_script* script = files[index].script ? files[index].script : main;
    return script && script->singleComment ? script->singleComment : "--";
}

bool cartfiles_add(char* code, size_t limit, const tic_script* main, const char* name, const char* text)
{
    if(!cartfiles_name_ok(code, main, name, -1))
        return false;

    CartFile files[CARTFILES_MAX];
    const s32 count = cartfiles_list(code, main, files, CARTFILES_MAX);

    if(count == CARTFILES_MAX)
        return false;

    const size_t length = strlen(code);
    size_t textSize = strlen(text);
    char head[CARTFILES_NAME + 32];
    const s32 headSize = snprintf(head, sizeof head, "%s%s @@@ file: %s\n", length && code[length - 1] != '\n' ? "\n" : "",
                                  commentAfter(files, count - 1, main), name);

    const bool newline = textSize && text[textSize - 1] != '\n';

    if(length + headSize + textSize + (newline ? 1 : 0) > limit)
        return false;

    memcpy(code + length, head, headSize);
    memcpy(code + length + headSize, text, textSize);

    if(newline)
        code[length + headSize + textSize++] = '\n';

    code[length + headSize + textSize] = '\0';
    return true;
}

bool cartfiles_rename(char* code, size_t limit, const tic_script* main, s32 index, const char* name)
{
    CartFile files[CARTFILES_MAX];
    const s32 count = cartfiles_list(code, main, files, CARTFILES_MAX);

    if(index <= 0 || index >= count || !cartfiles_name_ok(code, main, name, index))
        return false;

    s32 size = 0;
    const char* old = tic_script_file_line(code + files[index].line, &size);
    const s32 from = (s32)(old - code);

    return splice(code, limit, from, from + size, name, strlen(name));
}

bool cartfiles_remove(char* code, const tic_script* main, s32 index)
{
    CartFile files[CARTFILES_MAX];
    const s32 count = cartfiles_list(code, main, files, CARTFILES_MAX);

    if(index <= 0 || index >= count)
        return false;

    return splice(code, strlen(code), files[index].line, files[index].end, "", 0);
}

bool cartfiles_duplicate(char* code, size_t limit, const tic_script* main, s32 index, const char* name)
{
    CartFile files[CARTFILES_MAX];
    const s32 count = cartfiles_list(code, main, files, CARTFILES_MAX);

    if(index < 0 || index >= count)
        return false;

    const s32 size = files[index].end - files[index].start;
    char* text = malloc(size + 1);

    if(!text)
        return false;

    memcpy(text, code + files[index].start, size);
    text[size] = '\0';

    const bool done = cartfiles_add(code, limit, main, name, text);
    free(text);

    return done;
}

bool cartfiles_replace(char* code, size_t limit, const tic_script* main, s32 index, const char* text)
{
    CartFile files[CARTFILES_MAX];
    const s32 count = cartfiles_list(code, main, files, CARTFILES_MAX);

    if(index < 0 || index >= count)
        return false;

    size_t size = strlen(text);

    // a file line after it has to start a line
    if(index + 1 < count && (size == 0 || text[size - 1] != '\n'))
    {
        // room for both, checked first, so it changes all or nothing
        if(strlen(code) - (size_t)(files[index].end - files[index].start) + size + 1 > limit || !splice(code, limit, files[index].start, files[index].end, text, size))
            return false;

        return splice(code, limit, files[index].start + (s32)size, files[index].start + (s32)size, "\n", 1);
    }

    return splice(code, limit, files[index].start, files[index].end, text, size);
}
