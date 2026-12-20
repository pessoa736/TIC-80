/* A cart saved and loaded again is the same cart: the language chunk is the last
 * one written, and a size that stops before it loses it. */
#include "cart.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
    JsLang = 12
};

static void testLang(u8 lang)
{
    // On the heap, because a cart is 1.4M and a stack is not always 8M.
    tic_cartridge* saved = calloc(1, sizeof(tic_cartridge));
    tic_cartridge* loaded = calloc(1, sizeof(tic_cartridge));
    u8* buffer = malloc(TIC_CART_SAVE_SIZE);
    assert(saved && loaded && buffer);

    strcpy(saved->code.data, "function TIC(){}");
    saved->lang = lang;

    const s32 size = tic_cart_save(saved, buffer);
    tic_cart_load(loaded, buffer, size);

    assert(loaded->lang == lang);
    assert(strcmp(loaded->code.data, saved->code.data) == 0);

    free(buffer);
    free(loaded);
    free(saved);
}

int main(void)
{
    testLang(JsLang);
    testLang(0);
    puts("lang ok");
    return 0;
}
