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

#include "ccompile.h"
#include "cartfiles.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// tic80.h and tic80.c, embedded at configure time (cmake/cembed.cmake); a
// build without that step compiles no C
#if defined(__has_include)
#if __has_include("c/tic80_h.h")
#include "c/tic80_h.h"
#include "c/tic80_c.h"
#define CCOMPILE_EMBEDDED
#endif
#endif

#if !defined(CCOMPILE_EMBEDDED)
static const char Tic80H[] = "";
static const char Tic80C[] = "";
#define CCOMPILE_NO_PROCESS
#endif

// The options every module is made with; a change here makes every cart
// compile again, as they go into the hash.
#define CCOMPILE_TARGET "--target=wasm32"
static const char* const CompileFlags[] =
    {
        CCOMPILE_TARGET,
        "-ffreestanding",
        "-nostdlib",
        "-mbulk-memory",
        "-O2",
        "-std=gnu17",
        "-Wall",
        "-Wno-unused",
        "-Wno-nonnull",
        "-fno-delete-null-pointer-checks",
        "-fno-color-diagnostics",
        "-fno-caret-diagnostics",
        // TIC-80 keeps the first 96 KB of the module's memory: the stack goes
        // first, over them, with 8 KB of its own above.
        "-Wl,--no-entry,--import-memory,--initial-memory=262144,--max-memory=262144,-zstack-size=106496,--stack-first,--strip-debug,--gc-sections",
};

#define HASH_SECTION "tic80.source"

static bool hasSuffix(const char* name, const char* suffix)
{
    const size_t size = strlen(name), length = strlen(suffix);
    return size > length && strcmp(name + size - length, suffix) == 0;
}

static bool isC(const tic_script* script)
{
    return script && script->name && strcmp(script->name, "c") == 0;
}

s32 ccompile_sources(const char* code, const tic_script* main, CSource* sources, s32 max)
{
    CartFile files[CARTFILES_MAX];
    const s32 count = cartfiles_list(code, main, files, CARTFILES_MAX);
    s32 found = 0;

    for(s32 i = 0; i < count && found < max; i++)
    {
        const bool header = i > 0 && hasSuffix(files[i].name, ".h");
        const bool source = i == 0 ? isC(main) : hasSuffix(files[i].name, ".c");

        if(!header && !source)
            continue;

        CSource* it = &sources[found++];
        *it = (CSource){
            .text = code + files[i].start,
            .size = files[i].end - files[i].start,
            .firstLine = files[i].firstLine,
            .header = header,
        };

        const char* name = i == 0 ? "main.c" : files[i].name;
        const size_t size = MIN(strlen(name), sizeof it->name - 1);
        memcpy(it->name, name, size);
        it->name[size] = '\0';
    }

    return found;
}

// A name a file of the compiler's folder can take.
static bool nameOk(const char* name)
{
    if(!*name || *name == '.' || strcmp(name, "tic80.h") == 0 || strcmp(name, "tic80.c") == 0)
        return false;

    for(const char* c = name; *c; c++)
        if(!isalnum((u8)*c) && *c != '_' && *c != '-' && *c != '.')
            return false;

    return !strstr(name, "..");
}

// The source as the preprocessor sees its lines: line continuations joined
// and comments a space, strings kept. lines[n] is the cart line of line n.
typedef struct
{
    char* text;
    s32* lines;
    s32 count;
} Cleaned;

static bool clean(const CSource* source, Cleaned* out)
{
    const char* src = source->text;
    const s32 size = source->size;

    out->text = malloc(size + 1);
    out->lines = malloc(sizeof(s32) * (size + 2));
    out->count = 0;

    if(!out->text || !out->lines)
        return false;

    s32 line = source->firstLine, length = 0;
    out->lines[out->count++] = line;

    // a backslash at the end of a line joins the next one to it
#define SKIP_CONTINUATION()                                                                                                     \
    while(i + 1 < size && src[i] == '\\' && (src[i + 1] == '\n' || (src[i + 1] == '\r' && i + 2 < size && src[i + 2] == '\n'))) \
    {                                                                                                                           \
        i += src[i + 1] == '\n' ? 2 : 3;                                                                                        \
        line++;                                                                                                                 \
    }

    for(s32 i = 0; i < size;)
    {
        SKIP_CONTINUATION();

        if(i >= size)
            break;

        const char c = src[i];

        if(c == '/' && i + 1 < size && src[i + 1] == '*')
        {
            i += 2;

            while(i < size && !(src[i] == '*' && i + 1 < size && src[i + 1] == '/'))
            {
                if(src[i] == '\n')
                    line++;
                i++;
            }

            i += 2;
            out->text[length++] = ' ';
        }
        else if(c == '/' && i + 1 < size && src[i + 1] == '/')
        {
            while(i < size && src[i] != '\n')
            {
                i++;
                SKIP_CONTINUATION();
            }
        }
        else if(c == '"' || c == '\'')
        {
            out->text[length++] = src[i++];

            while(i < size && src[i] != c && src[i] != '\n')
            {
                SKIP_CONTINUATION();

                if(i < size && src[i] == '\\' && i + 1 < size)
                    out->text[length++] = src[i++];

                if(i < size)
                    out->text[length++] = src[i++];
            }

            if(i < size && src[i] == c)
                out->text[length++] = src[i++];
        }
        else
        {
            out->text[length++] = c;
            i++;

            if(c == '\n')
                out->lines[out->count++] = ++line;
        }
    }

#undef SKIP_CONTINUATION

    out->text[length] = '\0';
    return true;
}

static const char* skipSpaces(const char* p)
{
    while(*p == ' ' || *p == '\t' || *p == '\r' || *p == '\f' || *p == '\v')
        p++;
    return p;
}

// p starts with the word w, and no longer word.
static bool word(const char* p, const char* w)
{
    size_t i = 0;

    for(; w[i]; i++)
        if(p[i] != w[i])
            return false;

    return !isalnum((u8)p[i]) && p[i] != '_';
}

static bool cartHeader(const CSource* sources, s32 count, const char* name, size_t size)
{
    for(s32 i = 0; i < count; i++)
        if(sources[i].header && strlen(sources[i].name) == size && strncmp(sources[i].name, name, size) == 0)
            return true;

    return false;
}

static bool freestandingHeader(const char* name, size_t size)
{
    static const char* const Allowed[] =
        {
            "stdint.h",
            "stdbool.h",
            "stddef.h",
            "stdarg.h",
            "limits.h",
            "float.h",
            "stdalign.h",
            "stdnoreturn.h",
            "iso646.h",
            "tic80.h",
        };

    for(size_t i = 0; i < sizeof Allowed / sizeof Allowed[0]; i++)
        if(strlen(Allowed[i]) == size && strncmp(Allowed[i], name, size) == 0)
            return true;

    return false;
}

// The problem with a line, NULL for none.
static const char* lineProblem(const char* p, const CSource* sources, s32 count)
{
    // anywhere: asking the PC about its files, or a pragma made of a string
    static const char* const Words[] = {"__has_include", "__has_include_next", "__has_embed", "_Pragma", "__pragma"};

    for(const char* q = p; *q && *q != '\n'; q++)
        if((q == p || (!isalnum((u8)q[-1]) && q[-1] != '_')) && (*q == '_'))
            for(size_t i = 0; i < sizeof Words / sizeof Words[0]; i++)
                if(word(q, Words[i]))
                    return "only tic80.h and the cart's own .h files can be included";

    p = skipSpaces(p);

    if(*p == '#')
        p++;
    else if(p[0] == '%' && p[1] == ':')
        p += 2;
    else
        return NULL;

    p = skipSpaces(p);

    if(word(p, "include_next") || word(p, "import") || word(p, "embed"))
        return "only tic80.h and the cart's own .h files can be included";

    if(word(p, "pragma"))
    {
        p = skipSpaces(p + 6);

        static const char* const Pragmas[] = {"once", "pack", "STDC", "unroll", "nounroll"};

        for(size_t i = 0; i < sizeof Pragmas / sizeof Pragmas[0]; i++)
            if(word(p, Pragmas[i]))
                return NULL;

        if(word(p, "GCC") || word(p, "clang"))
        {
            const char* q = skipSpaces(p + (word(p, "GCC") ? 3 : 5));

            if(word(q, "diagnostic") || word(q, "unroll") || word(q, "loop") || word(q, "push_options") || word(q, "pop_options"))
                return NULL;
        }

        return "this #pragma is not for carts";
    }

    if(!word(p, "include"))
        return NULL;

    p = skipSpaces(p + 7);

    const char close = *p == '"' ? '"' : *p == '<' ? '>'
                                                   : '\0';

    if(!close)
        return "an #include takes a name in quotes, no macro";

    const char* name = ++p;
    const char* end = strchr(name, close);

    if(!end || end == name)
        return "an #include takes a name in quotes, no macro";

    const char* rest = skipSpaces(end + 1);

    if(*rest && *rest != '\n')
        return "an #include takes a name in quotes, no macro";

    const size_t size = (size_t)(end - name);

    if(freestandingHeader(name, size) || (close == '"' && cartHeader(sources, count, name, size)))
        return NULL;

    return "only tic80.h and the cart's own .h files can be included";
}

const char* ccompile_check(const CSource* sources, s32 count, char* error, size_t size)
{
    for(s32 i = 0; i < count; i++)
    {
        if(!nameOk(sources[i].name))
        {
            snprintf(error, size, "cart:%i: '%s' is no name for a C file", sources[i].firstLine, sources[i].name);
            return error;
        }

        Cleaned cleaned = {0};

        if(!clean(&sources[i], &cleaned))
        {
            free(cleaned.text);
            free(cleaned.lines);
            snprintf(error, size, "out of memory");
            return error;
        }

        const char* problem = NULL;
        s32 index = 0;

        for(const char* line = cleaned.text; line && !problem; index++)
        {
            problem = lineProblem(line, sources, count);

            if(!problem)
            {
                line = strchr(line, '\n');
                line = line ? line + 1 : NULL;
            }
        }

        if(problem)
            snprintf(error, size, "cart:%i:1: error: %s", cleaned.lines[MIN(index - 1, cleaned.count - 1)] + 1, problem);

        free(cleaned.text);
        free(cleaned.lines);

        if(problem)
            return error;
    }

    return NULL;
}

static u64 fnv(u64 hash, const void* data, size_t size)
{
    const u8* bytes = data;

    for(size_t i = 0; i < size; i++)
        hash = (hash ^ bytes[i]) * 1099511628211ull;

    return hash;
}

u64 ccompile_hash(const CSource* sources, s32 count)
{
    u64 hash = 14695981039346656037ull;

    for(size_t i = 0; i < sizeof CompileFlags / sizeof CompileFlags[0]; i++)
        hash = fnv(hash, CompileFlags[i], strlen(CompileFlags[i]) + 1);

    hash = fnv(hash, Tic80H, sizeof Tic80H);
    hash = fnv(hash, Tic80C, sizeof Tic80C);

    for(s32 i = 0; i < count; i++)
    {
        hash = fnv(hash, sources[i].name, strlen(sources[i].name) + 1);
        hash = fnv(hash, sources[i].text, sources[i].size);
        hash = fnv(hash, &sources[i].firstLine, sizeof sources[i].firstLine);
    }

    // 0 means none
    return hash ? hash : 1;
}

static bool readLeb(const u8* data, s32 size, s32* pos, u32* value)
{
    u32 result = 0;

    for(s32 shift = 0; shift < 35; shift += 7)
    {
        if(*pos >= size)
            return false;

        const u8 byte = data[(*pos)++];
        result |= (u32)(byte & 0x7f) << shift;

        if(!(byte & 0x80))
        {
            *value = result;
            return true;
        }
    }

    return false;
}

u64 ccompile_module_hash(const u8* module, s32 size)
{
    if(size < 8 || memcmp(module, "\0asm", 4) != 0)
        return 0;

    for(s32 pos = 8; pos < size;)
    {
        const u8 id = module[pos++];
        u32 length = 0;

        if(!readLeb(module, size, &pos, &length) || length > (u32)(size - pos))
            return 0;

        const s32 end = pos + (s32)length;

        if(id == 0)
        {
            u32 nameSize = 0;
            s32 at = pos;

            if(readLeb(module, end, &at, &nameSize) && nameSize == sizeof HASH_SECTION - 1 && at + (s32)nameSize + 8 <= end &&
               memcmp(module + at, HASH_SECTION, nameSize) == 0)
            {
                u64 hash = 0;

                for(s32 i = 7; i >= 0; i--)
                    hash = hash << 8 | module[at + nameSize + i];

                return hash;
            }
        }

        pos = end;
    }

    return 0;
}

s32 ccompile_add_hash(u8* module, s32 size, s32 capacity, u64 hash)
{
    const s32 payload = 1 + (s32)sizeof HASH_SECTION - 1 + 8;
    const s32 total = size + 2 + payload;

    if(total > capacity)
        return 0;

    u8* p = module + size;
    *p++ = 0;
    *p++ = (u8)payload;
    *p++ = (u8)(sizeof HASH_SECTION - 1);
    memcpy(p, HASH_SECTION, sizeof HASH_SECTION - 1);
    p += sizeof HASH_SECTION - 1;

    for(s32 i = 0; i < 8; i++)
        *p++ = (u8)(hash >> (8 * i));

    return total;
}

bool ccompile_needed(const tic_cartridge* cart, const tic_script* main)
{
    CSource sources[CCOMPILE_FILES];
    const s32 count = ccompile_sources(cart->code.data, main, sources, CCOMPILE_FILES);

    for(s32 i = 0; i < count; i++)
        if(!sources[i].header)
            return ccompile_module_hash((const u8*)cart->binary.data, cart->binary.size) != ccompile_hash(sources, count);

    return false;
}

// ---------------------------------------------------------------------------
// The compiler, as a process of the PC

#if defined(__EMSCRIPTEN__) || defined(__ANDROID__) || defined(BAREMETALPI) || defined(_3DS) || defined(__3DS__) || defined(__SWITCH__) || defined(__vita__) || defined(__TIC_LIBRETRO__)
#define CCOMPILE_NO_PROCESS
#endif

#if defined(__APPLE__)
#include <TargetConditionals.h>
#if !TARGET_OS_OSX
#define CCOMPILE_NO_PROCESS
#endif
#endif

#if !defined(CCOMPILE_NO_PROCESS)

#if defined(_WIN32)
#include <windows.h>
#define SLASH "\\"
#else
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#define SLASH "/"
extern char** environ;
#endif

// folder + separator + name into out; false when it does not fit.
static bool pathOf(char* out, size_t size, const char* folder, const char* name)
{
    const size_t a = strlen(folder), b = strlen(name);

    if(a + 1 + b + 1 > size)
        return false;

    memcpy(out, folder, a);
    out[a] = SLASH[0];
    memcpy(out + a + 1, name, b + 1);
    return true;
}

static const char* compilerName(void)
{
    const char* name = getenv("TIC80_CLANG");
    return name && *name ? name : "clang";
}

static bool makeFolder(char* path, size_t size)
{
#if defined(_WIN32)
    char base[MAX_PATH];
    if(!GetTempPathA(sizeof base, base))
        return false;

    for(s32 i = 0; i < 100; i++)
    {
        snprintf(path, size, "%stic80-c-%lu-%lu-%i", base, (unsigned long)GetCurrentProcessId(), (unsigned long)GetTickCount(), i);

        if(CreateDirectoryA(path, NULL))
            return true;
    }

    return false;
#else
    const char* base = getenv("TMPDIR");
    snprintf(path, size, "%s/tic80-c-XXXXXX", base && *base ? base : "/tmp");
    return mkdtemp(path) != NULL;
#endif
}

static void removeFolder(const char* path, const CSource* sources, s32 count)
{
    char file[1024];
    static const char* const Own[] = {"tic80.h", "tic80.c", "cart.wasm"};

    for(size_t i = 0; i < sizeof Own / sizeof Own[0]; i++)
    {
        pathOf(file, sizeof file, path, Own[i]);
        remove(file);
    }

    for(s32 i = 0; i < count; i++)
    {
        pathOf(file, sizeof file, path, sources[i].name);
        remove(file);
    }

#if defined(_WIN32)
    RemoveDirectoryA(path);
#else
    rmdir(path);
#endif
}

static bool writeFile(const char* folder, const char* name, const char* head, const char* text, size_t size)
{
    char path[1024];
    if(!pathOf(path, sizeof path, folder, name))
        return false;

    FILE* file = fopen(path, "wb");

    if(!file)
        return false;

    const bool ok = (!head || fputs(head, file) >= 0) && fwrite(text, 1, size, file) == size;
    return fclose(file) == 0 && ok;
}

// A process of the PC: its output and errors come through a pipe, read
// a little at every poll, so the studio goes on drawing while it runs.
typedef struct
{
#if defined(_WIN32)
    HANDLE process;
    HANDLE pipe;
#else
    pid_t pid;
    int pipe;
    struct sigaction sigchld; // the host's, back when the process ends
#endif
    bool running;
} Process;

static bool processStart(Process* process, const char* const* argv)
{
    *process = (Process){0};

#if defined(_WIN32)
    char line[32768] = "";
    size_t used = 0;

    // the command line, every argument in quotes
    for(const char* const* arg = argv; *arg; arg++)
    {
        used += (size_t)snprintf(line + used, sizeof line - used, "%s\"", arg == argv ? "" : " ");

        for(const char* c = *arg; *c && used + 3 < sizeof line; c++)
        {
            if(*c == '"')
                line[used++] = '\\';
            line[used++] = *c;
        }

        used += (size_t)snprintf(line + used, sizeof line - used, "\"");
    }

    SECURITY_ATTRIBUTES security = {sizeof security, NULL, TRUE};
    HANDLE readPipe, writePipe;

    if(!CreatePipe(&readPipe, &writePipe, &security, 0))
        return false;

    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA startup = {0};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdOutput = writePipe;
    startup.hStdError = writePipe;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION info = {0};

    if(!CreateProcessA(NULL, line, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &startup, &info))
    {
        CloseHandle(readPipe);
        CloseHandle(writePipe);
        return false;
    }

    CloseHandle(writePipe);
    CloseHandle(info.hThread);

    process->process = info.hProcess;
    process->pipe = readPipe;
#else
    int pipes[2];

    if(pipe(pipes) != 0)
        return false;

    // The host may let its children go without waiting for them (SIGCHLD
    // ignored): this one is waited for, for its exit code.
    struct sigaction waited = {0};
    waited.sa_handler = SIG_DFL;
    sigemptyset(&waited.sa_mask);
    sigaction(SIGCHLD, &waited, &process->sigchld);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addclose(&actions, pipes[0]);
    posix_spawn_file_actions_adddup2(&actions, pipes[1], 1);
    posix_spawn_file_actions_adddup2(&actions, pipes[1], 2);
    posix_spawn_file_actions_addclose(&actions, pipes[1]);

    const int spawned = posix_spawnp(&process->pid, argv[0], &actions, NULL, (char* const*)argv, environ);

    posix_spawn_file_actions_destroy(&actions);
    close(pipes[1]);

    if(spawned != 0)
    {
        close(pipes[0]);
        sigaction(SIGCHLD, &process->sigchld, NULL);
        return false;
    }

    fcntl(pipes[0], F_SETFL, fcntl(pipes[0], F_GETFL) | O_NONBLOCK);
    process->pipe = pipes[0];
#endif

    process->running = true;
    return true;
}

static void keep(char* output, size_t size, size_t* length, const char* data, size_t count)
{
    for(size_t i = 0; i < count && *length + 1 < size; i++)
        output[(*length)++] = data[i];

    output[*length] = '\0';
}

// Reads what the process wrote; true when it has ended, with its exit code.
static bool processPoll(Process* process, char* output, size_t size, size_t* length, s32* code)
{
    if(!process->running)
        return true;

    char buffer[4096];
    bool ended = false;

#if defined(_WIN32)
    for(;;)
    {
        DWORD available = 0, read = 0;

        if(!PeekNamedPipe(process->pipe, NULL, 0, NULL, &available, NULL))
        {
            // the pipe broke: the process is gone
            ended = true;
            break;
        }

        if(!available)
            break;

        if(!ReadFile(process->pipe, buffer, MIN(available, (DWORD)sizeof buffer), &read, NULL) || !read)
        {
            ended = true;
            break;
        }

        keep(output, size, length, buffer, read);
    }

    if(!ended && WaitForSingleObject(process->process, 0) == WAIT_OBJECT_0)
    {
        // what it wrote last
        DWORD available = 0, read = 0;

        while(PeekNamedPipe(process->pipe, NULL, 0, NULL, &available, NULL) && available &&
              ReadFile(process->pipe, buffer, MIN(available, (DWORD)sizeof buffer), &read, NULL) && read)
            keep(output, size, length, buffer, read);

        ended = true;
    }

    if(ended)
    {
        WaitForSingleObject(process->process, INFINITE);
        DWORD exit = 1;
        GetExitCodeProcess(process->process, &exit);
        *code = (s32)exit;
        CloseHandle(process->process);
        CloseHandle(process->pipe);
        process->running = false;
    }
#else
    for(;;)
    {
        const ssize_t got = read(process->pipe, buffer, sizeof buffer);

        if(got > 0)
            keep(output, size, length, buffer, (size_t)got);
        else if(got == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR))
        {
            // the end of the pipe: the process closed it, ending
            ended = true;
            break;
        }
        else if(errno != EINTR)
            break;
    }

    if(ended)
    {
        int status = 0;
        pid_t waited;

        while((waited = waitpid(process->pid, &status, 0)) < 0 && errno == EINTR)
            ;

        *code = waited == process->pid && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        close(process->pipe);
        sigaction(SIGCHLD, &process->sigchld, NULL);
        process->running = false;
    }
#endif

    return ended;
}

static void processWait(Process* process, char* output, size_t size, size_t* length, s32* code)
{
    while(!processPoll(process, output, size, length, code))
    {
#if defined(_WIN32)
        Sleep(1);
#else
        usleep(1000);
#endif
    }
}

static void processKill(Process* process)
{
    if(!process->running)
        return;

#if defined(_WIN32)
    TerminateProcess(process->process, 1);
#else
    kill(process->pid, SIGKILL);
#endif

    char output[16];
    size_t length = 0;
    s32 code = 0;
    processWait(process, output, sizeof output, &length, &code);
}

// The compiler's messages without the folder they were made in.
static void dropFolder(char* output, const char* folder)
{
    char prefix[1100];

    if(!pathOf(prefix, sizeof prefix, folder, ""))
        return;

    const size_t size = strlen(prefix);

    for(char* at = strstr(output, prefix); at; at = strstr(at, prefix))
        memmove(at, at + size, strlen(at + size) + 1);
}

// text into out, cut to fit
static void copyText(char* out, size_t size, const char* text)
{
    if(!size)
        return;

    const size_t length = MIN(strlen(text), size - 1);
    memcpy(out, text, length);
    out[length] = '\0';
}

struct CCompileJob
{
    char folder[1024];
    CSource sources[CCOMPILE_FILES]; // names only: the texts are written
    s32 count;
    u64 hash;
    Process process;
    char output[16 * 1024];
    size_t length;
    s32 code;
    bool ended;
};

static void dropJob(CCompileJob* job)
{
    removeFolder(job->folder, job->sources, job->count);
    free(job);
}

// Starts clang on the files of the folder.
static bool startCompiler(CCompileJob* job)
{
    const char* argv[CCOMPILE_FILES + 32];
    s32 argc = 0;
    char include[1100], out[1100];
    static char paths[CCOMPILE_FILES + 1][1100];

    include[0] = '-', include[1] = 'I';
    memcpy(include + 2, job->folder, MIN(strlen(job->folder) + 1, sizeof include - 2));
    include[sizeof include - 1] = '\0';
    pathOf(out, sizeof out, job->folder, "cart.wasm");

    argv[argc++] = compilerName();

    for(size_t i = 0; i < sizeof CompileFlags / sizeof CompileFlags[0]; i++)
        argv[argc++] = CompileFlags[i];

    argv[argc++] = include;
    argv[argc++] = "-o";
    argv[argc++] = out;

    s32 files = 0;

    for(s32 i = 0; i < job->count; i++)
        if(!job->sources[i].header)
        {
            pathOf(paths[files], sizeof paths[files], job->folder, job->sources[i].name);
            argv[argc++] = paths[files++];
        }

    pathOf(paths[files], sizeof paths[files], job->folder, "tic80.c");
    argv[argc++] = paths[files];
    argv[argc] = NULL;

    if(processStart(&job->process, argv))
        return true;

    snprintf(job->output, sizeof job->output, "can't run %s: C needs clang, with the wasm32 target and wasm-ld (or set TIC80_CLANG)", compilerName());
    return false;
}

// A job on these sources, its files written: NULL when it can't start, and
// output says why.
static CCompileJob* beginJob(const CSource* sources, s32 count, u64 hash, char* output, size_t size)
{
    CCompileJob* job = calloc(1, sizeof(CCompileJob));

    if(!job)
    {
        snprintf(output, size, "out of memory");
        return NULL;
    }

    if(!makeFolder(job->folder, sizeof job->folder))
    {
        free(job);
        snprintf(output, size, "can't make a folder for the compiler");
        return NULL;
    }

    job->count = count;
    job->hash = hash;

    bool ok = writeFile(job->folder, "tic80.h", NULL, Tic80H, sizeof Tic80H - 1) &&
              writeFile(job->folder, "tic80.c", NULL, Tic80C, sizeof Tic80C - 1);

    for(s32 i = 0; i < count; i++)
    {
        job->sources[i] = sources[i];
        job->sources[i].text = NULL;

        if(ok)
        {
            // the compiler names the cart's lines
            char head[64];
            snprintf(head, sizeof head, "#line %i \"cart\"\n", sources[i].firstLine + 1);
            ok = writeFile(job->folder, sources[i].name, head, sources[i].text, (size_t)sources[i].size);
        }
    }

    if(!ok)
        snprintf(job->output, sizeof job->output, "can't write the files for the compiler");
    else if(startCompiler(job))
        return job;

    copyText(output, size, job->output);
    dropJob(job);
    return NULL;
}

CCompileJob* ccompile_begin(const tic_cartridge* cart, const tic_script* main, char* output, size_t size)
{
    CSource sources[CCOMPILE_FILES];
    const s32 count = ccompile_sources(cart->code.data, main, sources, CCOMPILE_FILES);

    output[0] = '\0';

    if(ccompile_check(sources, count, output, size))
        return NULL;

    return beginJob(sources, count, ccompile_hash(sources, count), output, size);
}

bool ccompile_poll(CCompileJob* job)
{
    if(!job->ended)
        job->ended = processPoll(&job->process, job->output, sizeof job->output, &job->length, &job->code);

    return job->ended;
}

bool ccompile_end(CCompileJob* job, tic_cartridge* cart, const tic_script* main, char* output, size_t size)
{
    if(!job->ended)
    {
        processWait(&job->process, job->output, sizeof job->output, &job->length, &job->code);
        job->ended = true;
    }

    dropFolder(job->output, job->folder);
    bool ok = job->code == 0;

    // the cart changed while it compiled: this module is not of it
    if(ok && cart)
    {
        CSource sources[CCOMPILE_FILES];
        const s32 count = ccompile_sources(cart->code.data, main, sources, CCOMPILE_FILES);

        if(ccompile_hash(sources, count) != job->hash)
        {
            snprintf(job->output, sizeof job->output, "the C changed while it compiled: run it again");
            ok = false;
        }
    }

    if(ok && cart)
    {
        char path[1100];
        FILE* file = pathOf(path, sizeof path, job->folder, "cart.wasm") ? fopen(path, "rb") : NULL;
        static u8 module[TIC_BINARY_SIZE];
        s32 moduleSize = file ? (s32)fread(module, 1, sizeof module, file) : 0;
        const bool whole = file && feof(file);

        if(file)
            fclose(file);

        moduleSize = whole ? ccompile_add_hash(module, moduleSize, (s32)sizeof module, job->hash) : 0;

        if(moduleSize)
        {
            memcpy(cart->binary.data, module, moduleSize);
            cart->binary.size = moduleSize;
        }
        else
        {
            snprintf(job->output, sizeof job->output, "the compiled cart is over %i KB", TIC_BINARY_SIZE / 1024);
            ok = false;
        }
    }

    copyText(output, size, job->output);
    dropJob(job);
    return ok;
}

void ccompile_cancel(CCompileJob* job)
{
    if(!job)
        return;

    processKill(&job->process);
    dropJob(job);
}

bool ccompile_run(tic_cartridge* cart, const tic_script* main, char* output, size_t size)
{
    CCompileJob* job = ccompile_begin(cart, main, output, size);
    return job && ccompile_end(job, cart, main, output, size);
}

bool ccompile_available(void)
{
    // a module compiled once tells: clang, its wasm32 target and wasm-ld
    static s32 known = -1;

    if(known < 0)
    {
        static char output[1024];
        static const char Probe[] = "int probe;\n";
        const CSource source = {.name = "main.c", .text = Probe, .size = sizeof Probe - 1};
        CCompileJob* job = beginJob(&source, 1, 0, output, sizeof output);

        known = job && ccompile_end(job, NULL, NULL, output, sizeof output);
    }

    return known == 1;
}

#else

struct CCompileJob
{
    int unused;
};

CCompileJob* ccompile_begin(const tic_cartridge* cart, const tic_script* main, char* output, size_t size)
{
    (void)cart;
    (void)main;
    snprintf(output, size, "C compiles on a PC only: this cart runs the module it came with");
    return NULL;
}

bool ccompile_poll(CCompileJob* job)
{
    (void)job;
    return true;
}

bool ccompile_end(CCompileJob* job, tic_cartridge* cart, const tic_script* main, char* output, size_t size)
{
    (void)job;
    return ccompile_run(cart, main, output, size);
}

void ccompile_cancel(CCompileJob* job)
{
    (void)job;
}

bool ccompile_run(tic_cartridge* cart, const tic_script* main, char* output, size_t size)
{
    (void)cart;
    (void)main;
    snprintf(output, size, "C compiles on a PC only: this cart runs the module it came with");
    return false;
}

bool ccompile_available(void)
{
    return false;
}

#endif
