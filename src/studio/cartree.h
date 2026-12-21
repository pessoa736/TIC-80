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

// A cart as a tree of text files, the shape git keeps it in: one file per
// script and one per part of each bank, made and read in memory, so a cart
// stays one .tic and a folder on disk is only a choice.
//
//   main.lua            the main file (its language's extension)
//   enemy.lua           each "@@@ file:" of the cart, under its own name
//   assets/tiles.txt    for each part with data, one line per row, "000:<hex>"
//   assets/map1.txt     or "000:" when the row is empty, with a blank line
//   ...                 between rows, so changes to neighbouring rows in two
//                       places merge without a conflict; bank N > 0 adds N
//                       to the name

enum
{
    TIC_TREE_PATH = 64,
};

// Called once per file, in a fixed order; text is not zero-terminated.
typedef void (*tic_tree_put)(void* data, const char* path, const char* text, s32 size);

// The files of a cart whose main file is in main's language. False without
// memory.
bool tic_cart_tree_save(const tic_cartridge* cart, const tic_script* main, tic_tree_put put, void* data);

// The file at path, or NULL when the tree has none; size gets its length.
typedef const char* (*tic_tree_get)(void* data, const char* path, s32* size);

// A cart from a tree: paths lists every file in it, main the language of the
// main file. False, with the path in error, for a file with a merge
// conflict's markers or one that does not fit in the cart.
bool tic_cart_tree_load(tic_cartridge* cart, const tic_script* main, const char* const* paths, s32 count,
                        tic_tree_get get, void* data, char error[TIC_TREE_PATH]);
