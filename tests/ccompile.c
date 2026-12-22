/* C in a cart: the files the compiler gets, what a source may not include,
 * the hash a module carries, and, where the PC has clang with the wasm32
 * target, a cart compiled and run, alone and required from Lua.
 *
 * Target ccompile-test in cmake/tests.cmake; `ctest -R ccompile` runs it.
 */
#include "studio/ccompile.h"
#include "core/core.h"
#include "script.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const tic_script* scriptNamed(const char* name)
{
    for(const tic_script** it = tic_scripts(); *it; it++)
        if(strcmp((*it)->name, name) == 0)
            return *it;

    return NULL;
}

static char Trace[4096];
static char Error[4096];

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

static void testSources(const tic_script* c)
{
    const char* code =
        "// script: c\n"
        "#include \"tic80.h\"\n"
        "// @@@ file: util.h\n"
        "int add(int a, int b);\n"
        "// @@@ file: levels.txt\n"
        "1,2\n"
        "// @@@ file: util.c\n"
        "int add(int a, int b) { return a + b; }\n";

    CSource sources[CCOMPILE_FILES];
    const s32 count = ccompile_sources(code, c, sources, CCOMPILE_FILES);

    assert(count == 3);
    assert(strcmp(sources[0].name, "main.c") == 0 && !sources[0].header && sources[0].firstLine == 0);
    assert(strcmp(sources[1].name, "util.h") == 0 && sources[1].header && sources[1].firstLine == 3);
    assert(strcmp(sources[2].name, "util.c") == 0 && !sources[2].header && sources[2].firstLine == 7);

    // a Lua cart has C only in its .c files
    const tic_script* lua = scriptNamed("lua");
    assert(ccompile_sources("-- script: lua\n-- @@@ file: a.c\nint x;\n", lua, sources, CCOMPILE_FILES) == 1);
    assert(ccompile_sources("-- script: lua\nx = 1\n", lua, sources, CCOMPILE_FILES) == 0);

    // an official player runs C as the wasm module the cart carries
    const char* reason = NULL;
    char* flat = tic_core_flatten("// title:  Hi\n  // script: c\nint x;\n// @@@ file: util.h\nint y;\n", c, &reason);
    assert(flat && !reason);
    assert(strcmp(flat, "-- title:  Hi\n-- script: wasm\n") == 0);
    free(flat);

    assert(!tic_core_flatten("// script: c\nint x;\n// @@@ file: a.txt\n1\n", c, &reason) && reason);

    puts("ccompile sources ok");
}

// The error of a cart's one C file, NULL for none.
static const char* checkOne(const char* text)
{
    static char error[256];
    CSource sources[2] = {
        {.name = "main.c", .text = text, .size = (s32)strlen(text), .firstLine = 0},
        {.name = "util.h", .text = "", .size = 0, .firstLine = 9, .header = true},
    };

    return ccompile_check(sources, 2, error, sizeof error);
}

static void testCheck(void)
{
    assert(!checkOne("#include \"tic80.h\"\n#include <stdint.h>\n#include \"util.h\"\nint x = '\"';\n"));
    assert(!checkOne("#pragma once\n#pragma GCC diagnostic ignored \"-Wall\"\n// #include \"/etc/passwd\"\n/* #include <stdio.h> */\n"));
    assert(!checkOne("const char* s = \"#include </etc/passwd>\";\n"));

    static const char* const Refused[] =
        {
            "#include \"/etc/passwd\"\n",
            "#include \"../x.h\"\n",
            "#include <stdio.h>\n",
            "#define P \"/etc/passwd\"\n#include P\n",
            "#include_next <stdint.h>\n",
            "#embed \"/etc/passwd\"\n",
            "#import \"x.h\"\n",
            "#/**/include \"/etc/passwd\"\n",
            "#/*\n*/include \"/etc/passwd\"\n",
            "#inc\\\nlude \"/etc/passwd\"\n",
            "%:include \"/etc/passwd\"\n",
            "  #  include <util.h>\n",
            "#if __has_include(\"/etc/passwd\")\n#endif\n",
            "_Pragma(\"GCC dependency \\\"/etc/passwd\\\"\")\n",
            "#pragma GCC dependency \"/etc/passwd\"\n",
            "#include \"tic80.h\" junk\n",
        };

    for(size_t i = 0; i < sizeof Refused / sizeof Refused[0]; i++)
    {
        const char* error = checkOne(Refused[i]);

        if(!error)
        {
            fprintf(stderr, "not refused: %s\n", Refused[i]);
            assert(false);
        }
    }

    // the error names the cart's line
    const char* error = checkOne("int a;\nint b;\n#include \"/x\"\n");
    assert(strncmp(error, "cart:3:", 7) == 0);

    error = checkOne("int a; /*\n\n*/ int b;\n#include \"/x\"\n");
    assert(strncmp(error, "cart:4:", 7) == 0);

    // no file outside the compiler's folder
    CSource bad = {.name = "../x.c", .text = "", .size = 0};
    char text[256];
    assert(ccompile_check(&bad, 1, text, sizeof text));

    puts("ccompile check ok");
}

static void testHash(void)
{
    static u8 module[256] = {0, 'a', 's', 'm', 1, 0, 0, 0};
    assert(ccompile_module_hash(module, 8) == 0);

    const s32 size = ccompile_add_hash(module, 8, sizeof module, 0x1122334455667788ull);
    assert(size > 8);
    assert(ccompile_module_hash(module, size) == 0x1122334455667788ull);
    assert(!ccompile_add_hash(module, size, size + 4, 1));
    assert(ccompile_module_hash((const u8*)"garbage!", 8) == 0);

    CSource a = {.name = "main.c", .text = "int x;", .size = 6};
    CSource b = a;
    b.text = "int y;";
    assert(ccompile_hash(&a, 1) != ccompile_hash(&b, 1));
    assert(ccompile_hash(&a, 1) == ccompile_hash(&a, 1));

    puts("ccompile hash ok");
}

static void run(tic_mem* tic, s32 frames)
{
    static tic_tick_data data = {
        .error = onError,
        .trace = onTrace,
        .counter = onCounter,
        .freq = onFreq,
    };

    Trace[0] = Error[0] = '\0';
    tic_api_reset(tic);

    for(s32 i = 0; i < frames && !*Error; i++)
        tic_core_tick(tic, &data);
}

static void compileAndRun(tic_mem* tic, const char* code, const char* trace)
{
    memset(&tic->cart, 0, sizeof tic->cart);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s", code);

    const tic_script* main = tic_get_script(tic);
    assert(ccompile_needed(&tic->cart, main));

    static char output[16384];

    if(!ccompile_run(&tic->cart, main, output, sizeof output))
    {
        fprintf(stderr, "compile failed:\n%s\n", output);
        assert(false);
    }

    assert(tic->cart.binary.size > 0);
    assert(!ccompile_needed(&tic->cart, main));

    run(tic, 2);

    if(*Error || strcmp(Trace, trace) != 0)
    {
        fprintf(stderr, "error: %s\ntrace:\n%s\nexpected:\n%s\n", Error, Trace, trace);
        assert(false);
    }
}

static void testCompile(tic_mem* tic)
{
    if(!ccompile_available())
    {
        puts("ccompile compile skipped: no clang with the wasm32 target");
        return;
    }

    // C alone, its files compiled together, a header of the cart
    compileAndRun(tic,
                  "// script: c\n"
                  "#include \"tic80.h\"\n"
                  "#include \"util.h\"\n"
                  "WASM_EXPORT(\"BOOT\") void BOOT(void)\n"
                  "{\n"
                  "    char text[16];\n"
                  "    itoa10(add(40, 2), text);\n"
                  "    trace(text, 15);\n"
                  "    trace(sinf(PI / 2) > 0.999f && cosf(0) > 0.999f && sqrtf(16) == 4 ? \"math\" : \"no math\", 15);\n"
                  "}\n"
                  "WASM_EXPORT(\"TIC\") void TIC(void) { cls(3); }\n"
                  "// @@@ file: util.h\n"
                  "int add(int a, int b);\n"
                  "// @@@ file: util.c\n"
                  "int add(int a, int b) { return a + b; }\n",
                  "42\nmath\n");

    // a C file called from Lua
    compileAndRun(tic,
                  "-- script: lua\n"
                  "local physics = require 'physics'\n"
                  "trace(physics.add(2, 3))\n"
                  "function TIC() end\n"
                  "-- @@@ file: physics.c\n"
                  "#include \"tic80.h\"\n"
                  "WASM_EXPORT(\"add\") int add(int a, int b) { return a + b; }\n",
                  "5\n");

    // the vVPU: positions += velocity * 0.5, its own RAM, read back
    compileAndRun(tic,
                  "// script: c\n"
                  "#include \"tic80.h\"\n"
                  "static void show(float x) { char t[16]; itoa10((int32_t)(x * 10), t); trace(t, 15); }\n"
                  "WASM_EXPORT(\"BOOT\") void BOOT(void)\n"
                  "{\n"
                  "    Vec pos = vec_new(3, 2), vel = vec_new(1, 2), len = vec_new(3, 1);\n"
                  "    const float start[6] = {0, 0, 10, 0, 0, 20};\n"
                  "    vec_write(pos, start);\n"
                  "    vec_set(vel, 0, 0, 3);\n"
                  "    vec_set(vel, 0, 1, 4);\n"
                  "    vec_madd(pos, vel, 0.5f);\n"
                  "    vec_op(VEC_SUB, pos, pos, pos);\n"
                  "    vec_write(pos, start);\n"
                  "    vec_op(VEC_ADD, pos, pos, vel);\n"
                  "    vec_length(len, vel);\n"
                  "    float out[6];\n"
                  "    vec_read(pos, out);\n"
                  "    show(out[2]); show(out[5]); show(vec_get(len, 2, 0));\n"
                  "    show(vec_count(pos)); show(vec_dim(pos)); show(vec_dim(12345));\n"
                  "    vec_free(len);\n"
                  "    vec_free(vel);\n"
                  "    vec_free(pos);\n"
                  "}\n"
                  "WASM_EXPORT(\"TIC\") void TIC(void) {}\n",
                  "130\n240\n50\n30\n20\n0\n");

    assert(((tic_core*)tic)->vpu.ram[0] == 0); // all freed: USED is 0

    // an index out of a batch stops the cart
    memset(&tic->cart, 0, sizeof tic->cart);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s",
             "// script: c\n"
             "#include \"tic80.h\"\n"
             "WASM_EXPORT(\"BOOT\") void BOOT(void) { Vec v = vec_new(2, 2); vec_set(v, 2, 0, 1); trace(\"past\", 15); }\n"
             "WASM_EXPORT(\"TIC\") void TIC(void) {}\n");

    {
        static char output[16384];
        assert(ccompile_run(&tic->cart, tic_get_script(tic), output, sizeof output));
        run(tic, 1);
        assert(strstr(Error, "vVPU") && !strstr(Trace, "past"));
    }

    // the compiler's error names the cart's line
    memset(&tic->cart, 0, sizeof tic->cart);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s",
             "// script: c\n"
             "int x;\n"
             "// @@@ file: bad.c\n"
             "int y = ;\n");

    static char output[16384];
    assert(!ccompile_run(&tic->cart, tic_get_script(tic), output, sizeof output));

    if(!strstr(output, "cart:4:"))
    {
        fprintf(stderr, "no cart line in:\n%s\n", output);
        assert(false);
    }

    assert(!strstr(output, "tic80-c-"));

    puts("ccompile compile ok");
}

int main(void)
{
    const tic_script* c = scriptNamed("c");
    assert(c);

    testSources(c);
    testCheck();
    testHash();

    tic_mem* tic = tic_core_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_RGBA8888);
    assert(tic);

    testCompile(tic);

    tic_core_close(tic);
    puts("ccompile tests passed");
    return 0;
}
