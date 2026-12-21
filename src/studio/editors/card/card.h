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
#include "studio/cartfiles.h"
#include "studio/mouse.h"

// The cart screen: the code chunk as a memory card. Every file of the cart
// takes 1 KB blocks of it, 64 of them, 512 in PRO; the screen lists the files
// and makes, renames, copies, deletes and opens them.

enum
{
    CARD_BLOCK = 1024,
};

typedef struct Card Card;

typedef void (*CardConfirmDone)(void* data, bool yes);

typedef struct
{
    void* host;
    tic_mem* tic;
    MouseState* mouse;

    // the code editor shows the file
    void (*openFile)(void* host, const char* name);
    // the cart's code changed
    void (*changed)(void* host);
    // a file changed its name: the code editor follows it
    void (*renamed)(void* host, const char* from, const char* to);
    // a yes or no; done gets the answer
    void (*confirm)(void* host, const char** rows, s32 count, CardConfirmDone done, void* data);

} CardDeps;

typedef struct
{
    struct
    {
        bool pointerOwned;
        bool captured; // the keys are someone else's this frame

    } frame;

    s32 editorTop;
    const tic_script* script; // the cart's main language
    const char* open;         // the file the code editor holds, NULL for the whole code

} CardView;

typedef enum
{
    CARD_LIST,
    CARD_NAME,
} CardMode;

typedef enum
{
    CARD_NEW_SCRIPT,
    CARD_NEW_DATA,
    CARD_RENAME,
    CARD_DUPLICATE,
} CardAsk;

struct Card
{
    CardDeps deps;
    const CardView* view;
    tic_mem* tic;

    s32 selected;
    s32 scroll;
    s32 ticks;

    CardMode mode;
    CardAsk ask;
    char name[CARTFILES_NAME];

    struct
    {
        char text[48];
        u8 color;
        s32 ticks;
    } message;

    char deleting[CARTFILES_NAME];
};

void initCard(Card*, const CardDeps* deps);
void card_set_view(Card*, const CardView* view);
void card_tick(Card*);
// ESC: closes the name prompt; false when there was none.
bool card_escape(Card*);
void freeCard(Card*);

// The actions the keys and the buttons take, for the host's menu too.
void card_open(Card*);
void card_new(Card*, bool data);
void card_rename(Card*);
void card_duplicate(Card*);
void card_delete(Card*);

// The blocks a file takes, its file line with it.
s32 card_blocks(s32 bytes);
// The blocks the card has.
s32 card_capacity(void);
