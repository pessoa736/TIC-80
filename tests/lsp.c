/* The language server client links with nothing of the studio: this file builds
 * lsp.c alone and drives it as the editor does, a request and a later look at
 * what came back. The server is lsp_fake_server.c, whose path the build gives
 * as LSP_FAKE_SERVER.
 *
 * Target lsp-test in cmake/tests.cmake.
 */
#include "studio/lsp.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
static void nap(void)
{
    Sleep(20);
}
#else
#include <unistd.h>
static void nap(void)
{
    usleep(20 * 1000);
}
#endif

// --- The tests ----------------------------------------------------------------

static bool waitFor(Lsp* lsp, bool (*done)(const TypeckResult*), TypeckResult* out)
{
    for(s32 i = 0; i < 1500; i++)
    {
        lsp_take(lsp, out);

        if(done(out))
            return true;

        nap();
    }

    return false;
}

static bool hasTwo(const TypeckResult* r)
{
    return r->state == TypeckIdle && r->count == 2;
}

static bool hasNone(const TypeckResult* r)
{
    return r->state == TypeckIdle && r->count == 0 && r->generation > 1;
}

static bool hasOne(const TypeckResult* r)
{
    return r->state == TypeckIdle && r->count == 1;
}

static bool failed(const TypeckResult* r)
{
    return r->state == TypeckFailed;
}

static void testSupport(void)
{
    char path[TYPECK_PATH];
    assert(!lsp_find("/no/such/folder", path, sizeof path) || getenv("TIC80_LUALS") || getenv("PATH"));
    assert(lsp_supported());
    printf("lsp find ok\n");
}

static void testServer(void)
{
    Lsp* lsp = lsp_new(LSP_FAKE_SERVER, NULL, "lua");
    assert(lsp);

    TypeckResult r;
    lsp_take(lsp, &r);
    assert(r.state == TypeckOff && r.count == 0);

    // two files, a problem in each; a quote and a newline in the text travel whole
    const TypeckFile two[] = {
        {"main.lua", "local a = \"q\"\nBAD line\nok\n"},
        {"util.lua", "WARN\nfine\n"},
    };
    lsp_request(lsp, two, 2, NULL);
    assert(waitFor(lsp, hasTwo, &r));

    bool main = false, util = false;

    for(s32 i = 0; i < r.count; i++)
    {
        const TypeckProblem* p = &r.problems[i];

        if(!strcmp(p->file, "main.lua"))
            main = p->line == 2 && p->column == 1 && p->error && strstr(p->message, "bad");

        if(!strcmp(p->file, "util.lua"))
            util = p->line == 1 && p->column == 1 && !p->error;
    }

    assert(main && util);
    printf("lsp problems ok\n");

    // an edit goes whole; the old problem is gone, a new one is there
    const TypeckFile edit[] = {
        {"main.lua", "local a = 1\nok\nBAD again\n"},
        {"util.lua", "WARN\nfine\n"},
    };
    lsp_request(lsp, edit, 2, NULL);

    for(s32 i = 0; i < 1500; i++)
    {
        lsp_take(lsp, &r);

        if(r.count == 2 && r.problems[0].line == 3)
            break;

        nap();
    }

    assert(r.count == 2);

    bool moved = false;

    for(s32 i = 0; i < r.count; i++)
        moved |= !strcmp(r.problems[i].file, "main.lua") && r.problems[i].line == 3;

    assert(moved);
    printf("lsp change ok\n");

    // a file that is not in the request any more is closed, and its problems go
    const TypeckFile one[] = {{"main.lua", "fine\n"}};
    lsp_request(lsp, one, 1, NULL);
    assert(waitFor(lsp, hasNone, &r));
    printf("lsp close ok\n");

    // a hint is shown as a warning when the cart asks for the unused names
    const TypeckFile unused[] = {{"main.lua", "UNUSED local\n"}};
    lsp_request(lsp, unused, 1, NULL);

    for(s32 i = 0; i < 100; i++)
    {
        nap();
        lsp_take(lsp, &r);
    }

    assert(r.count == 0);

    lsp_request(lsp, unused, 1, "implicit-any=off, unused=warn");
    const TypeckFile changed[] = {{"main.lua", "UNUSED local again\n"}};
    lsp_request(lsp, changed, 1, "implicit-any=off, unused=warn");
    assert(waitFor(lsp, hasOne, &r));
    assert(!r.problems[0].error);

    lsp_request(lsp, (const TypeckFile[]){{"main.lua", "UNUSED once more\n"}}, 1, "unused=error");
    for(s32 i = 0; i < 1500; i++)
    {
        lsp_take(lsp, &r);

        if(r.count == 1 && r.problems[0].error)
            break;

        nap();
    }

    assert(r.count == 1 && r.problems[0].error);
    printf("lsp levels ok\n");

    // closing does not wait for anything
    lsp_free(lsp);
    printf("lsp free ok\n");
}

static void testMissing(void)
{
    Lsp* lsp = lsp_new("/no/such/place/lua-language-server", NULL, "lua");
    assert(lsp);

    const TypeckFile files[] = {{"main.lua", "x = 1\n"}};
    lsp_request(lsp, files, 1, NULL);

    TypeckResult r;
    assert(waitFor(lsp, failed, &r));
    assert(r.failure[0]);

    lsp_free(lsp);
    printf("lsp missing ok\n");
}

int main(void)
{
    testSupport();
    testServer();
    testMissing();
    printf("lsp ok\n");
    return 0;
}
