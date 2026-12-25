/* A language server that is only good for the tests: it speaks the little of
 * the protocol the client uses and publishes a problem for each line with BAD
 * (an error), WARN (a warning) or UNUSED (a hint, `unused-local`). Target
 * lsp-fake-server in cmake/tests.cmake, started by lsp-test and by the editor's
 * test as the server.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#endif

// --- The fake server ----------------------------------------------------------

static char* readMessage(void)
{
    char line[256];
    long length = -1;

    while(fgets(line, sizeof line, stdin))
    {
        if(!strncmp(line, "Content-Length:", 15))
            length = atol(line + 15);

        if(line[0] == '\r' || line[0] == '\n')
            break;
    }

    if(length < 0)
        return NULL;

    char* body = malloc((size_t)length + 1);

    if(!body || fread(body, 1, (size_t)length, stdin) != (size_t)length)
        return NULL;

    body[length] = 0;
    return body;
}

static void writeMessage(const char* body)
{
    printf("Content-Length: %zu\r\n\r\n%s", strlen(body), body);
    fflush(stdout);
}

// What a line of the text asks the server to say.
static void publishFor(const char* uri, const char* text)
{
    char out[8192];
    size_t used = (size_t)snprintf(out, sizeof out, "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/publishDiagnostics\",\"params\":{\"uri\":\"%s\",\"diagnostics\":[", uri);
    bool first = true;
    int line = 0;

    for(const char* at = text; *at;)
    {
        const char* end = strstr(at, "\\n");
        size_t length = end ? (size_t)(end - at) : strlen(at);
        char row[512];
        snprintf(row, sizeof row, "%.*s", (int)length, at);

        const char* hit = strstr(row, "BAD");
        int severity = 1;
        const char* code = "bad";

        if(!hit)
            hit = strstr(row, "WARN"), severity = 2, code = "warn";

        if(!hit)
            hit = strstr(row, "UNUSED"), severity = 4, code = "unused-local";

        if(hit)
        {
            used += (size_t)snprintf(out + used, sizeof out - used,
                                     "%s{\"range\":{\"start\":{\"line\":%d,\"character\":%d},\"end\":{\"line\":%d,\"character\":%d}},\"severity\":%d,\"code\":\"%s\",\"message\":\"%s here\"}",
                                     first ? "" : ",", line, (int)(hit - row), line, (int)(hit - row) + 3, severity, code, code);
            first = false;
        }

        line++;
        at = end ? end + 2 : at + length;
    }

    snprintf(out + used, sizeof out - used, "]}}");
    writeMessage(out);
}

int main(void)
{
#if defined(_WIN32)
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif

    char* message;

    while((message = readMessage()))
    {
        if(strstr(message, "\"method\":\"initialize\""))
        {
            writeMessage("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"capabilities\":{\"textDocumentSync\":1}}}");

            // a request of the server's: the client answers it and goes on
            writeMessage("{\"jsonrpc\":\"2.0\",\"id\":77,\"method\":\"client/registerCapability\",\"params\":{\"registrations\":[]}}");
        }
        else if(strstr(message, "\"method\":\"textDocument/didOpen\"") || strstr(message, "\"method\":\"textDocument/didChange\""))
        {
            const char* uriAt = strstr(message, "\"uri\":\"");
            const char* textAt = strstr(message, "\"text\":\"");

            if(uriAt && textAt)
            {
                char uri[200];
                snprintf(uri, sizeof uri, "%s", uriAt + 7);
                *strchr(uri, '"') = 0;

                // the text stays escaped, \n and all: a line is what ends in \n
                char* text = strdup(textAt + 8);
                char* end = strstr(text, "\"}");

                if(end)
                    *end = 0;

                publishFor(uri, text);
                free(text);
            }
        }
        else if(strstr(message, "\"method\":\"shutdown\""))
            writeMessage("{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":null}");
        else if(strstr(message, "\"method\":\"exit\""))
        {
            free(message);
            return 0;
        }

        free(message);
    }

    return 0;
}

