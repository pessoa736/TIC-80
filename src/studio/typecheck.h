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

#include "tic.h"

#include <stdbool.h>

// The type checker of the code editor: the TypeScript compiler running in a
// QuickJS of its own, on a thread of its own, over the files of the cart.
//
// The editor never waits for it. It hands over the files after a pause in
// the typing and asks later whether an answer came; the thread loads the
// compiler once, keeps the last program to check an edit against, and stops
// on the spot when the editor closes. It reads text and files and nothing of
// the studio, so it links and is tested alone.
//
// The compiler itself, typescript.js and the lib.*.d.ts beside it, is not
// part of the program: it is the file the person puts in the TIC-80 folder
// (or points TIC80_TYPESCRIPT at). Where that file comes from is
// typeckLoadCompiler in typecheck.c, and nothing else knows.

enum
{
    // The most problems one answer carries; the first ones in the files.
    TYPECK_PROBLEMS = 64,
    TYPECK_FILE = 40,
    TYPECK_MESSAGE = 160,
    TYPECK_PATH = 512,

    // The most files one request carries.
    TYPECK_FILES = 16,
};

typedef enum
{
    // Nothing asked yet, or this build has no checker.
    TypeckOff,

    // No compiler where it was told to be.
    TypeckMissing,

    // An answer is there, none is being made.
    TypeckIdle,

    // A request is being checked.
    TypeckWorking,

    // The compiler would not load or the check threw: `failure` says why.
    TypeckFailed,

} TypeckState;

typedef struct
{
    char file[TYPECK_FILE];
    s32 line;
    s32 column;
    bool error;
    char message[TYPECK_MESSAGE];

} TypeckProblem;

typedef struct
{
    const char* name;
    const char* text;

} TypeckFile;

typedef struct
{
    TypeckState state;

    // Grows with every answer, so a caller knows a new one came.
    u32 generation;

    s32 count;
    TypeckProblem problems[TYPECK_PROBLEMS];

    char failure[TYPECK_MESSAGE];

} TypeckResult;

typedef struct Typeck Typeck;

// Whether this build can check at all: it has QuickJS and threads.
bool typeck_supported(void);

// Where the compiler is, for a TIC-80 folder: the TIC80_TYPESCRIPT variable
// if it names a file, else `<folder>/typescript/typescript.js`. Fills `out`
// and tells whether the file is there.
bool typeck_find(const char* folder, char* out, s32 size);

// `compiler` is the path of typescript.js; its lib files are in the folder
// it is in. NULL if the build cannot check.
Typeck* typeck_new(const char* compiler);

// Stops the thread, quickly even in the middle of a check.
void typeck_free(Typeck* tc);

// The files to check and the levels the cart asked for, the text after the
// `check:` of its header (typeck_levels), or NULL. A request still waiting for
// the thread is replaced by this one. Never blocks.
void typeck_request(Typeck* tc, const TypeckFile* files, s32 count, const char* levels);

// The levels of a cart: the text after `check:` in a comment line among the
// first lines of its main file, `// check: unused=warn, implicit-any=off` or
// `-- check: strict=off`. Fills `out` (empty when there is none) and says
// whether the line was there.
//
//   strict        off turns the compiler's strict mode off; the default is on
//   implicit-any  a value with no type: error (the default under strict), warn, off
//   unused        a name never used: warn, error, off (the default)
//
// Anything else is ignored.
bool typeck_levels(const char* text, char* out, s32 size);

// Copies the last answer and the state; never blocks beyond a copy.
void typeck_take(Typeck* tc, TypeckResult* out);
