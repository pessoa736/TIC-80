/* TypeScript (src/api/ts.c): Sucrase takes the types out and the cart runs as
 * JavaScript. Covers what TypeScript adds, line numbers kept for errors, and
 * syntax errors placed on their line.
 * Also checks that templates/typescript/tic80.d.ts, the path it is given,
 * declares every function of the API.
 * Configure with -DBUILD_WITH_TS=ON -DBUILD_TESTS=ON; ctest -R ts-test runs it.
 */
#include "core/core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) && !defined(TIC_RUNTIME_STATIC)
__declspec(dllimport)
#endif
extern const tic_script EXPORT_SCRIPT(Ts);

static const tic_script* Ts = &EXPORT_SCRIPT(Ts);

static char Trace[1024];
static char Error[1024];

static void onTrace(void* data, const char* text, u8 color)
{
    (void)data;
    (void)color;
    strncat(Trace, text, sizeof Trace - strlen(Trace) - 2);
    strcat(Trace, "\n");
}

static void onError(void* data, const char* message)
{
    (void)data;

    if(!*Error)
        snprintf(Error, sizeof Error, "%s", message);
}

static u64 onCounter(void* data)
{
    (void)data;
    return 0;
}

static u64 onFreq(void* data)
{
    (void)data;
    return 1;
}

// Two frames: the code and BOOT, then TIC on each.
static void run(tic_mem* tic, const char* code)
{
    static tic_tick_data data = {
        .error = onError,
        .trace = onTrace,
        .counter = onCounter,
        .freq = onFreq,
    };

    Trace[0] = Error[0] = '\0';

    tic_api_reset(tic);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s", code);
    tic->cart.lang = 0;

    for(s32 i = 0; i < 2 && !*Error; i++)
        tic_core_tick(tic, &data);
}

static void expect(const char* trace)
{
    if(*Error || strcmp(Trace, trace) != 0)
    {
        fprintf(stderr, "error: %s\ntrace:\n%s\nexpected:\n%s\n", Error, Trace, trace);
        assert(false);
    }
}

static void testPick(tic_mem* tic)
{
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "// script: ts\n");
    tic->cart.lang = 0;
    assert(tic_get_script(tic) == Ts);

    puts("ts pick ok");
}

static void testTypes(tic_mem* tic)
{
    run(tic,
        "// script: ts\n"
        "type Vec = { x: number; y: number }\n"
        "interface Ent { pos: Vec; name?: string }\n"
        "enum Dir { Up, Down = 5, Left }\n"
        "const enum Layer { Bg = 1, Fg }\n"
        "declare function nothing(): void\n"
        "abstract class Base<T extends Ent = Ent> {\n"
        "  constructor(protected readonly item: T) {}\n"
        "  abstract describe(): string\n"
        "}\n"
        "class Hero extends Base {\n"
        "  describe(): string { return `${this.item.name ?? 'nobody'} at ${this.item.pos.x}` }\n"
        "}\n"
        "function sum(...values: number[]): number { return values.reduce((a, b) => a + b, 0) }\n"
        "const hero = new Hero({ pos: { x: 3, y: 4 } as Vec, name: 'tic' })\n"
        "trace(hero.describe())\n"
        "trace(Dir.Left + Layer.Fg)\n"
        "trace(Dir[5])\n"
        "trace(sum(1, 2, 3) satisfies number)\n"
        "let maybe: number | undefined = undefined\n"
        "trace(maybe!)\n"
        "function TIC(): void {}\n");
    expect("tic at 3\n8\nDown\n6\nundefined\n");

    puts("ts types ok");
}

static void testApi(tic_mem* tic)
{
    run(tic,
        "// script: ts\n"
        "function BOOT(): void { trace('boot') }\n"
        "function TIC(): void { cls(2); pix(10, 10, 7); trace(pix(10, 10)) }\n");
    expect("boot\n7\n7\n");

    puts("ts api ok");
}

// A runtime error and a syntax error both name the cart's line.
static void testErrorLines(tic_mem* tic)
{
    run(tic,
        "// script: ts\n"
        "interface A {\n"
        "  a: number\n"
        "}\n"
        "function boom(x: number): never {\n"
        "  throw new Error('boom ' + x)\n"
        "}\n"
        "function TIC(): void { boom(1) }\n");
    assert(strstr(Error, "boom 1"));
    assert(Ts->errorLine(tic, Error) == 6);

    run(tic,
        "// script: ts\n"
        "let a: number = 1\n"
        "\n"
        "let b: = 2\n"
        "function TIC(): void {}\n");
    assert(*Error);
    assert(Ts->errorLine(tic, Error) == 4);

    puts("ts error lines ok");
}

// A cart in plain JavaScript runs as TypeScript too.
static void testPlainJs(tic_mem* tic)
{
    run(tic,
        "// script: ts\n"
        "var t = 0\n"
        "function TIC() { t++; if (t == 1) trace('js ' + t) }\n");
    expect("js 1\n");

    puts("ts plain js ok");
}

// Every function of TIC_API_LIST has a "declare function <name>(" line.
static void testDeclarations(const char* path)
{
    FILE* file = fopen(path, "rb");
    assert(file);

    static char text[64 * 1024];
    const size_t size = fread(text, 1, sizeof text - 1, file);
    fclose(file);
    text[size] = '\0';

    s32 missing = 0;

#define API_FUNC_DEF(name, ...)                                         \
    {                                                                   \
        if(!strstr(text, "declare function " #name "("))                \
        {                                                               \
            fprintf(stderr, "tic80.d.ts does not declare " #name "\n"); \
            missing++;                                                  \
        }                                                               \
    }
    TIC_API_LIST(API_FUNC_DEF)
#undef API_FUNC_DEF

    assert(missing == 0);

    puts("ts declarations ok");
}

int main(int argc, char** argv)
{
    tic_mem* tic = tic_core_create(44100, TIC80_PIXEL_COLOR_RGBA8888);

    testPick(tic);
    testTypes(tic);
    testApi(tic);
    testErrorLines(tic);
    testPlainJs(tic);

    if(argc > 1)
        testDeclarations(argv[1]);

    tic_core_close(tic);

    puts("ts tests passed");
    return 0;
}
