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

#pragma once

#include "script.h"
#include "tic.h"

// The files of a cart, as the cart screen and the code editor see them: the
// cart is a memory card and its code chunk holds every file, each after a
// "<comment> @@@ file: name.ext" line (script.h). All of them share the size
// of the code chunk: 64 KB, 512 KB in PRO.

enum
{
    CARTFILES_MAX = 64,
    CARTFILES_NAME = 48,
};

typedef struct
{
    char name[CARTFILES_NAME]; // with its extension; "main" plus the main
                               // language's for the first one
    const tic_script* script;  // NULL for a data file
    s32 line;                  // its "@@@ file:" line's offset, -1 for main
    s32 start;                 // its text: [start, end) of the code
    s32 end;
    s32 firstLine; // the cart's line its text starts on, from 0
} CartFile;

// The files of the code, main first. Returns how many.
s32 cartfiles_list(const char* code, const tic_script* main, CartFile* files, s32 max);

// A name a file can take: letters, digits, "_", "-" and one ".ext", no
// spaces, and none of the cart's other files has it (except the one at
// `self`, -1 for none).
bool cartfiles_name_ok(const char* code, const tic_script* main, const char* name, s32 self);

// The operations: each keeps the code within `limit` bytes and returns false,
// changing nothing, when it would not fit or the index or name is not right.
bool cartfiles_add(char* code, size_t limit, const tic_script* main, const char* name, const char* text);
bool cartfiles_rename(char* code, size_t limit, const tic_script* main, s32 index, const char* name);
bool cartfiles_remove(char* code, const tic_script* main, s32 index);
bool cartfiles_duplicate(char* code, size_t limit, const tic_script* main, s32 index, const char* name);
bool cartfiles_replace(char* code, size_t limit, const tic_script* main, s32 index, const char* text);
