/* Several files in one cart (core/vms.c): a "@@@ file: name.ext" comment line
 * starts each one. require gives a file in the caller's language as a module of
 * its VM, and one in another language through the bridge, in a VM of its own.
 * Configure with -DBUILD_WITH_LUA=ON -DBUILD_WITH_LUA55=ON -DBUILD_WITH_JS=ON
 * -DBUILD_TESTS=ON; ctest -R multi-test runs it.
 */
#include "core/core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) && !defined(TIC_RUNTIME_STATIC)
__declspec(dllimport)
#endif
extern const tic_script EXPORT_SCRIPT(Lua);

#if defined(_WIN32) && !defined(TIC_RUNTIME_STATIC)
__declspec(dllimport)
#endif
extern const tic_script EXPORT_SCRIPT(Lua55);

#if defined(_WIN32) && !defined(TIC_RUNTIME_STATIC)
__declspec(dllimport)
#endif
extern const tic_script EXPORT_SCRIPT(Js);

static const tic_script* Lua53 = &EXPORT_SCRIPT(Lua);
static const tic_script* Lua55 = &EXPORT_SCRIPT(Lua55);
static const tic_script* Js = &EXPORT_SCRIPT(Js);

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

    // the first error is the one that stopped the cart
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

// Two frames of a cart: BOOT and the main file's code, then TIC.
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

static void testFileLine(void)
{
    s32 size = 0;

    assert(tic_script_file_line("-- @@@ file: util.lua", &size) && size == 8);
    assert(tic_script_file_line("// @@@ file: lib.js\n", &size) && size == 6);
    assert(tic_script_file_line("--@@@file:a.lua", &size) && size == 5);
    assert(tic_script_file_line("  # @@@ file: x.py", &size) && size == 4);

    // a bookmark is not a file, and the line has to be a comment
    assert(!tic_script_file_line("-- @@@ bookmark", &size));
    assert(!tic_script_file_line("@@@ file: a.lua", &size));
    assert(!tic_script_file_line("x = 1 -- @@@ file: a.lua", &size));
    assert(!tic_script_file_line("-- @@@ file:", &size));

    puts("file line ok");
}

// A version line names the version of its own file: one in another file does
// not move the main one, and a file without one follows the main file.
static void testPick(tic_mem* tic)
{
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s",
             "-- script: lua\n"
             "-- @@@ file: new.lua\n"
             "-- lua: 5.5\n");
    tic->cart.lang = 0;
    assert(tic_get_script(tic) == Lua53);

    assert(tic_script_for_file("a.lua", 5, Lua53, "\n") == Lua53);
    assert(tic_script_for_file("a.lua", 5, Lua55, "\n") == Lua55);
    assert(tic_script_for_file("a.lua", 5, Js, "\n") == Lua53);
    assert(tic_script_for_file("a.lua", 5, Js, "\n-- lua: 5.5\n") == Lua55);
    assert(tic_script_for_file("a.lua", 5, Lua55, "\n-- lua: 5.3\n") == Lua53);
    assert(tic_script_for_file("a.js", 4, Lua53, "\n") == Js);
    assert(tic_script_for_file("a", 1, Lua53, "\n") == Lua53);
    assert(tic_script_for_file("a.nope", 6, Lua53, "\n") == Lua53);

    puts("multi pick ok");
}

static void testModules(tic_mem* tic)
{
    run(tic,
        "-- script: lua\n"
        "local m = require 'util'\n"
        "trace(m.double(21))\n"
        "trace(require('util') == m)\n"
        "function TIC() end\n"
        "-- @@@ file: util.lua\n"
        "local M = {}\n"
        "function M.double(x) return x * 2 end\n"
        "return M\n");
    expect("42\ntrue\n");

    puts("lua modules ok");
}

static void testLuaToJs(tic_mem* tic)
{
    run(tic,
        "-- script: lua\n"
        "local js = require 'lib'\n"
        "trace(js.add(2, 3))\n"
        "trace(js.add(0.5, 1))\n"
        "trace(js.greet('tic'))\n"
        "trace(js.isBig(10))\n"
        "trace(js.nothing())\n"
        "trace(require('lib') == js)\n"
        "function TIC() end\n"
        "// @@@ file: lib.js\n"
        "const fmt = require('fmt')\n"
        "function add(a, b) { return a + b }\n"
        "function greet(name) { return fmt.hello(name) }\n"
        "function isBig(n) { return n > 5 }\n"
        "function nothing() {}\n"
        "// @@@ file: fmt.js\n"
        "module.exports.hello = (n) => 'hello ' + n\n");
    expect("5\n1.5\nhello tic\ntrue\nnil\ntrue\n");

    puts("lua to js ok");
}

static void testJsToLua(tic_mem* tic)
{
    run(tic,
        "// script: js\n"
        "const lua = require('mathlib')\n"
        "const fmt = require('fmt')\n"
        "trace(lua.square(7))\n"
        "trace(lua.name())\n"
        "trace(fmt.hello('js'))\n"
        "function TIC() {}\n"
        "// @@@ file: mathlib.lua\n"
        "function square(x) return x * x end\n"
        "function name() return _VERSION end\n"
        "// @@@ file: fmt.js\n"
        "exports.hello = (n) => 'hi ' + n\n");
    expect("49\nLua 5.3\nhi js\n");

    puts("js to lua ok");
}

// Lua 5.3 and 5.5 in one cart, each in its own VM.
static void testTwoLuas(tic_mem* tic)
{
    run(tic,
        "-- script: lua\n"
        "local new = require 'new'\n"
        "trace(_VERSION)\n"
        "trace(new.version())\n"
        "trace(new.helper())\n"
        "function TIC() end\n"
        "-- @@@ file: new.lua\n"
        "-- lua: 5.5\n"
        "local h = require 'helper'\n"
        "function version() return _VERSION end\n"
        "function helper() return h.v() end\n"
        "-- @@@ file: helper.lua\n"
        "-- lua: 5.5\n"
        "return {v = function() return 'from ' .. _VERSION end}\n");
    expect("Lua 5.3\nLua 5.5\nfrom Lua 5.5\n");

    puts("two luas ok");
}

// An error names the cart's line, whatever file it is in.
static void testErrorLines(tic_mem* tic)
{
    run(tic,
        "-- script: lua\n"
        "local m = require 'bad'\n"
        "function TIC() m.boom() end\n"
        "-- @@@ file: bad.lua\n"
        "local M = {}\n"
        "function M.boom()\n"
        "  error('boom')\n"
        "end\n"
        "return M\n");
    assert(strstr(Error, "boom"));
    assert(Lua53->errorLine(tic, Error) == 7);

    run(tic,
        "-- script: lua\n"
        "local new = require 'new'\n"
        "function TIC() new.fail() end\n"
        "-- @@@ file: new.lua\n"
        "-- lua: 5.5\n"
        "function fail()\n"
        "  error('deep')\n"
        "end\n");
    assert(strstr(Error, "deep"));
    assert(Lua53->errorLine(tic, Error) == 7);

    run(tic,
        "// script: js\n"
        "const m = require('bad')\n"
        "function TIC() { m.boom() }\n"
        "// @@@ file: bad.js\n"
        "exports.boom = function() {\n"
        "  throw new Error('js boom')\n"
        "}\n");
    assert(strstr(Error, "js boom"));
    assert(Js->errorLine(tic, Error) == 6);

    puts("error lines ok");
}

static void testBridgeErrors(tic_mem* tic)
{
    run(tic,
        "-- script: lua\n"
        "local js = require 'lib'\n"
        "function TIC() js.bad() end\n"
        "// @@@ file: lib.js\n"
        "function bad() { throw new Error('js broke') }\n");
    assert(strstr(Error, "js broke"));

    run(tic,
        "-- script: lua\n"
        "local js = require 'lib'\n"
        "function TIC() js.missing() end\n"
        "// @@@ file: lib.js\n"
        "function here() {}\n");
    assert(strstr(Error, "has no function 'missing'"));

    run(tic,
        "// script: js\n"
        "const lua = require('lib')\n"
        "function TIC() { lua.fail() }\n"
        "-- @@@ file: lib.lua\n"
        "function fail() error('lua broke') end\n");
    assert(strstr(Error, "lua broke"));

    run(tic,
        "-- script: lua\n"
        "require 'nothere'\n"
        "function TIC() end\n");
    assert(strstr(Error, "nothere"));

    puts("bridge errors ok");
}

#if defined(TIC_BUILD_WITH_TS)
// TypeScript files lose their types before they run, as modules too.
static void testTypescript(tic_mem* tic)
{
    run(tic,
        "-- script: lua\n"
        "local ts = require 'lib'\n"
        "trace(ts.area(3, 4))\n"
        "function TIC() end\n"
        "// @@@ file: lib.ts\n"
        "const shapes = require('shapes')\n"
        "function area(w: number, h: number): number { return new shapes.Rect(w, h).area() }\n"
        "// @@@ file: shapes.ts\n"
        "class Rect { constructor(private w: number, private h: number) {} area(): number { return this.w * this.h } }\n"
        "module.exports.Rect = Rect\n");
    expect("12\n");

    puts("typescript ok");
}
#endif

// Joined into one script, a cart runs the same without files (as on the
// official TIC-80): flatten, then run the result.
static void runFlat(tic_mem* tic, const char* code, const tic_script* main, const char* trace)
{
    const char* reason = NULL;
    char* flat = tic_core_flatten(code, main, &reason);

    if(!flat)
        fprintf(stderr, "not joined: %s\n", reason ? reason : "one file");

    assert(flat && !reason);
    assert(!strstr(flat, "@@@ file:"));

    run(tic, flat);
    expect(trace);

    free(flat);
}

static void testFlatten(tic_mem* tic)
{
    runFlat(tic,
            "-- title: flat\n"
            "-- script: lua\n"
            "local m = require 'util'\n"
            "trace(m.double(21))\n"
            "trace(require('util') == m)\n"
            "function TIC() end\n"
            "-- @@@ file: util.lua\n"
            "local M = {}\n"
            "local helper = require 'helper'\n"
            "function M.double(x) return helper.twice(x) end\n"
            "return M\n"
            "-- @@@ file: helper.lua\n"
            "return {twice = function(x) return x * 2 end}\n",
            Lua53, "42\ntrue\n");

    runFlat(tic,
            "// script: js\n"
            "const fmt = require('fmt')\n"
            "trace(fmt.hello('flat'))\n"
            "trace(require('fmt') === fmt)\n"
            "function TIC() {}\n"
            "// @@@ file: fmt.js\n"
            "const pre = require('pre')\n"
            "module.exports.hello = (n) => pre.word + ' ' + n\n"
            "// @@@ file: pre.js\n"
            "exports.word = 'hello'\n",
            Js, "hello flat\ntrue\n");

    // the header lines stay first, where the script line is looked for
    const char* reason = NULL;
    char* flat = tic_core_flatten("-- title: x\n-- script: lua\nprint(1)\n-- @@@ file: a.lua\nreturn 1\n", Lua53, &reason);
    assert(flat && strncmp(flat, "-- title: x\n-- script: lua\npackage.preload", 42) == 0);
    free(flat);

    // what an official TIC-80 could not run is not joined, and says why
    assert(!tic_core_flatten("-- script: lua\n", Lua53, &reason) && !reason);
    assert(!tic_core_flatten("-- script: lua\n-- @@@ file: a.js\n", Lua53, &reason) && reason);
    assert(!tic_core_flatten("-- script: lua\n-- @@@ file: a.lua\n-- lua: 5.5\n", Lua53, &reason) && reason);
    assert(!tic_core_flatten("-- lua: 5.5\n-- @@@ file: a.lua\n", Lua55, &reason) && reason);

    puts("flatten ok");
}

// require reaches the cart's files and package.preload, nothing on the disk,
// even with package.path pointed at a folder that has the module.
static void testNoDisk(tic_mem* tic)
{
    FILE* file = fopen("multi-test-disk.lua", "wb");
    assert(file);
    fputs("return 'from the disk'\n", file);
    fclose(file);

    run(tic,
        "-- script: lua\n"
        "package.path = './?.lua'\n"
        "trace(pcall(require, 'multi-test-disk'))\n"
        "trace(package.loadlib)\n"
        "package.preload.mine = function() return 'preloaded' end\n"
        "trace(require 'mine')\n"
        "function TIC() end\n");
    expect("false\nnil\npreloaded\n");

    run(tic,
        "-- lua: 5.5\n"
        "package.path = './?.lua'\n"
        "trace(pcall(require, 'multi-test-disk'))\n"
        "function TIC() end\n");
    expect("false\n");

    remove("multi-test-disk.lua");

    puts("no disk ok");
}

// A data file is in the cart but runs nowhere: require refuses it, and a
// cart with one is not joined for the official players.
static void testDataFiles(tic_mem* tic)
{
    run(tic,
        "-- script: lua\n"
        "trace(pcall(require, 'levels'))\n"
        "trace(select(2, pcall(require, 'levels')):match('data file') ~= nil)\n"
        "function TIC() end\n"
        "-- @@@ file: levels.txt\n"
        "this is not code {\n");
    expect("false\ntrue\n");

    const char* reason = NULL;
    assert(!tic_core_flatten("-- script: lua\n-- @@@ file: levels.txt\n1,2\n", Lua53, &reason) && reason);

    puts("data files ok");
}

// io reads the cart's own files and nothing else; os only tells the time.
static void testCartIo(tic_mem* tic, const char* version)
{
    char code[2048];
    snprintf(code, sizeof code,
             "-- script: lua\n"
             "%s"
             "local f = assert(io.open('levels.txt'))\n"
             "trace(io.type(f))\n"
             "trace(f:read('l'))\n"
             "trace(f:read('n') + f:read('n'))\n"
             "f:read('l')\n"
             "trace(f:read('a'))\n"
             "trace(tostring(f:read('l')))\n"
             "f:seek('set', 0)\n"
             "trace(f:read(4))\n"
             "f:close()\n"
             "trace(io.type(f))\n"
             "trace(select(2, pcall(f.read, f)):match('closed') ~= nil)\n"
             "local n = 0\n"
             "for line in io.lines('levels.txt') do n = n + 1 end\n"
             "trace(n)\n"
             "for a, b in io.lines('levels.txt', 'l', 'n') do trace(a .. b) break end\n"
             "trace(select(2, io.open('nope.txt')))\n"
             "trace(select(2, io.open('levels.txt', 'w')))\n"
             "trace((select(2, pcall(io.lines, 'nope.txt'))):match('no such') ~= nil)\n"
             "trace(io.open('main.lua'):read('l'))\n"
             "trace(io.open('util.lua'):read('l'))\n"
             "trace(io.write == nil and io.popen == nil and io.input == nil)\n"
             "trace(type(os.time()) .. type(os.clock()) .. type(os.date('%%Y')) .. type(os.difftime(2, 1)))\n"
             "trace(os.execute == nil and os.remove == nil and os.rename == nil and os.getenv == nil and os.exit == nil and os.tmpname == nil)\n"
             "function TIC() end\n"
             "-- @@@ file: levels.txt\n"
             "title\n"
             "3 4\n"
             "rest of it\n"
             "-- @@@ file: util.lua\n"
             "return 1\n",
             version);

    run(tic, code);
    expect("file\n"
           "title\n"
           "7\n"
           "rest of it\n\n"
           "nil\n"
           "titl\n"
           "closed file\n"
           "true\n"
           "3\n"
           "title3\n"
           "nope.txt: no such file in the cart\n"
           "levels.txt: the cart's files are read-only\n"
           "true\n"
           "-- script: lua\n"
           "return 1\n"
           "true\n"
           "numbernumberstringnumber\n"
           "true\n");

    printf("cart io %s ok\n", *version ? "5.5" : "5.3");
}

// The clock: a frame over its cycles makes the next ones skip TIC.
static void testClock(tic_mem* tic)
{
    static tic_tick_data data = {
        .error = onError,
        .trace = onTrace,
        .counter = onCounter,
        .freq = onFreq,
    };

    tic_core* core = (tic_core*)tic;

    assert(tic_core_clock_budget("3.58") == 59667);
    assert(tic_core_clock_budget("") == 0 && tic_core_clock_budget("fast") == 0 && tic_core_clock_budget("0") == 0);

    // a tenth of the default: about 6000 instructions a frame; TIC uses many
    // more on its first frame, then very few
    Trace[0] = Error[0] = '\0';
    tic_api_reset(tic);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s",
             "-- script: lua\n"
             "-- clock: 0.358\n"
             "n = 0\n"
             "function TIC()\n"
             "  n = n + 1\n"
             "  if n == 1 then local s = 0 for i = 1, 30000 do s = s + i end end\n"
             "end\n");
    tic->cart.lang = 0;

    for(s32 i = 0; i < 20 && !*Error; i++)
        tic_core_tick(tic, &data);

    assert(!*Error);
    assert(core->clock.budget == 5967);

    // the heavy frame took some frames after it
    const u64 skipped = core->clock.skipped;
    assert(skipped >= 5 && skipped <= 30);

    // without the line, nothing is skipped
    run(tic, "-- script: lua\nfunction TIC() local s = 0 for i = 1, 30000 do s = s + i end end\n");
    for(s32 i = 0; i < 5; i++)
        tic_core_tick(tic, &data);
    assert(core->clock.budget == 0 && core->clock.skipped == 0);

    // JS and TypeScript slow down at the same point
    static const char* const Scripts[] = {"js", "ts"};

    for(s32 k = 0; k < 2; k++)
    {
        char code[512];
        snprintf(code, sizeof code,
                 "// script: %s\n"
                 "// clock: 0.358\n"
                 "let n = 0;\n"
                 "function TIC() { n++; if(n == 1) { let s = 0; for(let i = 1; i <= 30000; i++) s += i; } }\n",
                 Scripts[k]);
        run(tic, code);

        for(s32 i = 0; i < 20 && !*Error; i++)
            tic_core_tick(tic, &data);

        assert(!*Error);
        assert(core->clock.budget == 5967);

        // within a few frames of Lua's
        const u64 js = core->clock.skipped;
        assert(js + 4 >= skipped && js <= skipped + 4);
        printf("clock %s ok (%u frames skipped)\n", Scripts[k], (unsigned)js);
    }

    // a language that counts no cycles runs free, and says so
    run(tic, "-- script: wasm\n-- clock: 3.58\n");
    assert(core->clock.budget == 0 && strstr(Trace, "runs free"));

    printf("clock ok (%u frames skipped)\n", (unsigned)skipped);
}

// JS and TypeScript read the cart's own files with readFile.
static void testJsReadFile(tic_mem* tic)
{
    static const char* const Scripts[] = {"js", "ts"};

    for(s32 k = 0; k < 2; k++)
    {
        char code[512];
        snprintf(code, sizeof code,
                 "// script: %s\n"
                 "trace(readFile('levels.txt').split('\\n')[1]);\n"
                 "trace(String(readFile('nope.txt')));\n"
                 "trace(readFile('main.%s').split('\\n')[0]);\n"
                 "function TIC() {}\n"
                 "// @@@ file: levels.txt\n"
                 "title\n"
                 "3,4\n",
                 Scripts[k], Scripts[k]);
        run(tic, code);
        char expected[128];
        snprintf(expected, sizeof expected, "3,4\nundefined\n// script: %s\n", Scripts[k]);
        expect(expected);
    }

    puts("js readFile ok");
}

// The vVPU in Lua: vec, batches, operators, methods, and the RAM it fills.
static void testLuaVec(tic_mem* tic, const char* version)
{
    char code[4096];
    snprintf(code, sizeof code,
             "-- script: lua\n"
             "%s"
             "local a, b = vec(1, 2), vec(3, 4)\n"
             "trace(tostring(a + b) .. ' ' .. tostring(a * 2) .. ' ' .. tostring(-a) .. ' ' .. tostring(b / b))\n"
             "trace((a + b).x .. ' ' .. (a + b).y .. ' ' .. #a .. ' ' .. a[2])\n"
             "a.x = 10 trace(a.x .. ' ' .. tostring(a == vec(10, 2)))\n"
             "trace(vec(3, 4):len() .. ' ' .. vec(1, 0):dot(vec(0, 1)) .. ' ' .. vec(1, 0):cross(vec(0, 1)))\n"
             "local n = vec(3, 4):norm() trace(string.format('%%.2f %%.2f ', n.x, n.y) .. tostring(vec(1, 0, 0):cross(vec(0, 1, 0))))\n"
             "trace(tostring(vec(3, 4):mat(vec{{0, 1}, {-1, 0}})))\n"
             "local p = vec.batch(1000, 2, 120, 68)\n"
             "local v = vec.batch(1000, 2)\n"
             "for i = 1, 1000 do v[i] = vec(i %% 7 - 3, i %% 5 - 2) end\n"
             "for f = 1, 60 do p:madd(v, 1):wrap(240, 136) end\n"
             "trace(p.count .. 'x' .. p.dim .. ' ' .. tostring(p[1]) .. ' ' .. tostring(p[1000]))\n"
             "trace(p[2]:unpack())\n"
             "local ok, err = pcall(function() return p.x end) trace(tostring(ok) .. ' ' .. tostring(err:match('a batch') ~= nil))\n"
             "local big = {} local n = 0\n"
             "local ok2, err2 = pcall(function() while true do n = n + 1 big[n] = vec.batch(1000, 2) end end)\n"
             "trace(tostring(err2:match('full') ~= nil) .. ' ' .. tostring(n - 1 >= 4))\n"
             "big = nil collectgarbage() collectgarbage()\n"
             "trace(tostring(pcall(vec.batch, 1000, 2)))\n"
             "trace(peek(0x18000) + peek(0x18001) * 256 > 0)\n"
             "local ok3, err3 = pcall(function() vec.batch(10, 2):madd(vec.batch(3, 2)) end)\n"
             "local ok4 = pcall(function() vec.batch(10, 2):clamp(vec(0, 0, 0), 5) end)\n"
             "trace(tostring(ok3) .. ' ' .. tostring(err3:match('go into') ~= nil) .. ' ' .. tostring(ok4))\n"
             "cls(0) pix(vec(3, 4), 5) pix(vec{{1, 1}, {2, 2}, {3, 3}}, 7) line(vec(0, 10), vec(4, 10), 9) rect(vec(20, 20), 2, 2, 6)\n"
             "mset(vec(1, 2), 33) circ(vec.batch(2, 2, 50, 50), 1, 4)\n"
             "trace(pix(3, 4) .. pix(1, 1) .. pix(3, 3) .. pix(2, 10) .. pix(vec(21, 21)) .. mget(1, 2) .. pix(50, 51))\n"
             "trace(tostring(pcall(line, vec{{0, 0}, {1, 1}}, vec(1, 1), 1)) .. ' ' .. tostring(pcall(pix, vec.batch(2, 1), 1)))\n"
             "local R = 0x18000 poke(R + 22, 2) poke(R + 23, 0) poke(R + 24, 2) poke(R + 25, 0) poke(R + 13, 1)\n"
             "trace(peek(R + 12) .. ' ' .. peek(R + 13) .. ' ' .. tostring(peek(R + 16) + peek(R + 17) * 256 > 0))\n"
             "function TIC() end\n",
             version);

    run(tic, code);
    expect("vec(4.0, 6.0) vec(2.0, 4.0) vec(-1.0, -2.0) vec(1.0, 1.0)\n"
           "4.0 6.0 2 2.0\n"
           "10.0 true\n"
           "5.0 0.0 1.0\n"
           "0.60 0.80 vec(0.0, 0.0, 1.0)\n"
           "vec(-4.0, 3.0)\n"
           "1000x2 vec(0.0, 8.0) vec(60.0, 84.0)\n"
           "60.0\n"
           "false true\n"
           "true true\n"
           "true\n"
           "true\n"
           "false true false\n"
           "57796334\n"
           "false false\n"
           "0 0 true\n");

    printf("lua vec %s ok\n", *version ? "5.5" : "5.3");
}

// The vVPU in JS and TypeScript: Vec, batches, methods, data.
static void testJsVec(tic_mem* tic)
{
    static const char* const Scripts[] = {"js", "ts"};

    for(s32 k = 0; k < 2; k++)
    {
        char code[4096];
        snprintf(code, sizeof code,
                 "// script: %s\n"
                 "const a = new Vec(1, 2), b = new Vec([3, 4]);\n"
                 "trace(a.add(b) + ' ' + a.mul(2) + ' ' + a.neg() + ' ' + b.div(b));\n"
                 "trace(a.add(b).x + ' ' + a.add(b).y + ' ' + a.dim + ' ' + a.get(1));\n"
                 "a.x = 10; trace(a.x + ' ' + a);\n"
                 "trace(new Vec(3, 4).len() + ' ' + new Vec(1, 0).dot(new Vec(0, 1)) + ' ' + new Vec(1, 0).cross(new Vec(0, 1)));\n"
                 "trace('' + new Vec(1, 0, 0).cross(new Vec(0, 1, 0)) + ' ' + new Vec(3, 4).mat(new Vec([[0, 1], [-1, 0]])));\n"
                 "const p = Vec.batch(1000, 2, 120, 68), v = Vec.batch(1000, 2);\n"
                 "for (let i = 0; i < 1000; i++) v.set(i, new Vec((i + 1) %% 7 - 3, (i + 1) %% 5 - 2));\n"
                 "for (let f = 0; f < 60; f++) p.madd(v, 1).wrap(240, 136);\n"
                 "trace(p.count + 'x' + p.dim + ' ' + p.get(0) + ' ' + p.get(999));\n"
                 "const d = p.data; trace(d.length + ' ' + d[0] + ' ' + d[1]);\n"
                 "d[0] = 5; trace('' + p.get(0));\n"
                 "try { p.x; } catch (e) { trace('' + String(e).includes('batch')); }\n"
                 "let n = 0; try { const big = []; for (;;) { big.push(Vec.batch(1000, 2)); n++; } } catch (e) { trace(String(e).includes('full') + ' ' + (n >= 4)); }\n"
                 "try { Vec.batch(10, 2).madd(Vec.batch(3, 2)); trace('fit'); } catch (e) { trace('' + String(e).includes('go into')); }\n"
                 "cls(0); pix(new Vec(3, 4), 5); pix(new Vec([[1, 1], [2, 2], [3, 3]]), 7); line(new Vec(0, 10), new Vec(4, 10), 9); rect(new Vec(20, 20), 2, 2, 6);\n"
                 "mset(new Vec(1, 2), 33); circ(Vec.batch(2, 2, 50, 50), 1, 4);\n"
                 "trace('' + pix(3, 4) + pix(1, 1) + pix(3, 3) + pix(2, 10) + pix(new Vec(21, 21)) + mget(1, 2) + pix(50, 51));\n"
                 "try { line(new Vec([[0, 0], [1, 1]]), new Vec(1, 1), 1); trace('drew'); } catch (e) { trace('' + String(e).includes('batch')); }\n"
                 "spr(1, 0, 0, [0, 1]); spr(1, new Vec(8, 8), [0, 1]); map(0, 0, 1, 1, 0, 0, -1, 1, (t) => t); trace('spr');\n"
                 "function TIC() {}\n",
                 Scripts[k]);

        run(tic, code);
        expect("Vec(4, 6) Vec(2, 4) Vec(-1, -2) Vec(1, 1)\n"
               "4 6 2 2\n"
               "10 Vec(10, 2)\n"
               "5 0 1\n"
               "Vec(0, 0, 1) Vec(-4, 3)\n"
               "1000x2 Vec(0, 8) Vec(60, 84)\n"
               "2000 0 8\n"
               "Vec(5, 8)\n"
               "true\n"
               "true true\n"
               "true\n"
               "57796334\n"
               "true\n"
               "spr\n");
        printf("%s vec ok\n", Scripts[k]);
    }
}

// A cart of one file runs as it always did, after one of several.
static void testSingleAfterMulti(tic_mem* tic)
{
    testLuaToJs(tic);

    run(tic,
        "-- script: lua\n"
        "trace(type(require))\n"
        "function TIC() end\n");
    expect("function\n");

    puts("single after multi ok");
}

int main(void)
{
    tic_mem* tic = tic_core_create(44100, TIC80_PIXEL_COLOR_RGBA8888);

    testFileLine();
    testPick(tic);
    testModules(tic);
    testLuaToJs(tic);
    testJsToLua(tic);
    testTwoLuas(tic);
    testErrorLines(tic);
    testBridgeErrors(tic);
    testFlatten(tic);
    testNoDisk(tic);
    testDataFiles(tic);
    testCartIo(tic, "");
    testCartIo(tic, "-- lua: 5.5\n");
    testClock(tic);
    testJsReadFile(tic);
    testLuaVec(tic, "");
    testLuaVec(tic, "-- lua: 5.5\n");
    testJsVec(tic);
#if defined(TIC_BUILD_WITH_TS)
    testTypescript(tic);
#endif
    testSingleAfterMulti(tic);

    tic_core_close(tic);

    puts("multi tests passed");
    return 0;
}
