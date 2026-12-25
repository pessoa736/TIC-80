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

#include "typecheck.h"

// A language server, for the carts a compiler of ours does not check: the
// editor starts the server the person has installed (LuaLS for Lua), gives it
// the files of the cart as documents in memory, and shows what it publishes
// as the checker shows its problems. The server runs as a process of its own
// and is spoken to on a thread of its own, so the editor never waits for it.
//
// Nothing of the studio is read here, so it links and is tested alone, against
// a server the test makes.

// Whether this build can start a server.
bool lsp_supported(void);

// Where the server is, for a TIC-80 folder: the TIC80_LUALS variable if it
// names a file, else `<folder>/luals/bin/lua-language-server`, else the
// program of that name on the PATH. Fills `out` and tells whether it was found.
bool lsp_find(const char* folder, char* out, s32 size);

// The server is started at the first request. `arg` is one argument for it,
// or NULL. `language` is the languageId of the documents ("lua").
typedef struct Lsp Lsp;
Lsp* lsp_new(const char* program, const char* arg, const char* language);

// Closes the server: asks it to stop, then ends it.
void lsp_free(Lsp* lsp);

// The files of the cart, and the levels of its `check:` line (typeck_levels),
// or NULL. A request still waiting for the thread is replaced. Never blocks.
void lsp_request(Lsp* lsp, const TypeckFile* files, s32 count, const char* levels);

// The problems published so far, in the checker's result: the state is Working
// until the server has answered, Failed if it could not start.
void lsp_take(Lsp* lsp, TypeckResult* out);
