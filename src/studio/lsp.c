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

#include "lsp.h"

#include <string.h>

#if defined(TIC_LSP)

#include "api.h"
#include "threads.h"

#define JSMN_STATIC
#include <jsmn.h>

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(_WIN32)
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
#endif

// --- Where the server is ------------------------------------------------------

static bool fileExists(const char* path)
{
    FILE* file = fopen(path, "rb");

    if(!file)
        return false;

    fclose(file);
    return true;
}

static void copyText(char* to, size_t size, const char* from)
{
    size_t length = strlen(from);

    if(length >= size)
        length = size - 1;

    memcpy(to, from, length);
    to[length] = 0;
}

bool lsp_find(const char* folder, char* out, s32 size)
{
    out[0] = 0;

#if defined(_WIN32)
    static const char Program[] = "lua-language-server.exe";
    static const char PathSeparator = ';';
#else
    static const char Program[] = "lua-language-server";
    static const char PathSeparator = ':';
#endif

    const char* named = getenv("TIC80_LUALS");

    if(named && *named)
    {
        copyText(out, (size_t)size, named);
        return fileExists(named);
    }

    char path[TYPECK_PATH];

    if(folder && *folder)
    {
        const size_t length = strlen(folder);
        snprintf(path, sizeof path, "%s%sluals/bin/%s", folder, folder[length - 1] == '/' || folder[length - 1] == '\\' ? "" : "/", Program);

        if(fileExists(path))
        {
            copyText(out, (size_t)size, path);
            return true;
        }
    }

    // the program of that name on the PATH
    const char* dirs = getenv("PATH");

    while(dirs && *dirs)
    {
        const char* end = strchr(dirs, PathSeparator);
        const size_t length = end ? (size_t)(end - dirs) : strlen(dirs);

        if(length && length < sizeof path - sizeof Program - 2)
        {
            memcpy(path, dirs, length);
            snprintf(path + length, sizeof path - length, "/%s", Program);

            if(fileExists(path))
            {
                copyText(out, (size_t)size, path);
                return true;
            }
        }

        dirs = end ? end + 1 : NULL;
    }

    copyText(out, (size_t)size, Program);
    return false;
}

// --- The client ---------------------------------------------------------------

enum
{
    LspProblemsPerFile = TYPECK_PROBLEMS,
    LspUri = 96,
};

typedef struct
{
    bool used;
    char name[TYPECK_FILE];
    char uri[LspUri];
    s32 version;
    char* text; // what the server has
    s32 count;
    TypeckProblem problems[LspProblemsPerFile];

} Doc;

typedef struct
{
    char* name;
    char* text;

} Held;

struct Lsp
{
    char program[TYPECK_PATH];
    char arg[TYPECK_PATH];
    char language[16];

    // the process and its pipes
#if defined(_WIN32)
    HANDLE process;
    HANDLE toServer;
    HANDLE fromServer;
#else
    pid_t pid;
    int toServer;
    int fromServer;
#endif
    bool alive;

    Lock lock;
    Signal signal;
    Lock writeLock;
    Signal writeSignal; // unused, a lock comes with its signal
    Thread writer;
    Thread reader;
    bool started;
    bool readerStarted;
    volatile bool quit;

    // the server has answered `initialize`
    bool ready;

    bool pending;
    Held request[TYPECK_FILES];
    s32 requestCount;
    char requestLevels[TYPECK_MESSAGE];

    // what a published diagnostic is shown as: `unused` 0 off, 1 warn, 2 error
    s32 unused;

    Doc docs[TYPECK_FILES];

    TypeckState state;
    u32 generation;
    char failure[TYPECK_MESSAGE];
};

// --- The process --------------------------------------------------------------

static bool spawnServer(Lsp* lsp)
{
#if defined(_WIN32)
    char line[2 * TYPECK_PATH + 16];
    snprintf(line, sizeof line, "\"%s\"%s%s%s", lsp->program, lsp->arg[0] ? " \"" : "", lsp->arg, lsp->arg[0] ? "\"" : "");

    SECURITY_ATTRIBUTES security = {sizeof security, NULL, TRUE};
    HANDLE inRead, inWrite, outRead, outWrite;

    if(!CreatePipe(&inRead, &inWrite, &security, 0))
        return false;

    if(!CreatePipe(&outRead, &outWrite, &security, 0))
    {
        CloseHandle(inRead);
        CloseHandle(inWrite);
        return false;
    }

    SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);

    HANDLE nul = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &security, OPEN_EXISTING, 0, NULL);

    STARTUPINFOA startup = {0};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = inRead;
    startup.hStdOutput = outWrite;
    startup.hStdError = nul != INVALID_HANDLE_VALUE ? nul : outWrite;

    PROCESS_INFORMATION info = {0};
    const BOOL started = CreateProcessA(NULL, line, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &startup, &info);

    CloseHandle(inRead);
    CloseHandle(outWrite);

    if(nul != INVALID_HANDLE_VALUE)
        CloseHandle(nul);

    if(!started)
    {
        CloseHandle(inWrite);
        CloseHandle(outRead);
        return false;
    }

    CloseHandle(info.hThread);
    lsp->process = info.hProcess;
    lsp->toServer = inWrite;
    lsp->fromServer = outRead;
#else
    int in[2], out[2];

    if(pipe(in) != 0)
        return false;

    if(pipe(out) != 0)
    {
        close(in[0]);
        close(in[1]);
        return false;
    }

    // a server that is gone must not end the studio with a broken pipe
    signal(SIGPIPE, SIG_IGN);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, in[0], 0);
    posix_spawn_file_actions_adddup2(&actions, out[1], 1);
    posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addclose(&actions, in[0]);
    posix_spawn_file_actions_addclose(&actions, in[1]);
    posix_spawn_file_actions_addclose(&actions, out[0]);
    posix_spawn_file_actions_addclose(&actions, out[1]);

    const char* argv[3] = {lsp->program, lsp->arg[0] ? lsp->arg : NULL, NULL};
    const int spawned = posix_spawnp(&lsp->pid, lsp->program, &actions, NULL, (char* const*)argv, environ);

    posix_spawn_file_actions_destroy(&actions);
    close(in[0]);
    close(out[1]);

    if(spawned != 0)
    {
        close(in[1]);
        close(out[0]);
        return false;
    }

    lsp->toServer = in[1];
    lsp->fromServer = out[0];
#endif

    lsp->alive = true;
    return true;
}

#if !defined(_WIN32)
static ssize_t read_(int fd, void* buffer, size_t size)
{
    return read(fd, buffer, size);
}
#endif

static s32 ioRead(Lsp* lsp, char* buffer, s32 size)
{
#if defined(_WIN32)
    DWORD read = 0;
    return ReadFile(lsp->fromServer, buffer, (DWORD)size, &read, NULL) && read ? (s32)read : -1;
#else
    for(;;)
    {
        const ssize_t read = read_(lsp->fromServer, buffer, (size_t)size);

        if(read < 0 && errno == EINTR)
            continue;

        return read > 0 ? (s32)read : -1;
    }
#endif
}

static bool ioWrite(Lsp* lsp, const char* data, size_t size)
{
    while(size)
    {
#if defined(_WIN32)
        DWORD written = 0;

        if(!WriteFile(lsp->toServer, data, (DWORD)size, &written, NULL) || !written)
            return false;
#else
        const ssize_t written = write(lsp->toServer, data, size);

        if(written < 0 && errno == EINTR)
            continue;

        if(written <= 0)
            return false;
#endif

        data += written;
        size -= (size_t)written;
    }

    return true;
}

static void closeServer(Lsp* lsp)
{
    if(!lsp->alive)
        return;

    lsp->alive = false;

#if defined(_WIN32)
    CloseHandle(lsp->toServer);
    TerminateProcess(lsp->process, 0);
    WaitForSingleObject(lsp->process, 2000);
    CloseHandle(lsp->process);
    CloseHandle(lsp->fromServer);
#else
    close(lsp->toServer);
    kill(lsp->pid, SIGTERM);

    // waited for if the host lets us: with SIGCHLD ignored it is already gone
    int status = 0;
    waitpid(lsp->pid, &status, 0);
    close(lsp->fromServer);
#endif
}

// --- The messages -------------------------------------------------------------

// A body into the server, with its header.
static bool sendBody(Lsp* lsp, const char* body, size_t size)
{
    char header[48];
    const int length = snprintf(header, sizeof header, "Content-Length: %zu\r\n\r\n", size);

    lockTake(&lsp->writeLock);
    const bool done = lsp->alive && ioWrite(lsp, header, (size_t)length) && ioWrite(lsp, body, size);
    lockGive(&lsp->writeLock);

    return done;
}

static bool sendText(Lsp* lsp, const char* body)
{
    return sendBody(lsp, body, strlen(body));
}

// A string of JSON, quoted: the text of a cart goes through here.
static char* quote(const char* text)
{
    size_t size = 3;

    for(const char* c = text; *c; c++)
        size += *c == '"' || *c == '\\' || (u8)*c < 0x20 ? 6 : 1;

    char* out = malloc(size);

    if(!out)
        return NULL;

    char* at = out;
    *at++ = '"';

    for(const char* c = text; *c; c++)
    {
        switch(*c)
        {
            case '"': *at++ = '\\'; *at++ = '"'; break;
            case '\\': *at++ = '\\'; *at++ = '\\'; break;
            case '\n': *at++ = '\\'; *at++ = 'n'; break;
            case '\r': *at++ = '\\'; *at++ = 'r'; break;
            case '\t': *at++ = '\\'; *at++ = 't'; break;
            default:
                if((u8)*c < 0x20)
                    at += sprintf(at, "\\u%04x", (u8)*c);
                else
                    *at++ = *c;
        }
    }

    *at++ = '"';
    *at = 0;
    return out;
}

// A notification with a text in it: `before` and `after` around the quoted text.
static void sendWithText(Lsp* lsp, const char* before, const char* text, const char* after)
{
    char* quoted = quote(text);

    if(!quoted)
        return;

    const size_t size = strlen(before) + strlen(quoted) + strlen(after) + 1;
    char* body = malloc(size);

    if(body)
    {
        snprintf(body, size, "%s%s%s", before, quoted, after);
        sendText(lsp, body);
        free(body);
    }

    free(quoted);
}

static void uriOf(const char* name, char* out, size_t size)
{
    size_t at = (size_t)snprintf(out, size, "file:///tic80/");

    for(const char* c = name; *c && at + 1 < size; c++)
        out[at++] = (*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || *c == '.' || *c == '-' || *c == '_' ? *c : '_';

    out[at] = 0;
}

// What LuaLS is told about TIC-80: the language, and the names the API puts in
// the global scope, so it does not call them undefined.
static void sendSettings(Lsp* lsp)
{
    static char body[16 * 1024];
    size_t used = (size_t)snprintf(body, sizeof body,
                                   "{\"jsonrpc\":\"2.0\",\"method\":\"workspace/didChangeConfiguration\",\"params\":{\"settings\":{\"Lua\":{"
                                   "\"runtime\":{\"version\":\"Lua 5.4\"},\"telemetry\":{\"enable\":false},"
                                   "\"workspace\":{\"checkThirdParty\":false},\"diagnostics\":{\"globals\":[");

    bool first = true;

#define ADD(name)                                                                                                        \
    used += (size_t)snprintf(body + used, sizeof body - used, "%s\"%s\"", first ? "" : ",", #name), first = false;
#define TIC_API_DEF(name, ...) ADD(name)
    TIC_API_LIST(TIC_API_DEF)
#undef TIC_API_DEF
#define TIC_CALLBACK_DEF(name, ...) ADD(name)
    TIC_CALLBACK_LIST(TIC_CALLBACK_DEF)
#undef TIC_CALLBACK_DEF
#undef ADD

    snprintf(body + used, sizeof body - used, "]}}}}}");
    sendText(lsp, body);
}

// --- What the server says -----------------------------------------------------

typedef struct
{
    const char* json;
    jsmntok_t* tokens;
    s32 count;

} Parsed;

// The index after the value at `i`, children and all.
static s32 skip(const Parsed* p, s32 i)
{
    s32 pending = 1;

    while(pending > 0 && i < p->count)
    {
        pending += p->tokens[i].size - 1;
        i++;
    }

    return i;
}

// The value of `key` in the object at `object`, or -1.
static s32 member(const Parsed* p, s32 object, const char* key)
{
    if(object < 0 || object >= p->count || p->tokens[object].type != JSMN_OBJECT)
        return -1;

    s32 i = object + 1;

    for(s32 pair = 0; pair < p->tokens[object].size; pair++)
    {
        const jsmntok_t* name = &p->tokens[i];

        if(name->type == JSMN_STRING && (size_t)(name->end - name->start) == strlen(key) && !strncmp(p->json + name->start, key, (size_t)(name->end - name->start)))
            return i + 1;

        i = skip(p, i + 1);
    }

    return -1;
}

static void tokenText(const Parsed* p, s32 i, char* out, size_t size)
{
    out[0] = 0;

    if(i < 0)
        return;

    size_t at = 0;

    for(s32 c = p->tokens[i].start; c < p->tokens[i].end && at + 1 < size; c++)
    {
        char ch = p->json[c];

        if(ch == '\\' && c + 1 < p->tokens[i].end)
        {
            ch = p->json[++c];

            switch(ch)
            {
                case 'n': case 'r': case 't': ch = ' '; break;
                case 'u': c += 4; ch = '?'; break;
                default: break;
            }
        }

        out[at++] = ch;
    }

    out[at] = 0;
}

static s32 tokenInt(const Parsed* p, s32 i)
{
    return i < 0 ? 0 : atoi(p->json + p->tokens[i].start);
}

static Doc* docOfUri(Lsp* lsp, const char* uri)
{
    for(s32 i = 0; i < TYPECK_FILES; i++)
        if(lsp->docs[i].used && !strcmp(lsp->docs[i].uri, uri))
            return &lsp->docs[i];

    return NULL;
}

static void publish(Lsp* lsp, const Parsed* p, s32 params)
{
    char uri[LspUri + 32];
    tokenText(p, member(p, params, "uri"), uri, sizeof uri);

    const s32 list = member(p, params, "diagnostics");

    lockTake(&lsp->lock);
    Doc* doc = docOfUri(lsp, uri);

    if(doc && list >= 0 && p->tokens[list].type == JSMN_ARRAY)
    {
        doc->count = 0;
        s32 i = list + 1;

        for(s32 n = 0; n < p->tokens[list].size; n++)
        {
            const s32 item = i;
            i = skip(p, i);

            const s32 start = member(p, member(p, item, "range"), "start");
            char code[48];
            tokenText(p, member(p, item, "code"), code, sizeof code);

            const s32 severity = tokenInt(p, member(p, item, "severity"));
            const bool unused = !strncmp(code, "unused", 6);

            // an error and a warning are shown; a hint is, for an unused name, when asked
            bool error = severity == 1;
            bool show = severity == 1 || severity == 2;

            if(unused)
            {
                show = lsp->unused != 0;
                error = lsp->unused == 2;
            }

            if(!show || doc->count >= LspProblemsPerFile)
                continue;

            TypeckProblem* problem = &doc->problems[doc->count++];
            copyText(problem->file, sizeof problem->file, doc->name);
            problem->line = tokenInt(p, member(p, start, "line")) + 1;
            problem->column = tokenInt(p, member(p, start, "character")) + 1;
            problem->error = error;
            tokenText(p, member(p, item, "message"), problem->message, sizeof problem->message);
        }

        lsp->state = TypeckIdle;
        lsp->generation++;
    }

    lockGive(&lsp->lock);
}

static void handle(Lsp* lsp, const char* json, s32 size)
{
    jsmn_parser parser;
    s32 capacity = 256;
    jsmntok_t* tokens = malloc((size_t)capacity * sizeof *tokens);
    s32 count;

    if(!tokens)
        return;

    for(;;)
    {
        jsmn_init(&parser);
        count = jsmn_parse(&parser, json, (size_t)size, tokens, (unsigned)capacity);

        if(count != JSMN_ERROR_NOMEM)
            break;

        capacity *= 2;
        jsmntok_t* bigger = realloc(tokens, (size_t)capacity * sizeof *tokens);

        if(!bigger)
        {
            free(tokens);
            return;
        }

        tokens = bigger;
    }

    if(count > 0 && tokens[0].type == JSMN_OBJECT)
    {
        const Parsed p = {json, tokens, count};
        const s32 id = member(&p, 0, "id");
        const s32 method = member(&p, 0, "method");

        char name[64];
        tokenText(&p, method, name, sizeof name);

        if(method >= 0 && !strcmp(name, "textDocument/publishDiagnostics"))
            publish(lsp, &p, member(&p, 0, "params"));
        else if(method >= 0 && id >= 0)
        {
            // a request of the server's: answered with nothing, so it goes on
            char reply[96];
            char number[24];
            tokenText(&p, id, number, sizeof number);
            snprintf(reply, sizeof reply, p.tokens[id].type == JSMN_STRING ? "{\"jsonrpc\":\"2.0\",\"id\":\"%s\",\"result\":null}" : "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":null}", number);
            sendText(lsp, reply);
        }
        else if(method < 0 && id >= 0 && tokenInt(&p, id) == 1)
        {
            // the answer to `initialize`
            lockTake(&lsp->lock);
            lsp->ready = true;
            signalSend(&lsp->signal);
            lockGive(&lsp->lock);
        }
    }

    free(tokens);
}

// The Content-Length in a header, 0 when it has none.
static s32 contentLength(const char* header, s32 size)
{
    static const char Name[] = "content-length:";

    for(s32 i = 0; i + (s32)sizeof Name - 1 <= size; i++)
    {
        s32 n = 0;

        while(Name[n] && tolower((u8)header[i + n]) == Name[n])
            n++;

        if(!Name[n])
            return atoi(header + i + n);
    }

    return 0;
}

// Reads the server's messages, `Content-Length: n` and a body, until it ends.
static THREAD_RESULT readLoop(void* data)
{
    Lsp* lsp = data;
    char* buffer = NULL;
    s32 capacity = 0;
    s32 have = 0;
    char chunk[4096];

    for(;;)
    {
        // the header ends at a blank line
        s32 headerEnd = -1;

        for(s32 i = 0; i + 3 < have; i++)
            if(!memcmp(buffer + i, "\r\n\r\n", 4))
            {
                headerEnd = i + 4;
                break;
            }

        s32 length = -1;

        if(headerEnd >= 0)
        {
            length = contentLength(buffer, headerEnd);
        }

        if(headerEnd >= 0 && length >= 0 && have >= headerEnd + length)
        {
            handle(lsp, buffer + headerEnd, length);
            memmove(buffer, buffer + headerEnd + length, (size_t)(have - headerEnd - length));
            have -= headerEnd + length;
            continue;
        }

        const s32 got = ioRead(lsp, chunk, sizeof chunk);

        if(got <= 0 || lsp->quit)
            break;

        if(have + got + 1 > capacity)
        {
            capacity = (have + got + 1) * 2;
            buffer = realloc(buffer, (size_t)capacity);

            if(!buffer)
                break;
        }

        memcpy(buffer + have, chunk, (size_t)got);
        have += got;
    }

    free(buffer);

    // the server went: whatever was waiting for it will not come
    lockTake(&lsp->lock);

    if(!lsp->quit && lsp->state != TypeckFailed)
    {
        lsp->state = TypeckFailed;
        lsp->generation++;
        copyText(lsp->failure, sizeof lsp->failure, "the language server stopped");
    }

    signalSend(&lsp->signal);
    lockGive(&lsp->lock);

    return THREAD_RETURN;
}

// --- The writer ---------------------------------------------------------------

static void fail(Lsp* lsp, const char* what)
{
    lockTake(&lsp->lock);
    lsp->state = TypeckFailed;
    lsp->generation++;
    copyText(lsp->failure, sizeof lsp->failure, what);
    lockGive(&lsp->lock);
}

static void closeDoc(Lsp* lsp, Doc* doc)
{
    char body[LspUri + 160];
    snprintf(body, sizeof body, "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didClose\",\"params\":{\"textDocument\":{\"uri\":\"%s\"}}}", doc->uri);
    sendText(lsp, body);

    lockTake(&lsp->lock);
    free(doc->text);
    *doc = (Doc){0};
    lockGive(&lsp->lock);
}

// The documents of a request into the server: new ones opened, changed ones
// sent whole, the ones that are not in it any more closed.
static void syncDocs(Lsp* lsp, const Held* files, s32 count)
{
    for(s32 d = 0; d < TYPECK_FILES; d++)
    {
        Doc* doc = &lsp->docs[d];
        bool wanted = false;

        for(s32 i = 0; doc->used && i < count; i++)
            wanted |= !strcmp(files[i].name, doc->name);

        if(doc->used && !wanted)
            closeDoc(lsp, doc);
    }

    for(s32 i = 0; i < count; i++)
    {
        Doc* doc = NULL;

        for(s32 d = 0; d < TYPECK_FILES; d++)
            if(lsp->docs[d].used && !strcmp(lsp->docs[d].name, files[i].name))
                doc = &lsp->docs[d];

        char before[LspUri + 220];

        if(!doc)
        {
            for(s32 d = 0; d < TYPECK_FILES && !doc; d++)
                if(!lsp->docs[d].used)
                    doc = &lsp->docs[d];

            if(!doc)
                continue;

            lockTake(&lsp->lock);
            doc->used = true;
            doc->version = 1;
            copyText(doc->name, sizeof doc->name, files[i].name);
            uriOf(doc->name, doc->uri, sizeof doc->uri);
            doc->text = malloc(strlen(files[i].text) + 1);

            if(doc->text)
                strcpy(doc->text, files[i].text);

            lockGive(&lsp->lock);

            snprintf(before, sizeof before,
                     "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":{\"uri\":\"%s\",\"languageId\":\"%s\",\"version\":1,\"text\":",
                     doc->uri, lsp->language);
            sendWithText(lsp, before, files[i].text, "}}}");
        }
        else if(!doc->text || strcmp(doc->text, files[i].text))
        {
            free(doc->text);
            doc->text = malloc(strlen(files[i].text) + 1);

            if(doc->text)
                strcpy(doc->text, files[i].text);

            snprintf(before, sizeof before,
                     "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didChange\",\"params\":{\"textDocument\":{\"uri\":\"%s\",\"version\":%d},\"contentChanges\":[{\"text\":",
                     doc->uri, ++doc->version);
            sendWithText(lsp, before, files[i].text, "}]}}");
        }
    }
}

static THREAD_RESULT writeLoop(void* data)
{
    Lsp* lsp = data;

    if(!spawnServer(lsp))
    {
        fail(lsp, "the language server would not start");
        return THREAD_RETURN;
    }

    lsp->readerStarted = threadStart(&lsp->reader, readLoop, lsp);

    sendText(lsp, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"processId\":null,\"rootUri\":null,"
                  "\"capabilities\":{\"textDocument\":{\"publishDiagnostics\":{}}}}}");

    lockTake(&lsp->lock);

    while(!lsp->ready && !lsp->quit && lsp->state != TypeckFailed)
        signalWait(&lsp->signal, &lsp->lock);

    const bool go = lsp->ready && !lsp->quit;
    lockGive(&lsp->lock);

    if(go)
    {
        sendText(lsp, "{\"jsonrpc\":\"2.0\",\"method\":\"initialized\",\"params\":{}}");
        sendSettings(lsp);
    }

    while(go)
    {
        Held files[TYPECK_FILES];
        s32 count;
        char levels[TYPECK_MESSAGE];

        lockTake(&lsp->lock);

        while(!lsp->pending && !lsp->quit && lsp->state != TypeckFailed)
            signalWait(&lsp->signal, &lsp->lock);

        if(lsp->quit || lsp->state == TypeckFailed)
        {
            lockGive(&lsp->lock);
            break;
        }

        memcpy(files, lsp->request, sizeof files);
        memset(lsp->request, 0, sizeof lsp->request);
        count = lsp->requestCount;
        lsp->requestCount = 0;
        lsp->pending = false;
        copyText(levels, sizeof levels, lsp->requestLevels);

        // the level of an unused name: asked for in the cart's `check:` line
        lsp->unused = 0;

        for(const char* at = strstr(levels, "unused"); at; at = NULL)
        {
            const char* value = strchr(at, '=');

            if(value)
            {
                while(*++value == ' ')
                    ;

                lsp->unused = !strncmp(value, "warn", 4) ? 1 : !strncmp(value, "error", 5) ? 2 : 0;
            }
        }

        lsp->state = TypeckWorking;
        lockGive(&lsp->lock);

        syncDocs(lsp, files, count);

        for(s32 i = 0; i < count; i++)
        {
            free(files[i].name);
            free(files[i].text);
        }
    }

    if(lsp->alive)
    {
        sendText(lsp, "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"shutdown\"}");
        sendText(lsp, "{\"jsonrpc\":\"2.0\",\"method\":\"exit\"}");
    }

    return THREAD_RETURN;
}

// --- The API ------------------------------------------------------------------

bool lsp_supported(void)
{
    return true;
}

Lsp* lsp_new(const char* program, const char* arg, const char* language)
{
    Lsp* lsp = calloc(1, sizeof *lsp);

    if(!lsp)
        return NULL;

    copyText(lsp->program, sizeof lsp->program, program ? program : "");
    copyText(lsp->arg, sizeof lsp->arg, arg ? arg : "");
    copyText(lsp->language, sizeof lsp->language, language ? language : "lua");

    lockInit(&lsp->lock, &lsp->signal);
    lockInit(&lsp->writeLock, &lsp->writeSignal);

    return lsp;
}

void lsp_free(Lsp* lsp)
{
    if(!lsp)
        return;

    lockTake(&lsp->lock);
    lsp->quit = true;
    signalSend(&lsp->signal);
    lockGive(&lsp->lock);

    if(lsp->started)
    {
        threadJoin(lsp->writer);
        closeServer(lsp);
    }

    if(lsp->readerStarted)
        threadJoin(lsp->reader);

    for(s32 i = 0; i < TYPECK_FILES; i++)
    {
        free(lsp->request[i].name);
        free(lsp->request[i].text);
        free(lsp->docs[i].text);
    }

    lockFree(&lsp->lock, &lsp->signal);
    lockFree(&lsp->writeLock, &lsp->writeSignal);
    free(lsp);
}

void lsp_request(Lsp* lsp, const TypeckFile* files, s32 count, const char* levels)
{
    if(!lsp || count <= 0)
        return;

    if(count > TYPECK_FILES)
        count = TYPECK_FILES;

    lockTake(&lsp->lock);

    for(s32 i = 0; i < TYPECK_FILES; i++)
    {
        free(lsp->request[i].name);
        free(lsp->request[i].text);
        lsp->request[i].name = lsp->request[i].text = NULL;
    }

    for(s32 i = 0; i < count; i++)
    {
        lsp->request[i].name = dupText(files[i].name);
        lsp->request[i].text = dupText(files[i].text);
    }

    copyText(lsp->requestLevels, sizeof lsp->requestLevels, levels ? levels : "");
    lsp->requestCount = count;
    lsp->pending = true;

    if(lsp->state != TypeckFailed)
        lsp->state = TypeckWorking;

    if(!lsp->started)
        lsp->started = threadStart(&lsp->writer, writeLoop, lsp);

    signalSend(&lsp->signal);
    lockGive(&lsp->lock);
}

void lsp_take(Lsp* lsp, TypeckResult* out)
{
    memset(out, 0, sizeof *out);

    if(!lsp)
        return;

    lockTake(&lsp->lock);
    out->state = lsp->state;
    out->generation = lsp->generation;
    copyText(out->failure, sizeof out->failure, lsp->failure);

    for(s32 d = 0; d < TYPECK_FILES; d++)
        for(s32 i = 0; lsp->docs[d].used && i < lsp->docs[d].count && out->count < TYPECK_PROBLEMS; i++)
            out->problems[out->count++] = lsp->docs[d].problems[i];

    lockGive(&lsp->lock);
}

#else

// A build with no processes to start: the editor asks and is told there is no
// server.

bool lsp_supported(void)
{
    return false;
}

bool lsp_find(const char* folder, char* out, s32 size)
{
    (void)folder;
    (void)size;
    out[0] = 0;
    return false;
}

Lsp* lsp_new(const char* program, const char* arg, const char* language)
{
    (void)program;
    (void)arg;
    (void)language;
    return NULL;
}

void lsp_free(Lsp* lsp)
{
    (void)lsp;
}

void lsp_request(Lsp* lsp, const TypeckFile* files, s32 count, const char* levels)
{
    (void)lsp;
    (void)files;
    (void)count;
    (void)levels;
}

void lsp_take(Lsp* lsp, TypeckResult* out)
{
    (void)lsp;
    memset(out, 0, sizeof *out);
}

#endif
