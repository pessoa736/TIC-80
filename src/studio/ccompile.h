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

#include <stddef.h>

// C in a cart: the source stays in the code chunk, the clang of the PC
// compiles it to WebAssembly, and the module goes into the binary chunk,
// where the WASM runtime runs it. A module carries the hash of the source it
// came from, so a run compiles only when the source changed, and a cart that
// came with its module runs without any compiler.

enum
{
    CCOMPILE_FILES = 64,
    CCOMPILE_NAME = 48,
};

typedef struct
{
    char name[CCOMPILE_NAME]; // main.c for the main file
    const char* text;         // inside the cart's code
    s32 size;
    s32 firstLine; // the cart's line it starts on, from 0
    bool header;   // a .h file: included, not compiled
} CSource;

// The C files of a cart's code: the main file when the cart is in C, every
// .c and every .h file. Returns how many.
s32 ccompile_sources(const char* code, const tic_script* main, CSource* sources, s32 max);

// What a source may not do, as it would reach the PC: include anything but
// tic80.h, the cart's own .h files and the compiler's freestanding headers,
// or ask the PC whether a file is there. NULL when all is right, else a
// message naming the cart's line, in error.
const char* ccompile_check(const CSource* sources, s32 count, char* error, size_t size);

// The sources' hash, with the compiler's options: a module made from them
// carries it.
u64 ccompile_hash(const CSource* sources, s32 count);

// The hash a module carries, 0 for none.
u64 ccompile_module_hash(const u8* module, s32 size);

// The module with the hash, at its end: the new size, 0 when it would not fit
// in capacity.
s32 ccompile_add_hash(u8* module, s32 size, s32 capacity, u64 hash);

// The cart has C, and its module was not made from the source it has now.
bool ccompile_needed(const tic_cartridge* cart, const tic_script* main);

// The same, without waiting: begin starts clang (NULL when it can't, and
// output says why), poll is true once it ended, and end puts the module in
// the cart, or says why not in output, freeing the job. A cart whose C
// changed meanwhile gets nothing. cancel stops it.
typedef struct CCompileJob CCompileJob;

CCompileJob* ccompile_begin(const tic_cartridge* cart, const tic_script* main, char* output, size_t size);
bool ccompile_poll(CCompileJob* job);
bool ccompile_end(CCompileJob* job, tic_cartridge* cart, const tic_script* main, char* output, size_t size);
void ccompile_cancel(CCompileJob* job);

// Compiles the cart's C into its binary chunk. False when it could not:
// output then says why, with the compiler's messages, their lines the cart's
// ("cart:12:5: error: ..."). Only where the studio runs on a PC.
bool ccompile_run(tic_cartridge* cart, const tic_script* main, char* output, size_t size);

// The PC has a clang this can call.
bool ccompile_available(void);
