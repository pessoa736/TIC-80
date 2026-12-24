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

struct tic_script;

// The suggestion box's model: an index of the names a cart uses, and the
// ranking of what to offer for the word being typed. It reads text and the
// language and nothing else, so it links and is tested alone: no editor, no
// screen, no host.
//
// The names come from the cart's own files (variables, functions, types, and
// for a member access the names seen after a dot), from the language's
// keywords and from the TIC-80 API with its parameters.

enum
{
    // The longest name the index keeps; a longer one is not offered.
    SUGGEST_NAME = 48,

    // The most names one index holds, and the files it reads.
    SUGGEST_ENTRIES = 1024,
    SUGGEST_FILES = 16,
    SUGGEST_FILE_NAME = 32,

    // The most rows a query keeps.
    SUGGEST_LIST = 24,

    // The rows the box shows at once: a few lines, below the caret.
    SUGGEST_ROWS = 5,

    // A name is offered from this many typed letters on, and after a dot from none.
    SUGGEST_MIN_WORD = 2,
};

typedef enum
{
    SuggestVar,
    SuggestFunc,
    SuggestType,
    SuggestApi,
    SuggestKeyword,

} SuggestKind;

typedef struct
{
    char name[SUGGEST_NAME];
    SuggestKind kind;

    // An API function's signature, `spr(id x y ...)`; NULL for the rest.
    const char* detail;

    // The cart file the name comes from: empty for the open file.
    const char* file;

} SuggestItem;

// One file's text for the index. `skipStart` to `skipEnd` is left out: the word
// under the caret, which would offer itself.
typedef struct
{
    const char* name;                // NULL for the open file
    const struct tic_script* script; // its language; NULL for the index's own
    const char* text;
    s32 size;
    s32 skipStart;
    s32 skipEnd;

} SuggestSource;

typedef struct
{
    char name[SUGGEST_NAME];
    u8 kind;
    u8 member; // seen after a dot
    u8 file;   // index into Suggest.files

} SuggestEntry;

typedef struct Suggest
{
    // The index.
    SuggestEntry* entries;
    s32 count;
    char files[SUGGEST_FILES][SUGGEST_FILE_NAME];
    s32 fileCount;
    u64 key; // what the index was built from: the same key, the same index

    // The list a query filled, best first.
    SuggestItem list[SUGGEST_LIST];
    s32 size;

    // The word asked about is itself a name: a key that takes the first item
    // would not be what its typist meant.
    bool exact;

} Suggest;

void suggest_init(Suggest* suggest);
void suggest_free(Suggest* suggest);

// A hash of the sources' text, to tell whether the index is still current. The
// word they leave out does not count.
u64 suggest_key(const struct tic_script* script, const SuggestSource* sources, s32 count);

// Reads the names of every source into the index, unless it is already current.
void suggest_index(Suggest* suggest, const struct tic_script* script, const SuggestSource* sources, s32 count);

// The best names for `word` into the list, and how many. `member` is the word
// of a member access, after a dot: only the names seen after one.
s32 suggest_query(Suggest* suggest, const struct tic_script* script, const char* word, s32 size, bool member);
