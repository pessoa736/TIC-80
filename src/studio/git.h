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

#include "cartree.h"

// A cart's own git repository, kept bare and out of sight in the app's
// folder: the cart goes in and out through cartree.h, as files that exist
// only in memory. One branch, main, and one remote, origin.

typedef struct tic_git tic_git;

enum
{
    TIC_GIT_ERROR = 256,
    TIC_GIT_CONFLICTS = 16,
};

typedef struct
{
    char error[TIC_GIT_ERROR];

    // a commit with nothing new, a pull with nothing to take
    bool unchanged;

    // the files two sides changed in the same lines, after a pull that
    // could not merge; the cart and the branch are as they were
    s32 conflicts;
    char conflict[TIC_GIT_CONFLICTS][TIC_TREE_PATH];
} tic_git_result;

// The repository at path, made if there is none.
tic_git* tic_git_open(const char* path, tic_git_result* result);
void tic_git_close(tic_git* git);

// A copy of the repository at url in path: the way into a project someone
// else started. Only https:// addresses, unless local is true (tests).
tic_git* tic_git_clone(const char* url, const char* path, const char* token, bool local, tic_git_result* result);

// Where push and pull go. Only https:// addresses, unless local is true.
bool tic_git_remote(tic_git* git, const char* url, bool local, tic_git_result* result);

// The cart as a new commit on main, by name and email.
bool tic_git_commit(tic_git* git, const tic_cartridge* cart, const tic_script* main, const char* message,
                    const char* name, const char* email, tic_git_result* result);

// The cart of the last commit on main.
bool tic_git_load(tic_git* git, tic_cartridge* cart, const tic_script* main, tic_git_result* result);

// main to origin; token, when there is one, is the password over https.
bool tic_git_push(tic_git* git, const char* token, tic_git_result* result);

// origin's main into main: a fast-forward, or a merge commit by name and
// email when both sides changed. Conflicts stop it with the files named.
bool tic_git_pull(tic_git* git, const char* token, const char* name, const char* email, tic_git_result* result);
