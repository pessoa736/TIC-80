/* A cart as a tree of text files (src/studio/cartree.c), the shape git keeps
 * it in: a cart goes into the tree and comes back the same, rows of the
 * assets on lines of their own, and a file with a merge conflict is refused.
 * Configure with -DBUILD_WITH_LUA=ON -DBUILD_WITH_JS=ON -DBUILD_TESTS=ON;
 * ctest -R cartree-test runs it.
 */
#include "studio/cartree.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const tic_script EXPORT_SCRIPT(Lua);

static const tic_script* Lua = &EXPORT_SCRIPT(Lua);

// The tree, in memory.
static struct
{
    char path[TIC_TREE_PATH];
    char* text;
    s32 size;
} Files[128];

static s32 Count;

static void clear(void)
{
    for(s32 i = 0; i < Count; i++)
        free(Files[i].text);

    Count = 0;
}

static void put(void* data, const char* path, const char* text, s32 size)
{
    (void)data;
    assert(Count < (s32)(sizeof Files / sizeof *Files));

    snprintf(Files[Count].path, TIC_TREE_PATH, "%s", path);
    Files[Count].text = malloc(size + 1);
    memcpy(Files[Count].text, text, size);
    Files[Count].text[size] = '\0';
    Files[Count].size = size;
    Count++;
}

static const char* get(void* data, const char* path, s32* size)
{
    (void)data;

    for(s32 i = 0; i < Count; i++)
        if(strcmp(Files[i].path, path) == 0)
        {
            *size = Files[i].size;
            return Files[i].text;
        }

    return NULL;
}

static const char* text(const char* path)
{
    s32 size = 0;
    return get(NULL, path, &size);
}

static bool load(tic_cartridge* cart, char error[TIC_TREE_PATH])
{
    const char* paths[128];

    for(s32 i = 0; i < Count; i++)
        paths[i] = Files[i].path;

    return tic_cart_tree_load(cart, Lua, paths, Count, get, NULL, error);
}

static void fill(tic_cartridge* cart)
{
    memset(cart, 0, sizeof *cart);

    snprintf(cart->code.data, sizeof cart->code.data, "%s",
             "-- title: tree\n"
             "-- script: lua\n"
             "local e = require 'enemy'\n"
             "function TIC() cls(0) end\n"
             "-- @@@ file: enemy.lua\n"
             "return {hp = 3}\n"
             "-- @@@ file: fx.js\n"
             "function shake() { return 2 }\n");

    // a tile, a map row, a sound and a bank-1 tile
    memset(cart->banks[0].tiles.data[1].data, 0x12, sizeof(tic_tile));
    memset(cart->banks[0].map.data + TIC_MAP_WIDTH * 5, 7, TIC_MAP_WIDTH);
    cart->banks[0].sfx.samples.data[3].speed = 2;
    memset(cart->banks[1].tiles.data[0].data, 0x34, sizeof(tic_tile));
    cart->lang = 23;
}

static void testRoundTrip(void)
{
    static tic_cartridge cart, back;
    fill(&cart);

    clear();
    assert(tic_cart_tree_save(&cart, Lua, put, NULL));

    // one file per script and per part, nothing for empty parts
    assert(strcmp(text("main.lua"), "-- title: tree\n-- script: lua\nlocal e = require 'enemy'\nfunction TIC() cls(0) end\n") == 0);
    assert(strcmp(text("enemy.lua"), "return {hp = 3}\n") == 0);
    assert(strcmp(text("fx.js"), "function shake() { return 2 }\n") == 0);
    assert(text("assets/tiles.txt") && text("assets/map.txt") && text("assets/sfx.txt"));
    assert(text("assets/tiles1.txt") && !text("assets/sprites.txt") && !text("assets/music.txt"));
    assert(text("assets/lang.txt"));

    // every row on a line of its own, an empty one without data, a blank
    // line after each
    assert(strncmp(text("assets/map.txt"), "000:\n\n001:\n\n", 12) == 0);
    assert(strstr(text("assets/map.txt"), "\n\n005:70"));
    assert(strstr(text("assets/tiles.txt"), "\n\n255:\n\n"));

    char error[TIC_TREE_PATH];
    assert(load(&back, error));
    assert(strcmp(cart.code.data, back.code.data) == 0);
    assert(memcmp(&cart.banks, &back.banks, sizeof cart.banks) == 0);
    assert(back.lang == cart.lang);

    puts("cartree round trip ok");
}

// Two changes to neighbouring rows land on lines a blank line apart: a
// merge takes both. Here, a change on the side of the tree.
static void testRowsApart(void)
{
    static tic_cartridge cart, back;
    fill(&cart);
    memset(cart.banks[0].tiles.data[2].data, 0x56, sizeof(tic_tile));

    clear();
    assert(tic_cart_tree_save(&cart, Lua, put, NULL));

    const char* tiles = text("assets/tiles.txt");
    const char* one = strstr(tiles, "001:");
    const char* two = strstr(tiles, "002:");
    assert(one && two && two > one);

    // between the two rows: the end of row 1 and a blank line
    const char* gap = strchr(one, '\n');
    assert(gap && gap[1] == '\n' && gap + 2 == two);

    char error[TIC_TREE_PATH];
    assert(load(&back, error));
    assert(memcmp(&cart.banks, &back.banks, sizeof cart.banks) == 0);

    puts("cartree rows apart ok");
}

static void testConflict(void)
{
    static tic_cartridge cart, back;
    fill(&cart);

    clear();
    assert(tic_cart_tree_save(&cart, Lua, put, NULL));

    // git's markers in a file: the cart is not loaded, and the file is named
    for(s32 i = 0; i < Count; i++)
        if(strcmp(Files[i].path, "assets/map.txt") == 0)
        {
            free(Files[i].text);
            Files[i].text = strdup("<<<<<<< HEAD\n005:00\n=======\n005:11\n>>>>>>> other\n");
            Files[i].size = (s32)strlen(Files[i].text);
        }

    char error[TIC_TREE_PATH];
    assert(!load(&back, error));
    assert(strcmp(error, "assets/map.txt") == 0);

    puts("cartree conflict ok");
}

static void testTooBig(void)
{
    static tic_cartridge back;

    clear();
    put(NULL, "main.lua", "-- script: lua\n", 15);

    char* big = malloc(TIC_CODE_SIZE);
    memset(big, 'x', TIC_CODE_SIZE);
    put(NULL, "big.lua", big, TIC_CODE_SIZE);
    free(big);

    char error[TIC_TREE_PATH];
    assert(!load(&back, error));
    assert(strcmp(error, "big.lua") == 0);

    puts("cartree too big ok");
}

int main(void)
{
    testRoundTrip();
    testRowsApart();
    testConflict();
    testTooBig();
    clear();

    puts("cartree tests passed");
    return 0;
}
