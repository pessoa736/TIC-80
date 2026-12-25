/* The type checker links with QuickJS and nothing of the studio: this file
 * builds typecheck.c alone and drives it as the editor does, a request and a
 * later look at the answer.
 *
 * It needs the TypeScript compiler, which is not in the repository: set
 * TIC80_TYPESCRIPT to the typescript.js of an installed `typescript`
 * (node_modules/typescript/lib/typescript.js). Without it the checks that need
 * the compiler are skipped, and it says so.
 *
 * Target typecheck-test in cmake/tests.cmake.
 */
#include "studio/typecheck.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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

static double now(void)
{
    return (double)clock() / CLOCKS_PER_SEC;
}

// Waits for the answer to the request just made: the generation moves on.
static bool answer(Typeck* tc, u32 before, TypeckResult* out)
{
    for(s32 i = 0; i < 3000; i++)
    {
        typeck_take(tc, out);

        if(out->generation != before && out->state != TypeckWorking)
            return true;

        nap();
    }

    return false;
}

static const TypeckProblem* problemOn(const TypeckResult* r, const char* file, s32 line)
{
    for(s32 i = 0; i < r->count; i++)
        if(!strcmp(r->problems[i].file, file) && r->problems[i].line == line)
            return &r->problems[i];

    return NULL;
}

static void testMissing(void)
{
    Typeck* tc = typeck_new("/no/such/place/typescript.js");

    if(!typeck_supported())
    {
        assert(!tc);
        printf("typecheck: this build has no checker\n");
        return;
    }

    assert(tc);

    TypeckResult r;
    typeck_take(tc, &r);
    assert(r.state == TypeckMissing);

    const TypeckFile files[] = {{"main.ts", "let a: number = 1;"}};
    typeck_request(tc, files, 1);
    typeck_take(tc, &r);
    assert(r.state == TypeckMissing && r.count == 0);

    typeck_free(tc);
    printf("typecheck missing ok\n");
}

static void testFind(void)
{
    char path[TYPECK_PATH];

    // a folder with nothing in it
    assert(!typeck_find("/no/such/folder", path, sizeof path) || getenv("TIC80_TYPESCRIPT"));

    if(!getenv("TIC80_TYPESCRIPT"))
        assert(strstr(path, "/no/such/folder/typescript/typescript.js"));

    printf("typecheck find ok\n");
}

static void testChecks(const char* compiler)
{
    Typeck* tc = typeck_new(compiler);
    assert(tc);

    TypeckResult r;
    typeck_take(tc, &r);
    assert(r.state == TypeckOff || r.state == TypeckIdle);

    // errors where they are, the API known, an unknown name not
    const char* bad =
        "const x: number = \"a\";\n"
        "spr(1, 2, 3);\n"
        "let y = unknownName;\n"
        "function TIC() { cls(0); print('hi', 1, 2) }\n";

    u32 before = r.generation;
    double start = now();
    const TypeckFile one[] = {{"main.ts", bad}};
    typeck_request(tc, one, 1);
    assert(answer(tc, before, &r));
    printf("typecheck first check %.2f s\n", now() - start);
    assert(r.state == TypeckIdle);

    const TypeckProblem* p = problemOn(&r, "main.ts", 1);
    assert(p && p->error && p->column == 7 && strstr(p->message, "not assignable"));

    p = problemOn(&r, "main.ts", 3);
    assert(p && p->error && strstr(p->message, "unknownName"));

    assert(!problemOn(&r, "main.ts", 2));
    assert(!problemOn(&r, "main.ts", 4));
    assert(r.count == 2);
    printf("typecheck errors ok\n");

    // a clean cart, checked again on the program kept from the last one
    before = r.generation;
    start = now();
    const TypeckFile clean[] = {{"main.ts", "let n: number = 1;\nfunction TIC() { n += 1; spr(n, 0, 0) }\n"}};
    typeck_request(tc, clean, 1);
    assert(answer(tc, before, &r));
    printf("typecheck second check %.2f s\n", now() - start);
    assert(r.state == TypeckIdle && r.count == 0);
    printf("typecheck clean ok\n");

    // two files of one cart see each other's names
    before = r.generation;
    const TypeckFile two[] = {
        {"main.ts", "function TIC() { double(\"x\") }\n"},
        {"util.ts", "function double(n: number): number { return n * 2 }\n"},
    };
    typeck_request(tc, two, 2);
    assert(answer(tc, before, &r));
    p = problemOn(&r, "main.ts", 1);
    assert(p && p->error && strstr(p->message, "string"));
    assert(!problemOn(&r, "util.ts", 1));
    printf("typecheck files ok\n");

    // a syntax error
    before = r.generation;
    const TypeckFile syntax[] = {{"main.ts", "function TIC( {\n"}};
    typeck_request(tc, syntax, 1);
    assert(answer(tc, before, &r));
    assert(r.count > 0 && r.problems[0].error);
    printf("typecheck syntax ok\n");

    // the latest request wins over one still waiting
    before = r.generation;
    typeck_request(tc, one, 1);
    typeck_request(tc, clean, 1);
    assert(answer(tc, before, &r));

    for(s32 i = 0; i < 100 && r.count; i++)
    {
        nap();
        typeck_take(tc, &r);
    }

    assert(r.count == 0);
    printf("typecheck latest ok\n");

    // closing in the middle of a check does not wait for it
    typeck_request(tc, one, 1);
    start = now();
    typeck_free(tc);
    assert(now() - start < 1.0);
    printf("typecheck free ok\n");
}

int main(void)
{
    testMissing();
    testFind();

    const char* compiler = getenv("TIC80_TYPESCRIPT");

    if(!typeck_supported())
        return 0;

    if(!compiler || !*compiler)
    {
        printf("typecheck: TIC80_TYPESCRIPT is not set, the checks that need the compiler are skipped\n");
        return 0;
    }

    testChecks(compiler);
    printf("typecheck ok\n");
    return 0;
}
