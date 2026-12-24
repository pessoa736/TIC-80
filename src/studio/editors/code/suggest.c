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

#include "suggest.h"
#include "api.h"
#include "defines.h"
#include "script.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// --- The API ------------------------------------------------------------------

typedef struct
{
    const char* name;
    const char* detail;

} ApiName;

static const ApiName ApiNames[] = {
#define TIC_CALLBACK_DEF(name, sig, ...) {#name, sig},
    TIC_CALLBACK_LIST(TIC_CALLBACK_DEF)
#undef TIC_CALLBACK_DEF

#define TIC_API_DEF(name, sig, ...) {#name, sig},
        TIC_API_LIST(TIC_API_DEF)
#undef TIC_API_DEF
};

static bool isApiName(const tic_script* script, const char* name, s32 size)
{
    if(script && script->api_keywordsCount > 0)
    {
        for(s32 i = 0; i < script->api_keywordsCount; i++)
            if((s32)strlen(script->api_keywords[i]) == size && memcmp(script->api_keywords[i], name, size) == 0)
                return true;

        return false;
    }

    for(s32 i = 0; i < (s32)COUNT_OF(ApiNames); i++)
        if((s32)strlen(ApiNames[i].name) == size && memcmp(ApiNames[i].name, name, size) == 0)
            return true;

    return false;
}

static bool isKeyword(const tic_script* script, const char* name, s32 size)
{
    if(!script)
        return false;

    for(s32 i = 0; i < script->keywordsCount; i++)
        if((s32)strlen(script->keywords[i]) == size && memcmp(script->keywords[i], name, size) == 0)
            return true;

    return false;
}

// --- Reading the text -----------------------------------------------------------

static bool identStart(char c)
{
    return isalpha((u8)c) || c == '_';
}

static bool identChar(const tic_script* script, char c)
{
    if(script && script->lang_isalnum)
        return script->lang_isalnum((u8)c);

    return isalnum((u8)c) || c == '_';
}

static bool startsWith(const char* pos, const char* end, const char* token)
{
    if(!token || !*token)
        return false;

    const size_t size = strlen(token);

    return (size_t)(end - pos) >= size && memcmp(pos, token, size) == 0;
}

// The first place `token` starts in [pos, end), or `end`.
static const char* findToken(const char* pos, const char* end, const char* token)
{
    if(!token || !*token)
        return end;

    for(; pos < end; pos++)
        if(startsWith(pos, end, token))
            return pos;

    return end;
}

static const char* skipBlank(const char* pos, const char* end)
{
    while(pos < end && (*pos == ' ' || *pos == '\t'))
        pos++;

    return pos;
}

typedef struct
{
    Suggest* suggest;
    const tic_script* script;
    s32 file;
    s16* table; // the names by hash, an index into the entries or -1

} Scan;

enum
{
    TableSize = 4096, // a power of two, over twice the entries
};

static u32 hashName(const char* name, s32 size)
{
    u32 hash = 2166136261u;

    for(s32 i = 0; i < size; i++)
        hash = (hash ^ (u8)name[i]) * 16777619u;

    return hash;
}

static s32 kindRank(s32 kind)
{
    switch(kind)
    {
        case SuggestType: return 3;
        case SuggestFunc: return 2;
        default: return 1;
    }
}

static void addName(Scan* scan, const char* name, s32 size, SuggestKind kind, bool member)
{
    // short names are not worth a box, and a long one does not fit it
    if(size < SUGGEST_MIN_WORD + 1 || size >= SUGGEST_NAME)
        return;

    Suggest* suggest = scan->suggest;
    u32 slot = hashName(name, size) & (TableSize - 1);

    for(;; slot = (slot + 1) & (TableSize - 1))
    {
        const s32 found = scan->table[slot];

        if(found < 0)
            break;

        SuggestEntry* entry = &suggest->entries[found];

        if((s32)strlen(entry->name) == size && memcmp(entry->name, name, size) == 0)
        {
            // what the name is the most: a type over a function over a variable
            if(kindRank(kind) > kindRank(entry->kind))
                entry->kind = (u8)kind;

            if(member)
                entry->member = 1;

            return;
        }
    }

    if(suggest->count >= SUGGEST_ENTRIES)
        return;

    SuggestEntry* entry = &suggest->entries[suggest->count];

    memcpy(entry->name, name, (size_t)size);
    entry->name[size] = '\0';
    entry->kind = (u8)kind;
    entry->member = member ? 1 : 0;
    entry->file = (u8)scan->file;

    scan->table[slot] = (s16)suggest->count++;
}

static bool wordAt(const char* pos, const char* end, const char* word)
{
    const size_t size = strlen(word);

    return startsWith(pos, end, word) && (pos + size >= end || (!isalnum((u8)pos[size]) && pos[size] != '_'));
}

// What an `=` assigns when it is a function: `function`, `fn`, or an arrow's `(...) =>`.
static bool functionAfterEquals(const char* pos, const char* end)
{
    pos = skipBlank(pos, end);

    if(wordAt(pos, end, "function") || wordAt(pos, end, "fn") || wordAt(pos, end, "func") || wordAt(pos, end, "lambda") ||
       wordAt(pos, end, "async"))
        return true;

    if(pos < end && *pos == '(')
    {
        s32 depth = 0;
        const char* limit = pos + 200 < end ? pos + 200 : end;

        for(; pos < limit; pos++)
        {
            if(*pos == '(')
                depth++;
            else if(*pos == ')' && --depth == 0)
            {
                pos = skipBlank(pos + 1, end);
                return startsWith(pos, end, "=>");
            }
            else if(*pos == '\n')
                break;
        }
    }

    return false;
}

// The names an annotation comment declares: `@class Name`, `@alias Name`, `@enum Name`, `@typedef {T} Name`.
static void scanComment(Scan* scan, const char* pos, const char* end)
{
    static const char* const Tags[] = {"@class", "@alias", "@enum", "@typedef", "@interface"};

    for(s32 i = 0; i < (s32)COUNT_OF(Tags); i++)
    {
        for(const char* at = findToken(pos, end, Tags[i]); at < end; at = findToken(at + 1, end, Tags[i]))
        {
            const char* name = skipBlank(at + strlen(Tags[i]), end);

            if(name < end && *name == '{')
            {
                const char* close = memchr(name, '}', (size_t)(end - name));

                if(!close)
                    continue;

                name = skipBlank(close + 1, end);
            }

            const char* stop = name;

            while(stop < end && (identChar(scan->script, *stop) || *stop == '.'))
                stop++;

            if(stop > name && identStart(*name))
                addName(scan, name, (s32)(stop - name), SuggestType, false);
        }
    }
}

static bool isFunctionKeyword(const char* word, s32 size)
{
    static const char* const Words[] = {"function", "def", "fn", "func", "fun", "proc", "defn", "sub", "method"};

    for(s32 i = 0; i < (s32)COUNT_OF(Words); i++)
        if((s32)strlen(Words[i]) == size && memcmp(Words[i], word, size) == 0)
            return true;

    return false;
}

static bool isTypeKeyword(const char* word, s32 size)
{
    static const char* const Words[] = {"class", "interface", "enum", "struct", "union", "namespace", "trait", "record"};

    for(s32 i = 0; i < (s32)COUNT_OF(Words); i++)
        if((s32)strlen(Words[i]) == size && memcmp(Words[i], word, size) == 0)
            return true;

    return false;
}

static void scanSource(Scan* scan, const SuggestSource* source)
{
    const tic_script* script = scan->script;
    const char* text = source->text;
    const char* end = text + source->size;
    const char* skipStart = text + source->skipStart;
    const char* skipEnd = text + source->skipEnd;
    const bool lua = script && script->name && strncmp(script->name, "lua", 3) == 0;
    const bool ts = script && script->name && strcmp(script->name, "ts") == 0;

    // after `function`, a name is a function; after `class`, a type
    bool pendingFunc = false;
    bool pendingType = false;

    const char* pos = text;

    while(pos < end && *pos)
    {
        if(pos >= skipStart && pos < skipEnd)
        {
            pos = skipEnd;
            continue;
        }

        const char c = *pos;

        if(script && startsWith(pos, end, script->blockCommentStart))
        {
            const char* close = findToken(pos + strlen(script->blockCommentStart), end, script->blockCommentEnd);

            scanComment(scan, pos, close);
            pos = close < end ? close + strlen(script->blockCommentEnd) : end;
            continue;
        }

        if(script && startsWith(pos, end, script->blockCommentStart2))
        {
            const char* close = findToken(pos + strlen(script->blockCommentStart2), end, script->blockCommentEnd2);

            scanComment(scan, pos, close);
            pos = close < end ? close + strlen(script->blockCommentEnd2) : end;
            continue;
        }

        if(script && startsWith(pos, end, script->blockStringStart))
        {
            const char* close = findToken(pos + strlen(script->blockStringStart), end, script->blockStringEnd);

            pos = close < end ? close + strlen(script->blockStringEnd) : end;
            continue;
        }

        if(script && startsWith(pos, end, script->singleComment))
        {
            const char* close = pos;

            while(close < end && *close != '\n')
                close++;

            scanComment(scan, pos, close);
            pos = close;
            continue;
        }

        const bool quote = script && script->stdStringStartEnd ? (c && strchr(script->stdStringStartEnd, c) != NULL)
                                                               : (c == '"' || c == '\'');

        if(quote)
        {
            // to the closing quote, or the end of the line: a quote being typed must not swallow the file
            for(pos++; pos < end && *pos != c && *pos != '\n'; pos++)
                if(*pos == '\\' && pos + 1 < end && pos[1] != '\n')
                    pos++;

            if(pos < end && *pos == c)
                pos++;

            continue;
        }

        if(isdigit((u8)c) || (c == '.' && pos + 1 < end && isdigit((u8)pos[1])))
        {
            while(pos < end && (isalnum((u8)*pos) || *pos == '.' || *pos == '_'))
                pos++;

            continue;
        }

        if(!identStart(c))
        {
            if(c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != '.' && c != ':')
                pendingFunc = pendingType = false;

            pos++;
            continue;
        }

        // a word
        const char* word = pos;

        while(pos < end && identChar(script, *pos))
            pos++;

        if(pos == word)
        {
            pos++;
            continue;
        }

        const s32 size = (s32)(pos - word);
        const char* before = word;

        while(before > text && (before[-1] == ' ' || before[-1] == '\t'))
            before--;

        const char prev = before > text ? before[-1] : '\0';
        const bool member = prev == '.' || (prev == ':' && lua) || (prev == '>' && before - 1 > text && before[-2] == '-');
        const char* after = skipBlank(pos, end);
        const char next = after < end ? *after : '\0';

        if(isKeyword(script, word, size))
        {
            pendingFunc = isFunctionKeyword(word, size);
            pendingType = isTypeKeyword(word, size);
            continue;
        }

        if(ts && wordAt(word, end, "type") && size == 4 && identStart(next))
        {
            pendingType = true;
            continue;
        }

        SuggestKind kind = SuggestVar;

        if(pendingType)
        {
            kind = SuggestType;
            pendingType = false;
        }
        else if(pendingFunc)
        {
            // `function a.b:c()`: a and b are objects, c is the function
            if(*pos == '.' || *pos == ':')
                kind = SuggestVar;
            else
            {
                kind = SuggestFunc;
                pendingFunc = false;
            }
        }
        else if(next == '(')
            kind = SuggestFunc;
        else if(next == '=' && after + 1 < end && after[1] != '=' && functionAfterEquals(after + 1, end))
            kind = SuggestFunc;

        addName(scan, word, size, kind, member);
    }
}

// --- The index --------------------------------------------------------------------

void suggest_init(Suggest* suggest)
{
    memset(suggest, 0, sizeof *suggest);
}

void suggest_free(Suggest* suggest)
{
    free(suggest->entries);
    memset(suggest, 0, sizeof *suggest);
}

u64 suggest_key(const tic_script* script, const SuggestSource* sources, s32 count)
{
    u64 hash = 1469598103934665603ull;

#define MIX(byte) hash = (hash ^ (u8)(byte)) * 1099511628211ull

    for(const char* p = script && script->name ? script->name : ""; *p; p++)
        MIX(*p);

    for(s32 i = 0; i < count; i++)
    {
        const SuggestSource* source = &sources[i];

        for(const char* p = source->name ? source->name : ""; *p; p++)
            MIX(*p);

        for(const char* p = source->script && source->script->name ? source->script->name : ""; *p; p++)
            MIX(*p);

        MIX(0xFF);

        // The word left out is not in the key: the caret moving within the same
        // text does not make a new index.
        for(s32 n = 0; n < 4; n++)
            MIX(source->size >> (8 * n));

        for(s32 n = 0; n < source->size; n++)
            MIX(source->text[n]);
    }

#undef MIX

    return hash;
}

void suggest_index(Suggest* suggest, const tic_script* script, const SuggestSource* sources, s32 count)
{
    const u64 key = suggest_key(script, sources, count);

    if(suggest->entries && suggest->key == key)
        return;

    if(!suggest->entries)
    {
        suggest->entries = calloc(SUGGEST_ENTRIES, sizeof(SuggestEntry));

        if(!suggest->entries)
            return;
    }

    s16* table = malloc(TableSize * sizeof(s16));

    if(!table)
        return;

    memset(table, 0xFF, TableSize * sizeof(s16));

    suggest->count = 0;
    suggest->fileCount = 0;
    suggest->key = key;

    for(s32 i = 0; i < count && suggest->fileCount < SUGGEST_FILES; i++)
    {
        const s32 file = suggest->fileCount++;

        if(sources[i].name)
            snprintf(suggest->files[file], sizeof suggest->files[file], "%s", sources[i].name);
        else
            suggest->files[file][0] = '\0';

        Scan scan = {.suggest = suggest, .script = sources[i].script ? sources[i].script : script, .file = file, .table = table};

        scanSource(&scan, &sources[i]);
    }

    free(table);
}

// --- Asking -----------------------------------------------------------------------

typedef struct
{
    Suggest* suggest;
    s32 scores[SUGGEST_LIST];

} Ranking;

// How well `name` completes `word`: 0 for not at all.
static s32 matchScore(const char* word, s32 size, const char* name)
{
    const s32 length = (s32)strlen(name);

    if(size == 0)
        return 500;

    if(length < size || (length == size && memcmp(name, word, size) == 0))
        return 0;

    if(memcmp(name, word, size) == 0)
        return 1000;

    bool prefix = true;

    for(s32 i = 0; i < size && prefix; i++)
        prefix = tolower((u8)name[i]) == tolower((u8)word[i]);

    if(prefix)
        return 900;

    // somewhere inside, as `move` in `player_move` or `Move` in `playerMove`: from three letters on
    for(s32 at = 1; size >= 3 && at + size <= length; at++)
    {
        bool same = true;

        for(s32 i = 0; i < size && same; i++)
            same = tolower((u8)name[at + i]) == tolower((u8)word[i]);

        if(same)
            return 300;
    }

    return 0;
}

static void offer(Ranking* ranking, const char* name, SuggestKind kind, const char* detail, const char* file, s32 score)
{
    Suggest* suggest = ranking->suggest;

    // the same name twice: the better one stays
    for(s32 i = 0; i < suggest->size; i++)
        if(strcmp(suggest->list[i].name, name) == 0)
        {
            if(ranking->scores[i] >= score)
                return;

            memmove(&suggest->list[i], &suggest->list[i + 1], sizeof(SuggestItem) * (size_t)(suggest->size - i - 1));
            memmove(&ranking->scores[i], &ranking->scores[i + 1], sizeof(s32) * (size_t)(suggest->size - i - 1));
            suggest->size--;
            break;
        }

    // where it goes: better scores first, then the name
    s32 at = 0;

    while(at < suggest->size &&
          (ranking->scores[at] > score || (ranking->scores[at] == score && strcmp(suggest->list[at].name, name) < 0)))
        at++;

    if(at >= SUGGEST_LIST)
        return;

    s32 last = suggest->size < SUGGEST_LIST ? suggest->size : SUGGEST_LIST - 1;

    memmove(&suggest->list[at + 1], &suggest->list[at], sizeof(SuggestItem) * (size_t)(last - at));
    memmove(&ranking->scores[at + 1], &ranking->scores[at], sizeof(s32) * (size_t)(last - at));

    SuggestItem* item = &suggest->list[at];

    snprintf(item->name, sizeof item->name, "%s", name);
    item->kind = kind;
    item->detail = detail;
    item->file = file;
    ranking->scores[at] = score;

    if(suggest->size < SUGGEST_LIST)
        suggest->size++;
}

s32 suggest_query(Suggest* suggest, const tic_script* script, const char* word, s32 size, bool member)
{
    Ranking ranking = {.suggest = suggest};

    suggest->size = 0;
    suggest->exact = false;

    // the word is a name of its own: the cart's, the language's or the API's
    for(s32 i = 0; size > 0 && !member && !suggest->exact && i < suggest->count; i++)
        suggest->exact = (s32)strlen(suggest->entries[i].name) == size && memcmp(suggest->entries[i].name, word, size) == 0;

    if(size > 0 && !member && !suggest->exact)
        suggest->exact = isKeyword(script, word, size) || isApiName(script, word, size);

    // what the cart uses comes first: its names, then the language's
    for(s32 i = 0; i < suggest->count; i++)
    {
        const SuggestEntry* entry = &suggest->entries[i];

        if(member && !entry->member)
            continue;

        const s32 score = matchScore(word, size, entry->name);

        if(!score)
            continue;

        // a name that is also the language's own is offered once, below
        if(!member && (isKeyword(script, entry->name, (s32)strlen(entry->name)) || isApiName(script, entry->name, (s32)strlen(entry->name))))
            continue;

        const s32 bonus = entry->kind == SuggestVar ? 50 : 60;
        const s32 far = entry->file ? 5 : 0;

        offer(&ranking, entry->name, (SuggestKind)entry->kind, NULL, suggest->files[entry->file],
              score + bonus - far - (s32)strlen(entry->name) / 4);
    }

    if(member)
        return suggest->size;

    if(script)
    {
        for(s32 i = 0; i < script->keywordsCount; i++)
        {
            const s32 score = matchScore(word, size, script->keywords[i]);

            if(score)
                offer(&ranking, script->keywords[i], SuggestKeyword, NULL, "", score + 20 - (s32)strlen(script->keywords[i]) / 4);
        }
    }

    if(script && script->api_keywordsCount > 0)
    {
        for(s32 i = 0; i < script->api_keywordsCount; i++)
        {
            const s32 score = matchScore(word, size, script->api_keywords[i]);

            if(score)
                offer(&ranking, script->api_keywords[i], SuggestApi, NULL, "", score + 40 - (s32)strlen(script->api_keywords[i]) / 4);
        }
    }
    else
    {
        for(s32 i = 0; i < (s32)COUNT_OF(ApiNames); i++)
        {
            const s32 score = matchScore(word, size, ApiNames[i].name);

            if(score)
                offer(&ranking, ApiNames[i].name, SuggestApi, ApiNames[i].detail, "", score + 40 - (s32)strlen(ApiNames[i].name) / 4);
        }
    }

    return suggest->size;
}
