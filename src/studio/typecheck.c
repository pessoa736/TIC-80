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

#include "typecheck.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Text into a fixed array, cut where it ends.
static void copyText(char* to, size_t size, const char* from)
{
    size_t length = strlen(from);

    if(length >= size)
        length = size - 1;

    memcpy(to, from, length);
    to[length] = 0;
}

#if defined(TIC_TYPECHECK)

#include "api.h"
#include "quickjs.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>
#else
#include <pthread.h>
#endif

// --- The threads --------------------------------------------------------------

#if defined(_WIN32)

typedef CRITICAL_SECTION Lock;
typedef CONDITION_VARIABLE Signal;
typedef HANDLE Thread;

static void lockInit(Lock* l, Signal* s)
{
    InitializeCriticalSection(l);
    InitializeConditionVariable(s);
}
static void lockFree(Lock* l, Signal* s)
{
    (void)s;
    DeleteCriticalSection(l);
}
static void lockTake(Lock* l)
{
    EnterCriticalSection(l);
}
static void lockGive(Lock* l)
{
    LeaveCriticalSection(l);
}
static void signalWait(Signal* s, Lock* l)
{
    SleepConditionVariableCS(s, l, INFINITE);
}
static void signalSend(Signal* s)
{
    WakeConditionVariable(s);
}

typedef unsigned(__stdcall* ThreadMain)(void*);

static bool threadStart(Thread* t, ThreadMain main, void* data)
{
    // a QuickJS running the compiler wants a deep stack
    *t = (HANDLE)_beginthreadex(NULL, 8 * 1024 * 1024, main, data, 0, NULL);
    return *t != NULL;
}

static void threadJoin(Thread t)
{
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
}

#define THREAD_RESULT unsigned __stdcall
#define THREAD_RETURN 0

#else

typedef pthread_mutex_t Lock;
typedef pthread_cond_t Signal;
typedef pthread_t Thread;

static void lockInit(Lock* l, Signal* s)
{
    pthread_mutex_init(l, NULL);
    pthread_cond_init(s, NULL);
}
static void lockFree(Lock* l, Signal* s)
{
    pthread_mutex_destroy(l);
    pthread_cond_destroy(s);
}
static void lockTake(Lock* l)
{
    pthread_mutex_lock(l);
}
static void lockGive(Lock* l)
{
    pthread_mutex_unlock(l);
}
static void signalWait(Signal* s, Lock* l)
{
    pthread_cond_wait(s, l);
}
static void signalSend(Signal* s)
{
    pthread_cond_signal(s);
}

typedef void* (*ThreadMain)(void*);

static bool threadStart(Thread* t, ThreadMain main, void* data)
{
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    // a QuickJS running the compiler wants a deep stack
    pthread_attr_setstacksize(&attr, 8 * 1024 * 1024);
    const bool ok = pthread_create(t, &attr, main, data) == 0;
    pthread_attr_destroy(&attr);
    return ok;
}

static void threadJoin(Thread t)
{
    pthread_join(t, NULL);
}

#define THREAD_RESULT void*
#define THREAD_RETURN NULL

#endif

static char* dupText(const char* text)
{
    const size_t size = strlen(text) + 1;
    char* copy = malloc(size);

    if(copy)
        memcpy(copy, text, size);

    return copy;
}

// --- The checker --------------------------------------------------------------

typedef struct
{
    char* name;
    char* text;

} Held;

struct Typeck
{
    char compiler[TYPECK_PATH];

    Lock lock;
    Signal signal;
    Thread thread;
    bool started;
    volatile bool quit;

    // the request waiting for the thread
    bool pending;
    Held request[TYPECK_FILES];
    s32 requestCount;

    // the last answer
    TypeckResult result;
};

// What the check reads, in one place: the file of the compiler. Embedding it
// instead is a change of this function and of the build, not of the checker.
static char* typeckLoadCompiler(const char* path, size_t* size)
{
    FILE* file = fopen(path, "rb");

    if(!file)
        return NULL;

    fseek(file, 0, SEEK_END);
    const long length = ftell(file);
    rewind(file);

    char* text = length > 0 ? malloc((size_t)length + 1) : NULL;

    if(text)
    {
        const size_t read = fread(text, 1, (size_t)length, file);
        text[read] = 0;
        *size = read;
    }

    fclose(file);
    return text;
}

// The TIC-80 API for the compiler: every function a cart can call, loose in
// its types until the signatures say more.
static const char ApiDeclarations[] =
#define TIC_API_DEF(name, ...) "declare function " #name "(...args: any[]): any;\n"
    TIC_API_LIST(TIC_API_DEF)
#undef TIC_API_DEF
    ;

// The glue: a program over the cart's files, kept from one check to the next,
// and the problems of the cart's files, one a line, tab separated.
static const char Glue[] =
    "(function () {\n"
    "  var ts = globalThis.module.exports;\n"
    "  var libDir = globalThis.__libdir;\n"
    "  var libs = {};\n"
    "  var held = {};\n"
    "  var oldProgram;\n"
    "  function base(n) { return n.replace(/^.*[\\\\\\/]/, ''); }\n"
    "  function lib(n) {\n"
    "    n = base(n);\n"
    "    if (libs.hasOwnProperty(n)) return libs[n];\n"
    "    var t = __read(libDir + '/' + n);\n"
    "    return libs[n] = t === undefined ? undefined : ts.createSourceFile(n, t, ts.ScriptTarget.ES2020);\n"
    "  }\n"
    "  globalThis.__check = function (names, texts, api) {\n"
    "    var files = {};\n"
    "    for (var i = 0; i < names.length; i++) files[names[i]] = texts[i];\n"
    "    files['tic80.d.ts'] = api;\n"
    "    var host = {\n"
    "      getSourceFile: function (n) {\n"
    "        if (!files.hasOwnProperty(n)) return lib(n);\n"
    "        var old = held[n];\n"
    "        if (old && old.text === files[n]) return old;\n"
    "        return held[n] = ts.createSourceFile(n, files[n], ts.ScriptTarget.ES2020);\n"
    "      },\n"
    "      getDefaultLibFileName: function () { return 'lib.es2020.d.ts'; },\n"
    "      writeFile: function () {},\n"
    "      getCurrentDirectory: function () { return ''; },\n"
    "      getDirectories: function () { return []; },\n"
    "      fileExists: function (n) { return files.hasOwnProperty(n) || lib(n) !== undefined; },\n"
    "      readFile: function (n) { return files[n]; },\n"
    "      getCanonicalFileName: function (n) { return n; },\n"
    "      useCaseSensitiveFileNames: function () { return true; },\n"
    "      getNewLine: function () { return '\\n'; }\n"
    "    };\n"
    "    var program = ts.createProgram(Object.keys(files), {\n"
    "      noEmit: true, strict: true, target: ts.ScriptTarget.ES2020, skipLibCheck: true, types: []\n"
    "    }, host, oldProgram);\n"
    "    oldProgram = program;\n"
    "    var out = [];\n"
    "    for (var f = 0; f < names.length; f++) {\n"
    "      var sf = program.getSourceFile(names[f]);\n"
    "      var all = program.getSyntacticDiagnostics(sf).concat(program.getSemanticDiagnostics(sf));\n"
    "      for (var k = 0; k < all.length; k++) {\n"
    "        var d = all[k];\n"
    "        if (d.category > 1) continue;\n"
    "        var p = sf.getLineAndCharacterOfPosition(d.start || 0);\n"
    "        out.push(names[f] + '\\t' + (p.line + 1) + '\\t' + (p.character + 1) + '\\t' + (d.category === 1 ? 'e' : 'w') + '\\t' +\n"
    "          ts.flattenDiagnosticMessageText(d.messageText, ' ').replace(/[\\t\\r\\n]+/g, ' '));\n"
    "      }\n"
    "    }\n"
    "    return out.join('\\n');\n"
    "  };\n"
    "})();\n";

static JSValue jsRead(JSContext* ctx, JSValueConst self, int argc, JSValueConst* argv)
{
    (void)self;

    if(argc < 1)
        return JS_UNDEFINED;

    const char* path = JS_ToCString(ctx, argv[0]);

    if(!path)
        return JS_UNDEFINED;

    size_t size = 0;
    char* text = typeckLoadCompiler(path, &size);
    JS_FreeCString(ctx, path);

    if(!text)
        return JS_UNDEFINED;

    JSValue value = JS_NewStringLen(ctx, text, size);
    free(text);
    return value;
}

static int interrupted(JSRuntime* rt, void* data)
{
    (void)rt;
    return ((Typeck*)data)->quit;
}

static void fail(Typeck* tc, const char* what)
{
    lockTake(&tc->lock);
    tc->result.state = TypeckFailed;
    tc->result.generation++;
    tc->result.count = 0;
    copyText(tc->result.failure, sizeof tc->result.failure, what);
    lockGive(&tc->lock);
}

static void exceptionText(JSContext* ctx, char* out, size_t size)
{
    JSValue error = JS_GetException(ctx);
    const char* text = JS_ToCString(ctx, error);
    copyText(out, size, text ? text : "error");
    JS_FreeCString(ctx, text);
    JS_FreeValue(ctx, error);
}

// One line of the glue's answer into the problem list: file, line, column,
// e|w, message.
static void parseProblems(const char* text, TypeckResult* result)
{
    result->count = 0;

    while(*text && result->count < TYPECK_PROBLEMS)
    {
        const char* end = strchr(text, '\n');
        const size_t length = end ? (size_t)(end - text) : strlen(text);
        char line[TYPECK_FILE + TYPECK_MESSAGE + 64];

        if(length < sizeof line)
        {
            memcpy(line, text, length);
            line[length] = 0;

            char* file = line;
            char* at = strchr(file, '\t');
            char* col = at ? strchr(at + 1, '\t') : NULL;
            char* kind = col ? strchr(col + 1, '\t') : NULL;
            char* message = kind ? strchr(kind + 1, '\t') : NULL;

            if(message)
            {
                *at = *col = *kind = *message = 0;

                TypeckProblem* problem = &result->problems[result->count++];
                copyText(problem->file, sizeof problem->file, file);
                problem->line = atoi(at + 1);
                problem->column = atoi(col + 1);
                problem->error = kind[1] == 'e';
                copyText(problem->message, sizeof problem->message, message + 1);
            }
        }

        if(!end)
            break;

        text = end + 1;
    }
}

static void runCheck(Typeck* tc, JSContext* ctx, const Held* files, s32 count)
{
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue func = JS_GetPropertyStr(ctx, global, "__check");
    JSValue names = JS_NewArray(ctx);
    JSValue texts = JS_NewArray(ctx);

    for(s32 i = 0; i < count; i++)
    {
        JS_SetPropertyUint32(ctx, names, (uint32_t)i, JS_NewString(ctx, files[i].name));
        JS_SetPropertyUint32(ctx, texts, (uint32_t)i, JS_NewString(ctx, files[i].text));
    }

    JSValue args[3];
    args[0] = names;
    args[1] = texts;
    args[2] = JS_NewString(ctx, ApiDeclarations);

    JSValue ret = JS_Call(ctx, func, global, 3, args);

    if(JS_IsException(ret))
    {
        char what[TYPECK_MESSAGE];
        exceptionText(ctx, what, sizeof what);
        fail(tc, what);
    }
    else
    {
        const char* text = JS_ToCString(ctx, ret);

        lockTake(&tc->lock);
        parseProblems(text ? text : "", &tc->result);
        tc->result.state = TypeckIdle;
        tc->result.generation++;
        lockGive(&tc->lock);

        JS_FreeCString(ctx, text);
    }

    JS_FreeValue(ctx, ret);
    JS_FreeValue(ctx, args[2]);
    JS_FreeValue(ctx, names);
    JS_FreeValue(ctx, texts);
    JS_FreeValue(ctx, func);
    JS_FreeValue(ctx, global);
}

// The compiler into a fresh context: a `module` for its exports, the lib
// folder, the reader and the glue. NULL with the reason in `why`.
static JSContext* loadCompiler(Typeck* tc, JSRuntime* rt, char* why, size_t size)
{
    size_t length = 0;
    char* source = typeckLoadCompiler(tc->compiler, &length);

    if(!source)
    {
        copyText(why, size, "no compiler where it was told to be");
        return NULL;
    }

    JSContext* ctx = JS_NewContext(rt);
    JSValue global = JS_GetGlobalObject(ctx);

    JSValue module = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, module, "exports", JS_NewObject(ctx));
    JS_SetPropertyStr(ctx, global, "module", module);

    char dir[TYPECK_PATH];
    copyText(dir, sizeof dir, tc->compiler);

    char* slash = strrchr(dir, '/');
    char* back = strrchr(dir, '\\');

    if(back > slash)
        slash = back;

    if(slash)
        *slash = 0;
    else
        copyText(dir, sizeof dir, ".");

    JS_SetPropertyStr(ctx, global, "__libdir", JS_NewString(ctx, dir));
    JS_SetPropertyStr(ctx, global, "__read", JS_NewCFunction(ctx, jsRead, "__read", 1));
    JS_FreeValue(ctx, global);

    JSValue ret = JS_Eval(ctx, source, length, "typescript.js", JS_EVAL_TYPE_GLOBAL);
    free(source);

    if(!JS_IsException(ret))
    {
        JS_FreeValue(ctx, ret);
        ret = JS_Eval(ctx, Glue, sizeof Glue - 1, "typecheck-glue", JS_EVAL_TYPE_GLOBAL);
    }

    if(JS_IsException(ret))
    {
        exceptionText(ctx, why, size);
        JS_FreeContext(ctx);
        return NULL;
    }

    JS_FreeValue(ctx, ret);
    return ctx;
}

static THREAD_RESULT work(void* data)
{
    Typeck* tc = data;
    JSRuntime* rt = JS_NewRuntime();
    JSContext* ctx = NULL;
    bool broken = false;

    JS_SetMemoryLimit(rt, (size_t)768 * 1024 * 1024);
    JS_SetInterruptHandler(rt, interrupted, tc);

    for(;;)
    {
        Held files[TYPECK_FILES];
        s32 count = 0;

        lockTake(&tc->lock);

        while(!tc->pending && !tc->quit)
            signalWait(&tc->signal, &tc->lock);

        if(tc->quit)
        {
            lockGive(&tc->lock);
            break;
        }

        memcpy(files, tc->request, sizeof files);
        count = tc->requestCount;
        memset(tc->request, 0, sizeof tc->request);
        tc->requestCount = 0;
        tc->pending = false;

        if(tc->result.state != TypeckFailed)
            tc->result.state = TypeckWorking;

        lockGive(&tc->lock);

        if(!ctx && !broken)
        {
            char why[TYPECK_MESSAGE];
            ctx = loadCompiler(tc, rt, why, sizeof why);

            if(!ctx)
            {
                broken = true;
                fail(tc, why);
            }
        }

        if(ctx)
            runCheck(tc, ctx, files, count);

        for(s32 i = 0; i < count; i++)
        {
            free(files[i].name);
            free(files[i].text);
        }
    }

    if(ctx)
        JS_FreeContext(ctx);

    JS_FreeRuntime(rt);
    return THREAD_RETURN;
}

bool typeck_supported(void)
{
    return true;
}

Typeck* typeck_new(const char* compiler)
{
    Typeck* tc = calloc(1, sizeof *tc);

    if(!tc)
        return NULL;

    copyText(tc->compiler, sizeof tc->compiler, compiler ? compiler : "");
    lockInit(&tc->lock, &tc->signal);

    FILE* file = compiler && *compiler ? fopen(compiler, "rb") : NULL;

    if(file)
        fclose(file);
    else
        tc->result.state = TypeckMissing;

    return tc;
}

void typeck_free(Typeck* tc)
{
    if(!tc)
        return;

    lockTake(&tc->lock);
    tc->quit = true;
    signalSend(&tc->signal);
    lockGive(&tc->lock);

    if(tc->started)
        threadJoin(tc->thread);

    for(s32 i = 0; i < TYPECK_FILES; i++)
    {
        free(tc->request[i].name);
        free(tc->request[i].text);
    }

    lockFree(&tc->lock, &tc->signal);
    free(tc);
}

void typeck_request(Typeck* tc, const TypeckFile* files, s32 count)
{
    if(!tc || tc->result.state == TypeckMissing || count <= 0)
        return;

    if(count > TYPECK_FILES)
        count = TYPECK_FILES;

    lockTake(&tc->lock);

    for(s32 i = 0; i < TYPECK_FILES; i++)
    {
        free(tc->request[i].name);
        free(tc->request[i].text);
        tc->request[i].name = tc->request[i].text = NULL;
    }

    for(s32 i = 0; i < count; i++)
    {
        tc->request[i].name = dupText(files[i].name);
        tc->request[i].text = dupText(files[i].text);
    }

    tc->requestCount = count;
    tc->pending = true;

    if(tc->result.state != TypeckFailed)
        tc->result.state = TypeckWorking;

    if(!tc->started)
        tc->started = threadStart(&tc->thread, work, tc);

    signalSend(&tc->signal);
    lockGive(&tc->lock);
}

void typeck_take(Typeck* tc, TypeckResult* out)
{
    if(!tc)
    {
        memset(out, 0, sizeof *out);
        return;
    }

    lockTake(&tc->lock);
    *out = tc->result;
    lockGive(&tc->lock);
}

#else

// A build without QuickJS or threads: the editor asks and is told there is
// nothing to ask.

bool typeck_supported(void)
{
    return false;
}

Typeck* typeck_new(const char* compiler)
{
    (void)compiler;
    return NULL;
}

void typeck_free(Typeck* tc)
{
    (void)tc;
}

void typeck_request(Typeck* tc, const TypeckFile* files, s32 count)
{
    (void)tc;
    (void)files;
    (void)count;
}

void typeck_take(Typeck* tc, TypeckResult* out)
{
    (void)tc;
    memset(out, 0, sizeof *out);
}

#endif

// --- Where the compiler is ----------------------------------------------------

bool typeck_find(const char* folder, char* out, s32 size)
{
    const char* named = getenv("TIC80_TYPESCRIPT");
    char path[TYPECK_PATH];

    if(named && *named)
        snprintf(path, sizeof path, "%s", named);
    else
        snprintf(path, sizeof path, "%s%stypescript/typescript.js", folder ? folder : "",
                 folder && *folder && folder[strlen(folder) - 1] != '/' && folder[strlen(folder) - 1] != '\\' ? "/" : "");

    copyText(out, (size_t)size, path);

    FILE* file = fopen(path, "rb");

    if(!file)
        return false;

    fclose(file);
    return true;
}
