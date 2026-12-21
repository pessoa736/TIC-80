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

#include "cartree.h"
#include "tools.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct Section
{
    const char* name;
    s32 count;
    s32 offset;
    s32 size;
    bool flip;
} Sections[] =
    {
        // the parts of a bank, as src/studio/project.c writes them
        {"tiles", TIC_BANK_SPRITES, offsetof(tic_bank, tiles), sizeof(tic_tile), true},
        {"sprites", TIC_BANK_SPRITES, offsetof(tic_bank, sprites), sizeof(tic_tile), true},
        {"map", TIC_MAP_HEIGHT, offsetof(tic_bank, map), TIC_MAP_WIDTH, true},
        {"waves", WAVES_COUNT, offsetof(tic_bank, sfx.waveforms), sizeof(tic_waveform), true},
        {"sfx", SFX_COUNT, offsetof(tic_bank, sfx.samples), sizeof(tic_sample), true},
        {"patterns", MUSIC_PATTERNS, offsetof(tic_bank, music.patterns), sizeof(tic_track_pattern), true},
        {"tracks", MUSIC_TRACKS, offsetof(tic_bank, music.tracks), sizeof(tic_track), true},
        {"flags", TIC_SPRITE_BANKS, offsetof(tic_bank, flags), TIC_BANK_SPRITES, true},
        {"screen", TIC80_HEIGHT, offsetof(tic_bank, screen), sizeof(tic_screen) / TIC80_HEIGHT, true},
        {"palette", TIC_PALETTES, offsetof(tic_bank, palette), sizeof(tic_palette), false},
};

static void sectionPath(char* path, const struct Section* section, s32 bank)
{
    if(bank)
        snprintf(path, TIC_TREE_PATH, "assets/%s%d.txt", section->name, bank);
    else
        snprintf(path, TIC_TREE_PATH, "assets/%s.txt", section->name);
}

static const char LangPath[] = "assets/lang.txt";

// The cart's code, cut at its file lines.
typedef struct
{
    char name[TIC_TREE_PATH];
    const char* start;
    const char* end;
} Piece;

static s32 cutCode(const char* code, const char* end, const tic_script* main, Piece* pieces, s32 max)
{
    s32 count = 1;
    snprintf(pieces[0].name, TIC_TREE_PATH, "main%s", main->fileExtension ? main->fileExtension : ".txt");
    pieces[0].start = code;

    for(const char* line = code; line < end;)
    {
        const char* next = memchr(line, '\n', end - line);
        next = next ? next + 1 : end;

        s32 size = 0;
        const char* name = tic_script_file_line(line, &size);

        if(name && count < max)
        {
            pieces[count - 1].end = line;
            snprintf(pieces[count].name, TIC_TREE_PATH, "%.*s", size, name);
            pieces[count].start = next;
            count++;
        }

        line = next;
    }

    pieces[count - 1].end = end;
    return count;
}

bool tic_cart_tree_save(const tic_cartridge* cart, const tic_script* main, tic_tree_put put, void* data)
{
    const char* code = cart->code.data;
    const char* codeEnd = memchr(code, '\0', sizeof(tic_code));
    codeEnd = codeEnd ? codeEnd : code + sizeof(tic_code);

    Piece pieces[64];
    const s32 count = cutCode(code, codeEnd, main, pieces, COUNT_OF(pieces));

    for(s32 i = 0; i < count; i++)
        put(data, pieces[i].name, pieces[i].start, (s32)(pieces[i].end - pieces[i].start));

    // room for the longest part: a row of hex, its index and a blank line,
    // per row
    size_t longest = 0;

    FOR(const struct Section*, section, Sections)
    {
        const size_t size = (size_t)section->count * (section->size * 2 + sizeof "000:\n\n");
        longest = size > longest ? size : longest;
    }

    char* text = malloc(longest + 1);

    if(!text)
        return false;

    for(s32 b = 0; b < TIC_BANKS; b++)
        FOR(const struct Section*, section, Sections)
        {
            const u8* rows = (const u8*)&cart->banks[b] + section->offset;

            if(tic_tool_empty(rows, section->size * section->count))
                continue;

            char* ptr = text;

            for(s32 r = 0; r < section->count; r++)
            {
                const u8* row = rows + section->size * r;

                // every row has its line, an empty one without data: a row
                // filled in two places then changes two different lines
                // instead of adding two at the same spot
                ptr += sprintf(ptr, "%03d:", r);

                if(!tic_tool_empty(row, section->size))
                {
                    tic_tool_buf2str(row, section->size, ptr, section->flip);
                    ptr += strlen(ptr);
                }

                ptr += sprintf(ptr, "\n\n");
            }

            char path[TIC_TREE_PATH];
            sectionPath(path, section, b);
            put(data, path, text, (s32)(ptr - text));
        }

    if(cart->lang)
    {
        char* ptr = text + sprintf(text, "000:");
        tic_tool_buf2str(&cart->lang, sizeof cart->lang, ptr, false);
        ptr += strlen(ptr);
        ptr += sprintf(ptr, "\n");
        put(data, LangPath, text, (s32)(ptr - text));
    }

    free(text);
    return true;
}

// A line git leaves where two changes met.
static bool conflicted(const char* text, s32 size)
{
    static const char* const Marks[] = {"<<<<<<< ", ">>>>>>> ", "=======\n", "=======\r\n"};

    for(const char* line = text; line < text + size;)
    {
        for(s32 m = 0; m < COUNT_OF(Marks); m++)
        {
            const size_t len = strlen(Marks[m]);

            if((size_t)(text + size - line) >= len && memcmp(line, Marks[m], len) == 0)
                return true;
        }

        const char* next = memchr(line, '\n', text + size - line);
        line = next ? next + 1 : text + size;
    }

    return false;
}

static void loadRows(const char* text, s32 size, u8* rows, const struct Section* section)
{
    for(const char* line = text; line < text + size;)
    {
        const char* next = memchr(line, '\n', text + size - line);
        const char* end = next ? next : text + size;

        s32 index = 0, digits = 0;

        while(line + digits < end && digits < 3 && line[digits] >= '0' && line[digits] <= '9')
            index = index * 10 + (line[digits++] - '0');

        // "000:" and the whole row, or the line is not a row
        if(digits == 3 && line[3] == ':' && index < section->count && end - (line + 4) >= section->size * 2)
            tic_tool_str2buf(line + 4, section->size * 2, rows + section->size * index, section->flip);

        line = next ? next + 1 : text + size;
    }
}

static int byName(const void* a, const void* b)
{
    return strcmp(*(const char* const*)a, *(const char* const*)b);
}

static bool append(char* code, size_t* used, const char* text, s32 size)
{
    if(*used + size + 1 > sizeof(tic_code))
        return false;

    memcpy(code + *used, text, size);
    *used += size;
    code[*used] = '\0';
    return true;
}

bool tic_cart_tree_load(tic_cartridge* cart, const tic_script* main, const char* const* paths, s32 count,
                        tic_tree_get get, void* data, char error[TIC_TREE_PATH])
{
    *error = '\0';

    for(s32 i = 0; i < count; i++)
    {
        s32 size = 0;
        const char* text = get(data, paths[i], &size);

        if(text && conflicted(text, size))
        {
            snprintf(error, TIC_TREE_PATH, "%s", paths[i]);
            return false;
        }
    }

    // the scripts: the main file, then the others by name
    const char** scripts = malloc(sizeof(const char*) * (count + 1));

    if(!scripts)
        return false;

    char mainPath[TIC_TREE_PATH];
    snprintf(mainPath, sizeof mainPath, "main%s", main->fileExtension ? main->fileExtension : ".txt");

    s32 others = 0;

    for(s32 i = 0; i < count; i++)
        if(strncmp(paths[i], "assets/", 7) != 0 && strcmp(paths[i], mainPath) != 0)
            scripts[others++] = paths[i];

    qsort(scripts, others, sizeof *scripts, byName);

    memset(cart, 0, sizeof *cart);

    size_t used = 0;
    bool fits = true;
    const tic_script* previous = main;

    {
        s32 size = 0;
        const char* text = get(data, mainPath, &size);

        if(text)
            fits = append(cart->code.data, &used, text, size);
    }

    for(s32 i = 0; i < others && fits; i++)
    {
        s32 size = 0;
        const char* text = get(data, scripts[i], &size);
        char line[TIC_TREE_PATH * 2];

        // a file line in the comment of the file before it
        const char* comment = previous->singleComment ? previous->singleComment : "--";
        const s32 lineSize = snprintf(line, sizeof line, "%s%s @@@ file: %s\n",
                                      used && cart->code.data[used - 1] != '\n' ? "\n" : "", comment, scripts[i]);

        fits = append(cart->code.data, &used, line, lineSize) && (!text || append(cart->code.data, &used, text, size));

        if(!fits)
            snprintf(error, TIC_TREE_PATH, "%s", scripts[i]);

        // a data file's line takes the main file's comment
        previous = tic_script_data_file(scripts[i], (s32)strlen(scripts[i]))
                       ? main
                       : tic_script_for_file(scripts[i], (s32)strlen(scripts[i]), main, text ? text : "");
    }

    free(scripts);

    if(!fits)
    {
        if(!*error)
            snprintf(error, TIC_TREE_PATH, "%s", mainPath);

        return false;
    }

    for(s32 b = 0; b < TIC_BANKS; b++)
        FOR(const struct Section*, section, Sections)
        {
            char path[TIC_TREE_PATH];
            sectionPath(path, section, b);

            s32 size = 0;
            const char* text = get(data, path, &size);

            if(text)
                loadRows(text, size, (u8*)&cart->banks[b] + section->offset, section);
        }

    {
        s32 size = 0;
        const char* text = get(data, LangPath, &size);

        if(text && size >= 4 + (s32)sizeof cart->lang * 2 && memcmp(text, "000:", 4) == 0)
            tic_tool_str2buf(text + 4, sizeof cart->lang * 2, &cart->lang, false);
    }

    return true;
}
