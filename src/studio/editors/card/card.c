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

#include "card.h"
#include "api.h"
#include "studio/keyboard.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The code chunk's bytes: the terminator takes the last one in PRO.
#if defined(TIC80_PRO)
#define CARD_BYTES (sizeof(tic_code) - 1)
#else
#define CARD_BYTES TIC_BANK_SIZE
#endif

#define CARD_LIST_ROW      8
#define CARD_MESSAGE_TICKS 180

static const u8 Colors[] = {
    tic_color_light_green,
    tic_color_light_blue,
    tic_color_orange,
    tic_color_yellow,
    tic_color_red,
    tic_color_purple,
    tic_color_cyan,
    tic_color_green,
    tic_color_blue,
    tic_color_light_grey,
};

typedef struct
{
    tic_rect grid;
    s32 cols, rows, cw, ch;
    tic_rect list;
    s32 listRows;
    tic_rect bar;
} Layout;

s32 card_capacity(void)
{
    return (s32)((CARD_BYTES + CARD_BLOCK - 1) / CARD_BLOCK);
}

s32 card_blocks(s32 bytes)
{
    return (bytes + CARD_BLOCK - 1) / CARD_BLOCK;
}

static char* cardCode(Card* card)
{
    return card->tic->cart.code.data;
}

static const tic_script* mainScript(Card* card)
{
    return card->view ? card->view->script : NULL;
}

static s32 listFiles(Card* card, CartFile* files)
{
    return cartfiles_list(cardCode(card), mainScript(card), files, CARTFILES_MAX);
}

// The bytes a file takes: its file line and its text.
static s32 fileBytes(const CartFile* files, s32 count, s32 index, s32 total)
{
    const s32 from = index ? files[index].line : 0;
    const s32 to = index + 1 < count ? files[index + 1].line : total;

    return to - from;
}

static u8 fileColor(s32 index)
{
    return Colors[index % (s32)(sizeof Colors / sizeof Colors[0])];
}

static void message(Card* card, const char* text, u8 color)
{
    snprintf(card->message.text, sizeof card->message.text, "%s", text);
    card->message.color = color;
    card->message.ticks = CARD_MESSAGE_TICKS;
}

static Layout layout(Card* card)
{
    const s32 top = card->view->editorTop;
    const s32 capacity = card_capacity();
    const s32 areaHeight = TIC80_HEIGHT - top - 11 - 12;

    Layout l = {0};
    l.cols = capacity <= 64 ? 8 : 16;
    l.rows = capacity / l.cols;
    l.cw = 112 / l.cols;
    l.ch = areaHeight / l.rows;

    if(capacity <= 64)
        l.cw = l.ch = MIN(l.cw, l.ch);

    l.grid = (tic_rect){5, top + 12, l.cols * l.cw, l.rows * l.ch};
    l.list = (tic_rect){124, top + 12, TIC80_WIDTH - 124 - 3, areaHeight};
    l.listRows = areaHeight / CARD_LIST_ROW;
    l.bar = (tic_rect){0, TIC80_HEIGHT - 10, TIC80_WIDTH, 10};

    return l;
}

static void clampSelection(Card* card, s32 count, s32 listRows)
{
    if(card->selected >= count)
        card->selected = count - 1;

    if(card->selected < 0)
        card->selected = 0;

    if(card->selected < card->scroll)
        card->scroll = card->selected;

    if(card->selected >= card->scroll + listRows)
        card->scroll = card->selected - listRows + 1;

    if(card->scroll > MAX(count - listRows, 0))
        card->scroll = MAX(count - listRows, 0);

    if(card->scroll < 0)
        card->scroll = 0;
}

// A name to start the prompt with: stem, a number, the extension.
static void suggest(Card* card, const char* stem, const char* ext)
{
    for(s32 n = 1; n < 1000; n++)
    {
        char name[2 * CARTFILES_NAME + 8];
        snprintf(name, sizeof name, "%s%i%s", stem, n, ext);

        if(strlen(name) < sizeof card->name && cartfiles_name_ok(cardCode(card), mainScript(card), name, -1))
        {
            memcpy(card->name, name, strlen(name) + 1);
            return;
        }
    }
}

static const char* mainExtension(Card* card)
{
    const tic_script* script = mainScript(card);
    return script && script->fileExtension ? script->fileExtension : "";
}

void card_open(Card* card)
{
    CartFile files[CARTFILES_MAX];
    const s32 count = listFiles(card, files);

    if(card->selected >= 0 && card->selected < count && card->deps.openFile)
        card->deps.openFile(card->deps.host, files[card->selected].name);
}

void card_new(Card* card, bool data)
{
    card->mode = CARD_NAME;
    card->ask = data ? CARD_NEW_DATA : CARD_NEW_SCRIPT;

    if(data)
        suggest(card, "data", ".txt");
    else
        suggest(card, "file", mainExtension(card));
}

void card_rename(Card* card)
{
    CartFile files[CARTFILES_MAX];
    const s32 count = listFiles(card, files);

    if(card->selected <= 0 || card->selected >= count)
    {
        message(card, "THE MAIN FILE KEEPS ITS NAME", tic_color_orange);
        return;
    }

    card->mode = CARD_NAME;
    card->ask = CARD_RENAME;
    snprintf(card->name, sizeof card->name, "%s", files[card->selected].name);
}

void card_duplicate(Card* card)
{
    CartFile files[CARTFILES_MAX];
    const s32 count = listFiles(card, files);

    if(card->selected < 0 || card->selected >= count)
        return;

    char stem[CARTFILES_NAME];
    snprintf(stem, sizeof stem, "%s", files[card->selected].name);

    char* dot = strrchr(stem, '.');
    char ext[CARTFILES_NAME] = "";

    if(dot)
    {
        snprintf(ext, sizeof ext, "%s", dot);
        *dot = '\0';
    }

    card->mode = CARD_NAME;
    card->ask = CARD_DUPLICATE;
    suggest(card, stem, ext);
}

static void deleteDone(void* data, bool yes)
{
    Card* card = data;

    if(!yes)
        return;

    CartFile files[CARTFILES_MAX];
    const s32 count = listFiles(card, files);

    for(s32 i = 1; i < count; i++)
        if(strcmp(files[i].name, card->deleting) == 0)
        {
            cartfiles_remove(cardCode(card), mainScript(card), i);

            if(card->deps.changed)
                card->deps.changed(card->deps.host);

            message(card, "FILE DELETED", tic_color_light_grey);
            break;
        }
}

void card_delete(Card* card)
{
    CartFile files[CARTFILES_MAX];
    const s32 count = listFiles(card, files);

    if(card->selected <= 0 || card->selected >= count)
    {
        message(card, "THE MAIN FILE STAYS", tic_color_orange);
        return;
    }

    snprintf(card->deleting, sizeof card->deleting, "%s", files[card->selected].name);

    static const char* Rows[] =
        {
            "DELETE THIS FILE?",
            "",
            "IT GOES WITH ALL ITS TEXT",
        };

    if(card->deps.confirm)
        card->deps.confirm(card->deps.host, Rows, (s32)(sizeof Rows / sizeof Rows[0]), deleteDone, card);
    else
        deleteDone(card, true);
}

// The prompt's name, given an extension when it has none.
static void completeName(Card* card)
{
    if(strchr(card->name, '.') || card->ask == CARD_RENAME)
        return;

    const char* ext = card->ask == CARD_NEW_DATA ? ".txt" : card->ask == CARD_NEW_SCRIPT ? mainExtension(card)
                                                                                         : "";
    const size_t size = strlen(card->name);

    if(size + strlen(ext) < sizeof card->name)
        strcat(card->name, ext);
}

static void confirmName(Card* card)
{
    completeName(card);

    char* code = cardCode(card);
    const tic_script* script = mainScript(card);
    const s32 self = card->ask == CARD_RENAME ? card->selected : -1;

    if(!cartfiles_name_ok(code, script, card->name, self))
    {
        message(card, "LETTERS, DIGITS, _ - AND ONE .EXT", tic_color_red);
        return;
    }

    CartFile files[CARTFILES_MAX];
    const s32 count = listFiles(card, files);

    if(card->ask != CARD_RENAME && count >= CARTFILES_MAX)
    {
        message(card, "THE CARD HOLDS NO MORE FILES", tic_color_red);
        return;
    }

    bool done = false;

    switch(card->ask)
    {
        case CARD_NEW_SCRIPT:
        case CARD_NEW_DATA:
            done = cartfiles_add(code, CARD_BYTES, script, card->name, "");
            break;

        case CARD_RENAME:
        {
            char from[CARTFILES_NAME];
            snprintf(from, sizeof from, "%s", files[card->selected].name);

            done = cartfiles_rename(code, CARD_BYTES, script, card->selected, card->name);

            if(done && card->deps.renamed)
                card->deps.renamed(card->deps.host, from, card->name);
            break;
        }

        case CARD_DUPLICATE:
            done = cartfiles_duplicate(code, CARD_BYTES, script, card->selected, card->name);
            break;
    }

    if(!done)
    {
        message(card, "NO ROOM ON THE CARD", tic_color_red);
        return;
    }

    if(card->deps.changed)
        card->deps.changed(card->deps.host);

    // a new file goes last
    if(card->ask != CARD_RENAME)
        card->selected = count;

    card->mode = CARD_LIST;
    card->message.ticks = 0;
}

bool card_escape(Card* card)
{
    if(card->mode != CARD_NAME)
        return false;

    card->mode = CARD_LIST;
    return true;
}

static bool keys(Card* card)
{
    return !card->view->frame.captured;
}

static void nameTick(Card* card)
{
    if(!keys(card))
        return;

    char c = keyboard_text(card->tic);
    const size_t size = strlen(card->name);

    if(c && (isalnum((u8)c) || c == '_' || c == '-' || c == '.') && size + 1 < sizeof card->name)
    {
        card->name[size] = c;
        card->name[size + 1] = '\0';
    }
    else if(keyboard_pressed(card->tic, tic_key_backspace) && size)
        card->name[size - 1] = '\0';
    else if(keyboard_pressed_once(card->tic, tic_key_return))
        confirmName(card);
}

typedef struct
{
    const char* label;
    void (*action)(Card*);
    bool needsOther; // not for the main file
} Button;

static void newScript(Card* card)
{
    card_new(card, false);
}

static void newData(Card* card)
{
    card_new(card, true);
}

static const Button Buttons[] =
    {
        {"OPEN", card_open, false},
        {"+CODE", newScript, false},
        {"+DATA", newData, false},
        {"RENAME", card_rename, true},
        {"COPY", card_duplicate, false},
        {"DELETE", card_delete, true},
};

static tic_rect buttonRect(const Layout* l, s32 index)
{
    s32 x = 2;

    for(s32 i = 0; i < index; i++)
        x += (s32)strlen(Buttons[i].label) * TIC_ALTFONT_WIDTH + 7;

    return (tic_rect){x, l->bar.y + 1, (s32)strlen(Buttons[index].label) * TIC_ALTFONT_WIDTH + 5, 8};
}

static bool pointer(Card* card)
{
    return !card->view->frame.pointerOwned;
}

static bool clicked(Card* card, const tic_rect* rect)
{
    return pointer(card) && mouse_click(&card->deps.mouse[tic_mouse_left], rect);
}

static bool dblclicked(Card* card, const tic_rect* rect)
{
    return pointer(card) && mouse_dblclick(&card->deps.mouse[tic_mouse_left], rect);
}

// The file whose blocks hold the block at index, -1 for a free block.
static s32 blockFile(const CartFile* files, s32 count, s32 total, s32 block)
{
    s32 start = 0;

    for(s32 i = 0; i < count; i++)
    {
        start += card_blocks(fileBytes(files, count, i, total));

        if(block < start)
            return i;
    }

    return -1;
}

static void listTick(Card* card, const Layout* l, const CartFile* files, s32 count, s32 total)
{
    tic_mem* tic = card->tic;

    if(pointer(card))
    {
        if(mouse_over(tic, &l->list))
        {
            s32 wheel = tic->ram->input.mouse.scrolly;

            if(wheel)
                card->scroll += wheel > 0 ? -1 : 1;

            s32 row = (tic_api_mouse(tic).y - l->list.y) / CARD_LIST_ROW + card->scroll;

            if(row < count)
            {
                if(clicked(card, &l->list))
                    card->selected = row;

                if(dblclicked(card, &l->list))
                    card_open(card);
            }
        }

        if(mouse_over(tic, &l->grid))
        {
            tic_point mouse = tic_api_mouse(tic);
            const s32 block = (mouse.y - l->grid.y) / l->ch * l->cols + (mouse.x - l->grid.x) / l->cw;
            const s32 file = blockFile(files, count, total, block);

            if(file >= 0)
            {
                if(clicked(card, &l->grid))
                    card->selected = file;

                if(dblclicked(card, &l->grid))
                    card_open(card);
            }
        }

        for(s32 i = 0; i < (s32)(sizeof Buttons / sizeof Buttons[0]); i++)
        {
            tic_rect rect = buttonRect(l, i);

            if(clicked(card, &rect))
                Buttons[i].action(card);
        }
    }

    if(!keys(card) || card->mode != CARD_LIST)
        return;

    const bool ctrl = tic_api_key(tic, tic_key_ctrl);
    const bool shift = tic_api_key(tic, tic_key_shift);

    if(keyboard_pressed(tic, tic_key_up))
        card->selected--;
    else if(keyboard_pressed(tic, tic_key_down))
        card->selected++;
    else if(keyboard_pressed(tic, tic_key_home))
        card->selected = 0;
    else if(keyboard_pressed(tic, tic_key_end))
        card->selected = count - 1;
    else if(keyboard_pressed_once(tic, tic_key_return))
        card_open(card);
    else if(keyboard_pressed_once(tic, tic_key_insert))
        card_new(card, shift);
    else if(keyboard_pressed_once(tic, tic_key_f2))
        card_rename(card);
    else if(ctrl && keyboard_pressed_once(tic, tic_key_d))
        card_duplicate(card);
    else if(keyboard_pressed_once(tic, tic_key_delete))
        card_delete(card);

    // the typed letters of a list are not a prompt's
    keyboard_text(tic);
}

static void drawBlocks(Card* card, const Layout* l, const CartFile* files, s32 count, s32 total)
{
    tic_mem* tic = card->tic;
    const s32 capacity = card_capacity();
    const bool blink = (card->ticks / 20) % 2;

    tic_api_rect(tic, l->grid.x - 2, l->grid.y - 2, l->grid.w + 3, l->grid.h + 3, tic_color_black);

    s32 block = 0;

    for(s32 i = 0; i < count && block < capacity; i++)
    {
        const s32 blocks = card_blocks(fileBytes(files, count, i, total));
        const u8 color = card->selected == i && blink ? tic_color_white : fileColor(i);

        for(s32 b = 0; b < blocks && block < capacity; b++, block++)
        {
            const s32 x = l->grid.x + block % l->cols * l->cw;
            const s32 y = l->grid.y + block / l->cols * l->ch;

            if(files[i].script)
                tic_api_rect(tic, x, y, l->cw - 1, l->ch - 1, color);
            else
                tic_api_rectb(tic, x, y, l->cw - 1, l->ch - 1, color);
        }
    }

    for(; block < capacity; block++)
    {
        const s32 x = l->grid.x + block % l->cols * l->cw;
        const s32 y = l->grid.y + block / l->cols * l->ch;

        tic_api_rect(tic, x, y, l->cw - 1, l->ch - 1, tic_color_dark_blue);
    }
}

static void drawList(Card* card, const Layout* l, const CartFile* files, s32 count, s32 total)
{
    tic_mem* tic = card->tic;
    const char* open = card->view->open;

    for(s32 row = 0; row < l->listRows && card->scroll + row < count; row++)
    {
        const s32 i = card->scroll + row;
        const s32 y = l->list.y + row * CARD_LIST_ROW;

        if(i == card->selected)
            tic_api_rect(tic, l->list.x, y - 1, l->list.w, CARD_LIST_ROW, tic_color_grey);

        if(files[i].script)
            tic_api_rect(tic, l->list.x + 1, y + 1, 4, 4, fileColor(i));
        else
            tic_api_rectb(tic, l->list.x + 1, y + 1, 4, 4, fileColor(i));

        char name[16];
        const size_t size = strlen(files[i].name);

        if(size > 12)
            snprintf(name, sizeof name, "%.11s~", files[i].name);
        else
            snprintf(name, sizeof name, "%s", files[i].name);

        const bool isOpen = open && strcmp(open, files[i].name) == 0;
        tic_api_print(tic, name, l->list.x + 7, y, isOpen ? tic_color_yellow : tic_color_white, false, 1, false);

        char blocks[16];
        snprintf(blocks, sizeof blocks, "%i", card_blocks(fileBytes(files, count, i, total)));
        tic_api_print(tic, blocks, l->list.x + l->list.w - (s32)strlen(blocks) * TIC_ALTFONT_WIDTH - 1, y + 1,
                      tic_color_light_grey, true, 1, true);
    }

    // the files past the list
    if(count > l->listRows)
    {
        const s32 height = MAX(l->list.h * l->listRows / count, 2);
        const s32 y = l->list.y + (l->list.h - height) * card->scroll / MAX(count - l->listRows, 1);

        tic_api_rect(tic, l->list.x + l->list.w + 1, y, 1, height, tic_color_light_grey);
    }
}

static void drawBar(Card* card, const Layout* l, s32 count)
{
    tic_mem* tic = card->tic;

    tic_api_rect(tic, l->bar.x, l->bar.y, l->bar.w, l->bar.h, tic_color_black);

    if(card->mode == CARD_NAME)
    {
        static const char* Asks[] = {"NEW FILE:", "NEW DATA:", "RENAME:", "COPY AS:"};

        const s32 x = tic_api_print(tic, Asks[card->ask], 2, l->bar.y + 2, tic_color_light_grey, true, 1, false) + 4;
        const s32 w = tic_api_print(tic, card->name, x, l->bar.y + 2, tic_color_white, true, 1, false);

        if((card->ticks / 16) % 2)
            tic_api_rect(tic, x + w, l->bar.y + 1, TIC_FONT_WIDTH - 1, TIC_FONT_HEIGHT + 1, tic_color_red);
    }
    else
    {
        for(s32 i = 0; i < (s32)(sizeof Buttons / sizeof Buttons[0]); i++)
        {
            const tic_rect rect = buttonRect(l, i);
            const bool off = Buttons[i].needsOther && card->selected == 0;
            const bool over = pointer(card) && mouse_over(tic, &rect);

            tic_api_rect(tic, rect.x, rect.y, rect.w, rect.h, over && !off ? tic_color_grey : tic_color_dark_grey);
            tic_api_print(tic, Buttons[i].label, rect.x + 3, rect.y + 2, off ? tic_color_grey : tic_color_white, true, 1, true);
        }
    }

    (void)count;

    if(card->message.ticks > 0)
    {
        const s32 width = (s32)strlen(card->message.text) * TIC_ALTFONT_WIDTH;
        const s32 y = l->bar.y - 8;

        tic_api_rect(tic, TIC80_WIDTH - width - 6, y - 1, width + 4, 8, tic_color_black);
        tic_api_print(tic, card->message.text, TIC80_WIDTH - width - 4, y + 1, card->message.color, true, 1, true);
    }
}

static void drawHeader(Card* card, const CartFile* files, s32 count, s32 total)
{
    tic_mem* tic = card->tic;
    const s32 y = card->view->editorTop + 3;

    tic_api_print(tic, "MEMORY CARD", 5, y, tic_color_white, false, 1, false);

    s32 used = 0;

    for(s32 i = 0; i < count; i++)
        used += card_blocks(fileBytes(files, count, i, total));

    char text[64];
    snprintf(text, sizeof text, "%i/%i BLOCKS  %i/%i BYTES", used, card_capacity(), total, (s32)CARD_BYTES);

    const s32 width = (s32)strlen(text) * TIC_ALTFONT_WIDTH;
    tic_api_print(tic, text, TIC80_WIDTH - width - 3, y + 1,
                  total * 10 > (s32)CARD_BYTES * 9 ? tic_color_orange : tic_color_light_grey, true, 1, true);
}

void card_tick(Card* card)
{
    if(!card->view)
        return;

    tic_mem* tic = card->tic;
    const Layout l = layout(card);

    CartFile files[CARTFILES_MAX];
    s32 count = listFiles(card, files);
    s32 total = (s32)strlen(cardCode(card));

    clampSelection(card, count, l.listRows);

    if(card->mode == CARD_NAME)
        nameTick(card);
    else
        listTick(card, &l, files, count, total);

    // the actions may have changed the files
    count = listFiles(card, files);
    total = (s32)strlen(cardCode(card));
    clampSelection(card, count, l.listRows);

    tic_api_rect(tic, 0, card->view->editorTop, TIC80_WIDTH, TIC80_HEIGHT - card->view->editorTop, tic_color_dark_grey);

    drawHeader(card, files, count, total);
    drawBlocks(card, &l, files, count, total);
    drawList(card, &l, files, count, total);
    drawBar(card, &l, count);

    if(card->message.ticks > 0)
        card->message.ticks--;

    card->ticks++;
}

void initCard(Card* card, const CardDeps* deps)
{
    *card = (Card){
        .deps = *deps,
        .tic = deps->tic,
    };
}

void card_set_view(Card* card, const CardView* view)
{
    card->view = view;
}

void freeCard(Card* card)
{
    free(card);
}
