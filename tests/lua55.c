/* Lua 5.5 next to Lua 5.3: a cart picks 5.5 with a "-- lua: 5.5" header line,
 * and without the line it stays on 5.3. Both runtimes live in one binary.
 * Configure with -DBUILD_WITH_LUA=ON -DBUILD_WITH_LUA55=ON -DBUILD_TESTS=ON;
 * ctest -R lua55-test runs it.
 */
#include "core/core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#if defined(_WIN32) && !defined(TIC_RUNTIME_STATIC)
__declspec(dllimport)
#endif
extern const tic_script EXPORT_SCRIPT(Lua);

#if defined(_WIN32) && !defined(TIC_RUNTIME_STATIC)
__declspec(dllimport)
#endif
extern const tic_script EXPORT_SCRIPT(Lua55);

static const tic_script* Lua53 = &EXPORT_SCRIPT(Lua);
static const tic_script* Lua55 = &EXPORT_SCRIPT(Lua55);

static char LastError[256];

static void onError(void* data, const char* message)
{
    (void)data;
    snprintf(LastError, sizeof LastError, "%s", message);
}

static void setCode(tic_mem* tic, const char* code)
{
    snprintf(tic->cart.code.data, sizeof(tic->cart.code.data), "%s", code);
}

static const tic_script* pick(tic_mem* tic, const char* code)
{
    setCode(tic, code);
    return tic_get_script(tic);
}

// The header line picks the runtime; anything that is not a version, or not
// at the start of a line, leaves the cart on 5.3.
static void testPick(tic_mem* tic)
{
    assert(pick(tic, "-- script: lua\nfunction TIC() end\n") == Lua53);
    assert(pick(tic, "-- script: lua\n-- lua: 5.5\nfunction TIC() end\n") == Lua55);
    assert(pick(tic, "-- script:  lua\n-- lua:     5.5\n") == Lua55);
    assert(pick(tic, "-- lua: 5.5\n") == Lua55);
    assert(pick(tic, "-- script: lua\n-- lua: 5.5.1\n") == Lua55);
    assert(pick(tic, "-- script: lua\n-- lua: 5.3\n") == Lua53);
    assert(pick(tic, "-- script: lua\n-- lua: 5.4\n") == Lua53);
    assert(pick(tic, "-- script: lua\n-- lua: the best language\n") == Lua53);
    assert(pick(tic, "-- script: lua\nx = 1 -- lua: 5.5\n") == Lua53);

    // Naming the runtime on the script line works too.
    assert(pick(tic, "-- script: lua55\n") == Lua55);

    puts("lua55 pick ok");
}

static bool run(tic_mem* tic, const tic_script* script, const char* code)
{
    static tic_tick_data data = {.error = onError};
    tic_core* core = (tic_core*)tic;

    *LastError = '\0';
    core->data = &data;
    core->currentScript = script;
    setCode(tic, code);

    // Like the core, which never hands one runtime's VM to the other's close.
    if(!script->init(tic, code))
    {
        script->close(tic);
        return false;
    }

    script->boot(tic);
    script->tick(tic);
    script->close(tic);
    return true;
}

// Each runtime is the Lua it says it is, and the 5.3 one refuses a cart that
// asks for a version it is not.
static void testRuntimes(tic_mem* tic)
{
    assert(run(tic, Lua55, "-- lua: 5.5\nassert(_VERSION == 'Lua 5.5')\nfunction TIC() end\n"));
    assert(run(tic, Lua53, "assert(_VERSION == 'Lua 5.3')\nfunction TIC() end\n"));

    // The 5.5 parser: a numeric for loop's variable is read-only.
    assert(!run(tic, Lua55, "-- lua: 5.5\nfor i = 1, 2 do i = 3 end\n"));
    assert(strstr(LastError, "const") != NULL);

    assert(!run(tic, Lua53, "-- lua: 5.4\nfunction TIC() end\n"));
    assert(strcmp(LastError, "Lua 5.4 is not in this build") == 0);

    assert(!run(tic, Lua55, "-- lua: 5.3\nfunction TIC() end\n"));
    assert(strcmp(LastError, "Lua 5.3 is not in this build") == 0);

    // One after the other, in one process: the two cores do not share state.
    for(s32 i = 0; i < 3; i++)
    {
        assert(run(tic, Lua53, "assert(_VERSION == 'Lua 5.3')\nfunction TIC() end\n"));
        assert(run(tic, Lua55, "-- lua: 5.5\nassert(_VERSION == 'Lua 5.5')\nfunction TIC() end\n"));
    }

    puts("lua55 runtimes ok");
}

// The API reaches the console from 5.5: TIC draws, BOOT runs first, and a
// value comes back from the core.
static void testApi(tic_mem* tic)
{
    tic_api_cls(tic, 0);

    assert(run(tic, Lua55,
               "-- lua: 5.5\n"
               "local color\n"
               "function BOOT() color = 7 end\n"
               "function TIC()\n"
               "  pix(10, 20, color)\n"
               "  assert(pix(10, 20) == 7)\n"
               "  rect(0, 0, 2, 2, 3)\n"
               "end\n"));

    assert(tic_api_pix(tic, 10, 20, 0, true) == 7);
    assert(tic_api_pix(tic, 1, 1, 0, true) == 3);

    puts("lua55 api ok");
}

int main(void)
{
    tic_mem* tic = tic_core_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_RGBA8888);
    assert(tic);

    testPick(tic);
    testRuntimes(tic);
    testApi(tic);

    tic_core_close(tic);
    puts("Lua 5.5 tests passed");
    return 0;
}
