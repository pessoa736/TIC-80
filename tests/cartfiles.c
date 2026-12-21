/* The files of a cart as the cart screen sees them (src/studio/cartfiles.c):
 * listing, adding, renaming, removing, duplicating and replacing, all inside
 * the size of the code chunk. Configure with -DBUILD_WITH_LUA=ON
 * -DBUILD_WITH_JS=ON -DBUILD_TESTS=ON; ctest -R cartfiles-test runs it.
 */
#include "studio/cartfiles.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

extern const tic_script EXPORT_SCRIPT(Lua);
extern const tic_script EXPORT_SCRIPT(Js);

static const tic_script* Lua = &EXPORT_SCRIPT(Lua);
static const tic_script* Js = &EXPORT_SCRIPT(Js);

static char Code[4096];

static void testList(void)
{
    snprintf(Code, sizeof Code, "%s",
             "-- script: lua\n"
             "x = 1\n"
             "-- @@@ file: enemy.lua\n"
             "return {}\n"
             "// @@@ file: fx.js\n"
             "function f() {}\n"
             "-- @@@ file: fases.txt\n"
             "1,2,3\n");

    CartFile files[CARTFILES_MAX];
    const s32 count = cartfiles_list(Code, Lua, files, CARTFILES_MAX);

    assert(count == 4);
    assert(strcmp(files[0].name, "main.lua") == 0 && files[0].script == Lua && files[0].line == -1);
    assert(strcmp(files[1].name, "enemy.lua") == 0 && files[1].script == Lua && files[1].firstLine == 3);
    assert(strcmp(files[2].name, "fx.js") == 0 && files[2].script == Js);
    assert(strcmp(files[3].name, "fases.txt") == 0 && files[3].script == NULL);
    assert(strncmp(Code + files[1].start, "return {}\n", (size_t)(files[1].end - files[1].start)) == 0);
    assert(files[0].end == files[1].line);
    assert(files[3].end == (s32)strlen(Code));

    puts("cartfiles list ok");
}

static void testNames(void)
{
    assert(cartfiles_name_ok(Code, Lua, "player.lua", -1));
    assert(cartfiles_name_ok(Code, Lua, "levels_2.json", -1));
    assert(!cartfiles_name_ok(Code, Lua, "enemy.lua", -1)); // taken
    assert(cartfiles_name_ok(Code, Lua, "enemy.lua", 1));   // its own
    assert(!cartfiles_name_ok(Code, Lua, "main.lua", -1));  // the main file's
    assert(!cartfiles_name_ok(Code, Lua, "a b.lua", -1));
    assert(!cartfiles_name_ok(Code, Lua, "a.b.lua", -1));
    assert(!cartfiles_name_ok(Code, Lua, "", -1));
    assert(!cartfiles_name_ok(Code, Lua, ".lua", -1));

    puts("cartfiles names ok");
}

static void testOperations(void)
{
    CartFile files[CARTFILES_MAX];
    const size_t limit = sizeof Code - 1;

    // add: after the last file, in the comment of the file before (data: main's)
    assert(cartfiles_add(Code, limit, Lua, "player.lua", "p = 1"));
    s32 count = cartfiles_list(Code, Lua, files, CARTFILES_MAX);
    assert(count == 5 && strcmp(files[4].name, "player.lua") == 0);
    assert(strstr(Code, "1,2,3\n-- @@@ file: player.lua\np = 1\n"));
    assert(!cartfiles_add(Code, limit, Lua, "player.lua", ""));

    // rename keeps the comment and the text
    assert(cartfiles_rename(Code, limit, Lua, 4, "hero.lua"));
    assert(strstr(Code, "-- @@@ file: hero.lua\np = 1\n") && !strstr(Code, "player.lua"));
    assert(!cartfiles_rename(Code, limit, Lua, 0, "x.lua")); // the main file has no name to change
    assert(!cartfiles_rename(Code, limit, Lua, 4, "fx.js"));

    // duplicate
    assert(cartfiles_duplicate(Code, limit, Lua, 1, "boss.lua"));
    count = cartfiles_list(Code, Lua, files, CARTFILES_MAX);
    assert(count == 6 && strcmp(files[5].name, "boss.lua") == 0);
    assert(strncmp(Code + files[5].start, "return {}\n", 10) == 0);

    // replace, with the line break a following file line needs
    assert(cartfiles_replace(Code, limit, Lua, 1, "return {hp = 3}"));
    cartfiles_list(Code, Lua, files, CARTFILES_MAX);
    assert(strncmp(Code + files[1].start, "return {hp = 3}\n// @@@ file: fx.js", 34) == 0);
    assert(cartfiles_replace(Code, limit, Lua, 0, "-- script: lua\ny = 2\n"));
    assert(strncmp(Code, "-- script: lua\ny = 2\n-- @@@ file: enemy.lua", 43) == 0);

    // remove takes the file line and the text
    assert(cartfiles_remove(Code, Lua, 2));
    assert(!strstr(Code, "fx.js") && !strstr(Code, "function f"));
    assert(!cartfiles_remove(Code, Lua, 0));
    count = cartfiles_list(Code, Lua, files, CARTFILES_MAX);
    assert(count == 5);

    puts("cartfiles operations ok");
}

// Nothing goes past the limit, and a refused change changes nothing.
static void testLimit(void)
{
    char before[sizeof Code];
    snprintf(before, sizeof before, "%s", Code);

    const size_t limit = strlen(Code) + 20;

    assert(!cartfiles_add(Code, limit, Lua, "big.lua", "0123456789012345678901234567890123456789"));
    assert(!cartfiles_replace(Code, limit, Lua, 1, "0123456789012345678901234567890123456789"));
    assert(!cartfiles_duplicate(Code, limit, Lua, 0, "copy.lua"));
    assert(strcmp(Code, before) == 0);

    assert(cartfiles_add(Code, limit + 40, Lua, "ok.lua", "x"));

    puts("cartfiles limit ok");
}

int main(void)
{
    testList();
    testNames();
    testOperations();
    testLimit();

    puts("cartfiles tests passed");
    return 0;
}
