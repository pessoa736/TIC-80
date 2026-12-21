/* The cart screen links without the studio: the screen, the cart files, the
 * keyboard and the mouse, with a fake host. TIC_CARD_SHOT=<file.ppm> saves the
 * screen of the first frame drawn.
 *
 * Target card-test in cmake/tests.cmake; `ctest -R card` runs it.
 */
#include "studio/editors/card/card.h"
#include "script.h"
#include "core/core.h"
#include "tools.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Card Card_;
static CardView View;
static tic_mem* Tic;
static MouseState Mouse[3];

static char systemText;
static bool systemTextOwned;

static char Opened[CARTFILES_NAME];
static char RenamedFrom[CARTFILES_NAME], RenamedTo[CARTFILES_NAME];
static s32 Changes;
static bool Answer = true;
static s32 Asked;

bool tic_sys_keyboard_text(char* text)
{
    if(!systemTextOwned)
        return false;

    *text = systemText;
    systemText = '\0';
    systemTextOwned = false;
    return true;
}

void tic_sys_clipboard_set(const char* text)
{
    (void)text;
}

bool tic_sys_clipboard_has()
{
    return false;
}

char* tic_sys_clipboard_get()
{
    return NULL;
}

void tic_sys_clipboard_free(const char* text)
{
    (void)text;
}

static void openFile(void* host, const char* name)
{
    (void)host;
    snprintf(Opened, sizeof Opened, "%s", name);
}

static void changed(void* host)
{
    (void)host;
    Changes++;
}

static void renamed(void* host, const char* from, const char* to)
{
    (void)host;
    snprintf(RenamedFrom, sizeof RenamedFrom, "%s", from);
    snprintf(RenamedTo, sizeof RenamedTo, "%s", to);
}

static void confirm(void* host, const char** rows, s32 count, CardConfirmDone done, void* data)
{
    (void)host;
    (void)rows;
    (void)count;
    Asked++;
    done(data, Answer);
}

static void tickCore(void)
{
    tic_core_tick_start(Tic);
    tic_core_tick_io(Tic);
    tic_core_tick_end(Tic);
}

static const tic_script* lua(void)
{
    for(const tic_script** it = tic_scripts(); *it; it++)
        if(strcmp((*it)->name, "lua") == 0)
            return *it;

    return NULL;
}

static void setup(const char* code)
{
    memset(Tic->cart.code.data, 0, TIC_CODE_SIZE);
    strcpy(Tic->cart.code.data, code);
    memset(&Tic->ram->input, 0, sizeof Tic->ram->input);
    tickCore();

    Opened[0] = RenamedFrom[0] = RenamedTo[0] = '\0';
    Changes = Asked = 0;
    Answer = true;

    CardDeps deps = {
        .tic = Tic,
        .mouse = Mouse,
        .openFile = openFile,
        .changed = changed,
        .renamed = renamed,
        .confirm = confirm,
    };

    View = (CardView){.editorTop = 8, .script = lua()};

    initCard(&Card_, &deps);
    card_set_view(&Card_, &View);
}

static void press(tic_key key, tic_key mod)
{
    memset(&Tic->ram->input.keyboard, 0, sizeof Tic->ram->input.keyboard);
    Tic->ram->input.keyboard.keys[0] = key;
    Tic->ram->input.keyboard.keys[1] = mod;
}

static void frame(void)
{
    card_tick(&Card_);
    tickCore();
}

static void keyFrame(tic_key key)
{
    press(key, tic_key_unknown);
    frame();
    press(tic_key_unknown, tic_key_unknown);
    frame();
}

static void type(const char* text)
{
    for(; *text; text++)
    {
        press(tic_key_unknown, tic_key_unknown);
        systemText = *text;
        systemTextOwned = true;
        frame();
    }
}

static void erase(s32 count)
{
    while(count--)
        keyFrame(tic_key_backspace);
}

static void saveShot(const char* path)
{
    FILE* file = fopen(path, "wb");

    if(!file)
        return;

    fprintf(file, "P6\n%i %i\n255\n", TIC80_WIDTH, TIC80_HEIGHT);

    // sweetie 16, the studio's palette
    static const u32 Palette[] = {0x1a1c2c, 0x5d275d, 0xb13e53, 0xef7d57, 0xffcd75, 0xa7f070, 0x38b764, 0x257179,
                                  0x29366f, 0x3b5dc9, 0x41a6f6, 0x73eff7, 0xf4f4f4, 0x94b0c2, 0x566c86, 0x333c57};

    for(s32 i = 0; i < TIC80_WIDTH * TIC80_HEIGHT; i++)
    {
        const u32 c = Palette[tic_tool_peek4(Tic->ram->vram.screen.data, i)];
        fputc(c >> 16 & 0xff, file);
        fputc(c >> 8 & 0xff, file);
        fputc(c & 0xff, file);
    }

    fclose(file);
}

static void testBlocks(void)
{
    assert(card_capacity() == (s32)((sizeof(tic_code) <= TIC_BANK_SIZE ? TIC_BANK_SIZE : TIC_BANK_SIZE) / CARD_BLOCK) || card_capacity() == 512);
    assert(card_blocks(0) == 0);
    assert(card_blocks(1) == 1);
    assert(card_blocks(1024) == 1);
    assert(card_blocks(1025) == 2);

    puts("card blocks ok");
}

static void testList(void)
{
    char code[8192];
    memset(code, 0, sizeof code);
    strcat(code, "-- title: memory\nfunction TIC() end\n");
    strcat(code, "-- @@@ file: player.lua\n");
    for(s32 i = 0; i < 100; i++)
        strcat(code, "-- a long line of the player file\n");
    strcat(code, "-- @@@ file: levels.txt\n1,2,3\n");

    setup(code);
    frame();

    const char* shot = getenv("TIC_CARD_SHOT");
    if(shot)
        saveShot(shot);

    // down to the data file, and it opens
    keyFrame(tic_key_down);
    keyFrame(tic_key_down);
    assert(Card_.selected == 2);
    keyFrame(tic_key_return);
    assert(strcmp(Opened, "levels.txt") == 0);

    puts("card list ok");
}

static void testNewRenameCopyDelete(void)
{
    setup("function TIC() end\n");
    frame();

    // a new file with the main language's extension
    keyFrame(tic_key_insert);
    assert(Card_.mode == CARD_NAME);
    assert(strcmp(Card_.name, "file1.lua") == 0);
    erase((s32)strlen("file1.lua"));
    type("util");
    keyFrame(tic_key_return);
    assert(Card_.mode == CARD_LIST);
    assert(strstr(Tic->cart.code.data, "-- @@@ file: util.lua\n"));
    assert(Card_.selected == 1);
    assert(Changes == 1);

    // a name taken or with a space is refused, ESC leaves the prompt
    keyFrame(tic_key_insert);
    erase((s32)strlen(Card_.name));
    type("util.lua");
    keyFrame(tic_key_return);
    assert(Card_.mode == CARD_NAME && Card_.message.ticks > 0);
    assert(card_escape(&Card_));
    assert(Card_.mode == CARD_LIST);
    assert(!card_escape(&Card_));

    // a data file
    press(tic_key_insert, tic_key_shift);
    frame();
    press(tic_key_unknown, tic_key_unknown);
    frame();
    assert(Card_.ask == CARD_NEW_DATA && strcmp(Card_.name, "data1.txt") == 0);
    keyFrame(tic_key_return);
    assert(strstr(Tic->cart.code.data, "-- @@@ file: data1.txt\n"));
    assert(Card_.selected == 2);

    // rename it
    keyFrame(tic_key_f2);
    assert(Card_.ask == CARD_RENAME && strcmp(Card_.name, "data1.txt") == 0);
    erase(5);
    type("map.csv");
    keyFrame(tic_key_return);
    assert(strstr(Tic->cart.code.data, "-- @@@ file: datamap.csv\n"));
    assert(strcmp(RenamedFrom, "data1.txt") == 0 && strcmp(RenamedTo, "datamap.csv") == 0);

    // copy util
    keyFrame(tic_key_up);
    press(tic_key_d, tic_key_ctrl);
    frame();
    press(tic_key_unknown, tic_key_unknown);
    frame();
    assert(Card_.ask == CARD_DUPLICATE && strcmp(Card_.name, "util1.lua") == 0);
    keyFrame(tic_key_return);
    assert(strstr(Tic->cart.code.data, "-- @@@ file: util1.lua\n"));
    assert(Card_.selected == 3);

    // delete it, after a no and a yes
    Answer = false;
    keyFrame(tic_key_delete);
    assert(Asked == 1 && strstr(Tic->cart.code.data, "util1.lua"));
    Answer = true;
    keyFrame(tic_key_delete);
    assert(Asked == 2 && !strstr(Tic->cart.code.data, "util1.lua"));

    // the main file stays and keeps its name
    keyFrame(tic_key_home);
    keyFrame(tic_key_delete);
    keyFrame(tic_key_f2);
    assert(Asked == 2 && Card_.mode == CARD_LIST);
    assert(strncmp(Tic->cart.code.data, "function TIC() end\n", 19) == 0);

    puts("card new rename copy delete ok");
}

static void testFull(void)
{
    // a card with no room left refuses a new file
    static char code[TIC_CODE_SIZE];
    memset(code, 0, sizeof code);
    memset(code, 'x', TIC_BANK_SIZE - 4 > (s32)sizeof code - 1 ? sizeof code - 1 : TIC_BANK_SIZE - 4);

#if !defined(TIC80_PRO)
    setup(code);
    frame();

    keyFrame(tic_key_insert);
    keyFrame(tic_key_return);
    assert(Card_.mode == CARD_NAME);
    assert(strcmp(Card_.message.text, "NO ROOM ON THE CARD") == 0);
    assert(Changes == 0);
#endif

    puts("card full ok");
}

int main(void)
{
    Tic = tic_core_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_RGBA8888);
    assert(Tic);

    testBlocks();
    testList();
    testNewRenameCopyDelete();
    testFull();

    tic_core_close(Tic);
    return 0;
}
