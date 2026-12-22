// title:  C demo
// author: TIC-80 fork
// desc:   C, compiled to WASM by the clang of your PC
// script: c

#include "tic80.h"

int t, x, y;
int r = 0;
Mouse md;
uint8_t transcolors[] = {14};

WASM_EXPORT("BOOT")
void BOOT(void)
{
    t = 1;
    x = 96;
    y = 24;
}

WASM_EXPORT("TIC")
void TIC(void)
{
    cls(13);

    if(btn(0) > 0) y--;
    if(btn(1) > 0) y++;
    if(btn(2) > 0) x--;
    if(btn(3) > 0) x++;

    spr(1 + t % 60 / 30 * 2, x, y, transcolors, 1, 3, 0, 0, 2, 2);
    print("HELLO WORLD FROM C!", 60, 84, 15, 1, 1, 0);
    t++;

    mouse(&md);
    if(md.left) r += 2;
    r--;
    if(r < 0) r = 0;
    if(r > 32) r = 32;
    line(md.x, 0, md.x, 136, 11);
    line(0, md.y, 240, md.y, 11);
    circ(md.x, md.y, r, 11);

    char text[32];
    int size = itoa10(md.x, text);
    text[size++] = ',';
    itoa10(md.y, text + size);
    print(text, 3, 3, 15, 0, 1, 1);
}
