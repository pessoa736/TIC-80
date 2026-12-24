/* The suggestion box's model links with nothing else: this file builds
 * suggest.c alone, so the index, the ranking and the API names are driven
 * without the editor, the studio or a screen.
 *
 * Target code-suggest-test in cmake/tests.cmake.
 */
#include "studio/editors/code/suggest.h"
#include "script.h"

#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static Suggest S;

static bool isAlnum(char c)
{
    return isalnum((u8)c) || c == '_';
}

static const char* LuaKeywords[] = {"function", "local", "end", "if", "then", "return", "for", "do"};
static const char* TsKeywords[] = {"function", "const", "let", "class", "interface", "enum", "return", "if"};

static const tic_script Lua = {
    .name = "lua",
    .singleComment = "--",
    .blockCommentStart = "--[[",
    .blockCommentEnd = "]]",
    .blockStringStart = "[[",
    .blockStringEnd = "]]",
    .stdStringStartEnd = "\"'",
    .keywords = LuaKeywords,
    .keywordsCount = COUNT_OF(LuaKeywords),
    .lang_isalnum = isAlnum,
};

static const tic_script Ts = {
    .name = "ts",
    .singleComment = "//",
    .blockCommentStart = "/*",
    .blockCommentEnd = "*/",
    .stdStringStartEnd = "\"'",
    .keywords = TsKeywords,
    .keywordsCount = COUNT_OF(TsKeywords),
    .lang_isalnum = isAlnum,
};

// The index of one text, with `skip` left out as the caret's word.
static void indexOne(const tic_script* script, const char* text, const char* skip)
{
    SuggestSource source = {.text = text, .size = (s32)strlen(text)};

    if(skip)
    {
        // the last one: the caret's word is the one being typed
        const char* at = NULL;

        for(const char* p = strstr(text, skip); p; p = strstr(p + 1, skip))
            at = p;

        assert(at);
        source.skipStart = (s32)(at - text);
        source.skipEnd = source.skipStart + (s32)strlen(skip);
    }

    suggest_index(&S, script, &source, 1);
}

static const SuggestItem* find(const char* name)
{
    for(s32 i = 0; i < S.size; i++)
        if(strcmp(S.list[i].name, name) == 0)
            return &S.list[i];

    return NULL;
}

static s32 rank(const char* name)
{
    for(s32 i = 0; i < S.size; i++)
        if(strcmp(S.list[i].name, name) == 0)
            return i;

    return -1;
}

static void testNames(void)
{
    indexOne(&Lua,
             "local player_x = 10\n"
             "local function update_enemies(dt)\n  return dt\nend\n"
             "draw_enemy = function(e) end\n"
             "-- ghost_name in a comment\n"
             "local s = \"ghost_string\"\n"
             "function TIC() update_enemies(1) end\n",
             NULL);

    suggest_query(&S, &Lua, "upd", 3, false);
    assert(S.size >= 1);
    assert(strcmp(S.list[0].name, "update_enemies") == 0);
    assert(S.list[0].kind == SuggestFunc);

    suggest_query(&S, &Lua, "pla", 3, false);
    assert(strcmp(S.list[0].name, "player_x") == 0);
    assert(S.list[0].kind == SuggestVar);

    // `name = function` is a function too
    suggest_query(&S, &Lua, "dra", 3, false);
    assert(find("draw_enemy") && find("draw_enemy")->kind == SuggestFunc);

    // what a comment or a string holds is not a name of the cart
    suggest_query(&S, &Lua, "gho", 3, false);
    assert(S.size == 0);

    puts("names ok");
}

static void testSkip(void)
{
    // the word under the caret does not offer itself
    indexOne(&Lua, "local speed = 1\nlocal spe", "spe");
    suggest_query(&S, &Lua, "spe", 3, false);
    assert(find("speed"));
    assert(!find("spe"));

    // and a word the caret ends up alone in is not offered at all
    indexOne(&Lua, "local onlyone", "onlyone");
    suggest_query(&S, &Lua, "onl", 3, false);
    assert(S.size == 0);

    puts("skip ok");
}

static void testApi(void)
{
    indexOne(&Lua, "", NULL);

    suggest_query(&S, &Lua, "sp", 2, false);
    const SuggestItem* spr = find("spr");
    assert(spr);
    assert(spr->kind == SuggestApi);
    assert(spr->detail && strncmp(spr->detail, "spr(", 4) == 0);

    // the callbacks too
    suggest_query(&S, &Lua, "BO", 2, false);
    assert(find("BOOT") && find("BOOT")->kind == SuggestApi);

    // keywords
    suggest_query(&S, &Lua, "fun", 3, false);
    assert(find("function") && find("function")->kind == SuggestKeyword);

    // a name that is the API's own is not offered twice, nor as the cart's
    indexOne(&Lua, "local function spr_helper() end\nspr(1, 2, 3)\n", NULL);
    suggest_query(&S, &Lua, "sp", 2, false);
    s32 sprs = 0;

    for(s32 i = 0; i < S.size; i++)
        sprs += strcmp(S.list[i].name, "spr") == 0;

    assert(sprs == 1);
    assert(rank("spr_helper") >= 0);

    // the cart's own names come before the API's on a tie of the prefix
    assert(rank("spr_helper") < rank("sprites") || rank("sprites") < 0);

    puts("api ok");
}

static void testMembers(void)
{
    indexOne(&Lua,
             "local Enemy = {}\nfunction Enemy:hit(power) end\nfunction Enemy.new(x) end\n"
             "local e = Enemy.new(1)\ne.health = 3\nprint(e.health)\nlocal unrelated = 1\n",
             NULL);

    // after a dot, the names seen after one, and nothing else
    suggest_query(&S, &Lua, "", 0, true);
    assert(find("hit") && find("hit")->kind == SuggestFunc);
    assert(find("new") && find("new")->kind == SuggestFunc);
    assert(find("health") && find("health")->kind == SuggestVar);
    assert(!find("unrelated"));
    assert(!find("spr"));
    assert(!find("function"));

    suggest_query(&S, &Lua, "he", 2, true);
    assert(find("health"));
    assert(!find("hit")); // a prefix of two letters only

    puts("members ok");
}

static void testFiles(void)
{
    const char* main = "local e = enemy_make()\n";
    const char* other = "function enemy_make() end\nlocal enemy_count = 0\n";
    SuggestSource sources[] = {
        {.text = main, .size = (s32)strlen(main)},
        {.name = "enemy.lua", .text = other, .size = (s32)strlen(other)},
    };

    suggest_index(&S, &Lua, sources, 2);
    suggest_query(&S, &Lua, "enemy_", 6, false);

    const SuggestItem* count = find("enemy_count");
    assert(count && strcmp(count->file, "enemy.lua") == 0);
    assert(find("enemy_make") && find("enemy_make")->kind == SuggestFunc);

    // a name of this file has no other file
    indexOne(&Lua, "local mine_here = 1\n", NULL);
    suggest_query(&S, &Lua, "mine", 4, false);
    assert(find("mine_here") && find("mine_here")->file[0] == '\0');

    puts("files ok");
}

static void testTypes(void)
{
    indexOne(&Lua, "---@class Enemy\n---@alias Mode number\nlocal e = {}\n", NULL);
    suggest_query(&S, &Lua, "En", 2, false);
    assert(find("Enemy") && find("Enemy")->kind == SuggestType);
    suggest_query(&S, &Lua, "Mod", 3, false);
    assert(find("Mode") && find("Mode")->kind == SuggestType);

    indexOne(&Ts,
             "interface Point { x: number }\nenum Dir { Up }\nclass Enemy {}\ntype Pair = [Point, Point];\n"
             "function update(p: Point): void {}\nconst helper = (a: number) => a;\nlet value = 1;\n",
             NULL);
    suggest_query(&S, &Ts, "Poi", 3, false);
    assert(find("Point") && find("Point")->kind == SuggestType);
    suggest_query(&S, &Ts, "Pai", 3, false);
    assert(find("Pair") && find("Pair")->kind == SuggestType);
    suggest_query(&S, &Ts, "Ene", 3, false);
    assert(find("Enemy") && find("Enemy")->kind == SuggestType);
    suggest_query(&S, &Ts, "upd", 3, false);
    assert(find("update") && find("update")->kind == SuggestFunc);
    suggest_query(&S, &Ts, "hel", 3, false);
    assert(find("helper") && find("helper")->kind == SuggestFunc);
    suggest_query(&S, &Ts, "val", 3, false);
    assert(find("value") && find("value")->kind == SuggestVar);

    puts("types ok");
}

static void testRanking(void)
{
    indexOne(&Lua, "local move_player = 1\nlocal remove_item = 2\nlocal movement = 3\nlocal Move = 4\n", NULL);

    // a prefix beats a name that holds the letters, and a prefix of the same case beats another case
    suggest_query(&S, &Lua, "mov", 3, false);
    assert(rank("move_player") >= 0 && rank("movement") >= 0 && rank("remove_item") >= 0 && rank("Move") >= 0);
    assert(rank("move_player") < rank("remove_item"));
    assert(rank("movement") < rank("remove_item"));
    assert(rank("Move") < rank("remove_item"));
    assert(rank("move_player") < rank("Move"));

    // two letters: prefixes only
    suggest_query(&S, &Lua, "ov", 2, false);
    assert(!find("remove_item"));

    // the word as it is typed, whole, is not offered back
    suggest_query(&S, &Lua, "movement", 8, false);
    assert(!find("movement"));

    // the list is bounded
    char big[SUGGEST_ENTRIES * 24];
    big[0] = '\0';

    for(s32 i = 0; i < 200; i++)
        sprintf(big + strlen(big), "local item_%03d = %d\n", i, i);

    indexOne(&Lua, big, NULL);
    suggest_query(&S, &Lua, "ite", 3, false);
    assert(S.size == SUGGEST_LIST);

    puts("ranking ok");
}

static void testIndexReuse(void)
{
    indexOne(&Lua, "local alpha_name = 1\n", NULL);
    const u64 key = S.key;
    SuggestEntry* entries = S.entries;

    // the same text is not read again; another one is
    indexOne(&Lua, "local alpha_name = 1\n", NULL);
    assert(S.key == key && S.entries == entries);

    indexOne(&Lua, "local beta_name = 1\n", NULL);
    assert(S.key != key);
    suggest_query(&S, &Lua, "alp", 3, false);
    assert(S.size == 0);

    // the language is part of the key
    indexOne(&Ts, "local beta_name = 1\n", NULL);
    assert(S.key != key);

    puts("reuse ok");
}

static void testLimits(void)
{
    // more names than the index holds, and names too long for it
    static char many[SUGGEST_ENTRIES * 32 + 4096];
    many[0] = '\0';

    for(s32 i = 0; i < SUGGEST_ENTRIES + 500; i++)
        sprintf(many + strlen(many), "name_%05d = 1\n", i);

    strcat(many, "this_name_is_far_too_long_for_the_box_to_offer_it_at_all_ok = 1\n");

    indexOne(&Lua, many, NULL);
    assert(S.count <= SUGGEST_ENTRIES);
    suggest_query(&S, &Lua, "this_name", 9, false);
    assert(S.size == 0);

    // a text that ends in the middle of a string, a comment or a word
    indexOne(&Lua, "local s = \"never closed", NULL);
    indexOne(&Lua, "--[[ never closed", NULL);
    indexOne(&Lua, "local tail_wor", NULL);
    suggest_query(&S, &Lua, "tail", 4, false);
    assert(find("tail_wor"));

    puts("limits ok");
}

static void testSpeed(void)
{
    // a full 64 KB cart: the index is rebuilt on every keystroke, so it has to be cheap
    static char text[64 * 1024];
    size_t used = 0;

    for(s32 i = 0; used < sizeof text - 200; i++)
        used += (size_t)sprintf(text + used, "local function fn_%d(a, b)\n  local v_%d = a + b -- note\n  return v_%d\nend\n", i, i, i);

    SuggestSource source = {.text = text, .size = (s32)used};
    const clock_t start = clock();
    const s32 rounds = 200;

    for(s32 i = 0; i < rounds; i++)
    {
        text[10] = (char)('a' + i % 20); // another text each round, so each one reads it
        suggest_index(&S, &Lua, &source, 1);
        suggest_query(&S, &Lua, "fn_", 3, false);
    }

    const double ms = 1000.0 * (double)(clock() - start) / CLOCKS_PER_SEC / rounds;

    printf("index of %zu bytes and a query: %.3f ms\n", used, ms);

    // far under a frame (16 ms) even on a slow machine
    assert(ms < 8.0);

    puts("speed ok");
}

int main(void)
{
    suggest_init(&S);

    testNames();
    testSkip();
    testApi();
    testMembers();
    testFiles();
    testTypes();
    testRanking();
    testIndexReuse();
    testLimits();
    testSpeed();

    suggest_free(&S);

    return 0;
}
