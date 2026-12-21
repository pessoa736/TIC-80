/* The cart's git repository (src/studio/git.c): two places work on one cart
 * through a third repository, as a PC and a phone would through GitHub, on
 * local paths, without network. Changes to different rows of the same part
 * merge; changes to the same row stop the pull and name the file.
 * Configure with -DBUILD_GIT=ON -DBUILD_WITH_LUA=ON -DBUILD_TESTS=ON;
 * ctest -R git-test runs it. It leaves its repositories in git-test-<time>
 * under the folder it runs in.
 */
#include "studio/git.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern const tic_script EXPORT_SCRIPT(Lua);

static const tic_script* Lua = &EXPORT_SCRIPT(Lua);

static char Root[64];

static const char* place(const char* name)
{
    static char paths[4][128];
    static s32 next;

    char* path = paths[next++ % 4];
    snprintf(path, sizeof paths[0], "%s/%s", Root, name);
    return path;
}

static void check(bool done, const tic_git_result* result)
{
    if(!done)
        fprintf(stderr, "git: %s\n", result->error);

    assert(done);
}

static void fill(tic_cartridge* cart)
{
    memset(cart, 0, sizeof *cart);
    snprintf(cart->code.data, sizeof cart->code.data, "%s",
             "-- script: lua\n"
             "function TIC() cls(0) end\n"
             "-- @@@ file: enemy.lua\n"
             "return {hp = 3}\n");

    memset(cart->banks[0].tiles.data[0].data, 0x11, sizeof(tic_tile));
}

static void tile(tic_cartridge* cart, s32 index, u8 value)
{
    memset(cart->banks[0].tiles.data[index].data, value, sizeof(tic_tile));
}

static u8 tileOf(const tic_cartridge* cart, s32 index)
{
    return cart->banks[0].tiles.data[index].data[0];
}

int main(void)
{
    snprintf(Root, sizeof Root, "git-test-%ld", (long)time(NULL));

    static tic_cartridge cart, other, back;
    tic_git_result result;

    // the server, and A, the first place, which starts the project
    tic_git* server = tic_git_open(place("server.git"), &result);
    check(server != NULL, &result);
    tic_git_close(server);

    tic_git* a = tic_git_open(place("a.git"), &result);
    check(a != NULL, &result);

    // https:// only, unless a test asks for a path
    assert(!tic_git_remote(a, "http://example.com/x.git", false, &result) && strstr(result.error, "https"));
    assert(!tic_git_remote(a, place("server.git"), false, &result));
    check(tic_git_remote(a, place("server.git"), true, &result), &result);

    // a commit needs an author
    fill(&cart);
    assert(!tic_git_commit(a, &cart, Lua, "start", "", "", &result));

    check(tic_git_commit(a, &cart, Lua, "start", "Davi", "davi@example.com", &result), &result);
    check(tic_git_commit(a, &cart, Lua, "again", "Davi", "davi@example.com", &result), &result);
    assert(result.unchanged);
    check(tic_git_push(a, NULL, &result), &result);

    // B, the second place, clones it and gets the same cart
    tic_git* b = tic_git_clone(place("server.git"), place("b.git"), NULL, true, &result);
    check(b != NULL, &result);
    check(tic_git_load(b, &back, Lua, &result), &result);
    assert(strcmp(back.code.data, cart.code.data) == 0);
    assert(memcmp(&back.banks, &cart.banks, sizeof cart.banks) == 0);
    puts("git clone ok");

    // B changes tile 1 and pushes; A changes tile 3, the row two lines away,
    // and pulls: a merge with both
    other = back;
    tile(&other, 1, 0x22);
    check(tic_git_commit(b, &other, Lua, "tile 1", "Phone", "phone@example.com", &result), &result);
    check(tic_git_push(b, NULL, &result), &result);

    tile(&cart, 2, 0x33);
    check(tic_git_commit(a, &cart, Lua, "tile 2", "Davi", "davi@example.com", &result), &result);
    check(tic_git_pull(a, NULL, "Davi", "davi@example.com", &result), &result);
    assert(!result.unchanged && result.conflicts == 0);

    check(tic_git_load(a, &back, Lua, &result), &result);
    assert(tileOf(&back, 0) == 0x11 && tileOf(&back, 1) == 0x22 && tileOf(&back, 2) == 0x33);
    check(tic_git_push(a, NULL, &result), &result);
    puts("git merge ok");

    // B pulls: a fast-forward to the merge
    check(tic_git_pull(b, NULL, "Phone", "phone@example.com", &result), &result);
    check(tic_git_load(b, &other, Lua, &result), &result);
    assert(memcmp(&other.banks, &back.banks, sizeof back.banks) == 0);

    check(tic_git_pull(b, NULL, "Phone", "phone@example.com", &result), &result);
    assert(result.unchanged);
    puts("git fast-forward ok");

    // both change tile 1: the pull stops, names the file, and leaves main
    tile(&other, 1, 0x44);
    check(tic_git_commit(b, &other, Lua, "tile 1 again", "Phone", "phone@example.com", &result), &result);
    check(tic_git_push(b, NULL, &result), &result);

    cart = back;
    tile(&cart, 1, 0x55);
    check(tic_git_commit(a, &cart, Lua, "tile 1 here", "Davi", "davi@example.com", &result), &result);
    assert(!tic_git_pull(a, NULL, "Davi", "davi@example.com", &result));
    assert(result.conflicts == 1 && strcmp(result.conflict[0], "assets/tiles.txt") == 0);

    check(tic_git_load(a, &back, Lua, &result), &result);
    assert(tileOf(&back, 1) == 0x55);
    puts("git conflict ok");

    tic_git_close(b);
    tic_git_close(a);

    puts("git tests passed");
    return 0;
}
