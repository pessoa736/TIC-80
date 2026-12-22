/* The vVPU's core: its RAM and allocator, the operations on batches, the
 * cycles they cost, and peek, poke and memcpy reaching its RAM.
 *
 * Target vpu-test in cmake/tests.cmake; `ctest -R vpu` runs it.
 */
#include "core/core.h"
#include "core/vpu.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static bool near(float a, float b)
{
    return fabsf(a - b) < 1e-4f;
}

static u32 reg(tic_mem* tic, s32 offset)
{
    u32 value = 0;

    for(s32 i = 3; i >= 0; i--)
        value = value << 8 | tic_api_peek(tic, TIC_VPU_ADDR + offset + i, 8);

    return value;
}

static void testAlloc(tic_core* core)
{
    tic_mem* tic = (tic_mem*)core;
    tic_vpu_reset(core);

    const u32 free = reg(tic, TIC_VPU_REG_FREE);
    assert(free == TIC_VPU_SIZE - TIC_VPU_REGS && reg(tic, TIC_VPU_REG_USED) == 0);

    tic_vpu_batch a, b, c;
    assert(tic_vpu_new(core, 100, 2, &a) && tic_vpu_new(core, 10, 3, &b));
    assert(reg(tic, TIC_VPU_REG_BATCHES) == 2);
    assert(reg(tic, TIC_VPU_REG_USED) == (2 + 200) * 4 + (2 + 30) * 4);

    // a batch is found by its offset alone
    tic_vpu_batch found;
    assert(tic_vpu_batch_at(core, b.offset, &found) && found.count == 10 && found.dim == 3);
    assert(!tic_vpu_batch_at(core, b.offset + 4, &found) && !tic_vpu_batch_at(core, 0, &found));

    // freed, its place is taken again
    tic_vpu_free(core, &a);
    assert(tic_vpu_new(core, 50, 2, &c) && c.offset == a.offset);
    tic_vpu_free(core, &c);
    tic_vpu_free(core, &b);
    assert(!tic_vpu_batch_at(core, b.offset, &found));
    assert(reg(tic, TIC_VPU_REG_USED) == 0 && reg(tic, TIC_VPU_REG_FREE) == free);

    // the whole RAM in one batch, and then nothing more
    assert(tic_vpu_new(core, 1, (TIC_VPU_SIZE - TIC_VPU_REGS) / 4 - 2, &a));
    assert(!tic_vpu_new(core, 1, 1, &b));
    tic_vpu_free(core, &a);

    // full of small ones, until the RAM ends
    s32 n = 0;
    while(tic_vpu_new(core, 1, 2, &a))
        n++;
    assert(n == (TIC_VPU_SIZE - TIC_VPU_REGS) / 16);

    assert(!tic_vpu_new(core, 0, 2, &a) && !tic_vpu_new(core, 2, 0, &a));

    puts("vpu alloc ok");
}

static tic_vpu_batch batchOf(tic_core* core, s32 count, s32 dim, const float* values)
{
    tic_vpu_batch b;
    assert(tic_vpu_new(core, count, dim, &b));
    memcpy(tic_vpu_data(core, &b), values, sizeof(float) * count * dim);
    return b;
}

static void testOps(tic_core* core)
{
    tic_vpu_reset(core);
    core->clock.vpuUsed = 0;

    // 3 points, moved by one velocity each, then by one for all
    tic_vpu_batch p = batchOf(core, 3, 2, (float[]){0, 0, 1, 1, 2, 2});
    tic_vpu_batch v = batchOf(core, 3, 2, (float[]){1, 0, 0, 1, -1, -1});
    tic_vpu_madd(core, &p, &v, 2);
    const float* d = tic_vpu_data(core, &p);
    assert(near(d[0], 2) && near(d[1], 0) && near(d[2], 1) && near(d[3], 3) && near(d[4], 0) && near(d[5], 0));
    assert(core->clock.vpuUsed == 6);

    tic_vpu_batch one = batchOf(core, 1, 2, (float[]){10, 20});
    tic_vpu_op2(core, TIC_VPU_ADD, &p, &p, &one);
    assert(near(d[0], 12) && near(d[1], 20) && near(d[5], 20));

    // the screen's sides meet
    tic_vpu_batch screen = batchOf(core, 1, 2, (float[]){240, 136});
    tic_vpu_batch w = batchOf(core, 1, 2, (float[]){-10, 140});
    tic_vpu_wrap(core, &w, &screen);
    assert(near(tic_vpu_data(core, &w)[0], 230) && near(tic_vpu_data(core, &w)[1], 4));

    // geometry
    tic_vpu_batch a = batchOf(core, 1, 3, (float[]){1, 0, 0});
    tic_vpu_batch b = batchOf(core, 1, 3, (float[]){0, 1, 0});
    tic_vpu_batch out1, out3;
    assert(tic_vpu_new(core, 1, 1, &out1) && tic_vpu_new(core, 1, 3, &out3));
    tic_vpu_cross(core, &out3, &a, &b);
    assert(near(tic_vpu_data(core, &out3)[2], 1));
    tic_vpu_dot(core, &out1, &a, &b);
    assert(near(*tic_vpu_data(core, &out1), 0));
    tic_vpu_batch c = batchOf(core, 1, 2, (float[]){3, 4});
    tic_vpu_length(core, &out1, &c);
    assert(near(*tic_vpu_data(core, &out1), 5));

    tic_vpu_batch n;
    assert(tic_vpu_new(core, 1, 2, &n));
    tic_vpu_normalize(core, &n, &c);
    assert(near(tic_vpu_data(core, &n)[0], 0.6f) && near(tic_vpu_data(core, &n)[1], 0.8f));

    // a quarter turn as a matrix: its rows are where x and y go
    tic_vpu_batch turn = batchOf(core, 2, 2, (float[]){0, 1, -1, 0});
    tic_vpu_batch r;
    assert(tic_vpu_new(core, 1, 2, &r));
    tic_vpu_matmul(core, &r, &c, &turn);
    assert(near(tic_vpu_data(core, &r)[0], -4) && near(tic_vpu_data(core, &r)[1], 3));

    tic_vpu_batch lo = batchOf(core, 1, 1, (float[]){0}), hi = batchOf(core, 1, 1, (float[]){3.5f});
    tic_vpu_clamp(core, &c, &lo, &hi);
    assert(near(tic_vpu_data(core, &c)[0], 3) && near(tic_vpu_data(core, &c)[1], 3.5f));

    puts("vpu ops ok");
}

static void testMemory(tic_core* core)
{
    tic_mem* tic = (tic_mem*)core;
    tic_vpu_reset(core);

    tic_api_poke(tic, TIC_VPU_ADDR + 100, 0xab, 8);
    assert(tic_api_peek(tic, TIC_VPU_ADDR + 100, 8) == 0xab);
    assert(((u8*)core->vpu.ram)[100] == 0xab);

    // nibbles and bits, at their own addresses
    assert(tic_api_peek(tic, (TIC_VPU_ADDR + 100) * 2, 4) == 0xb);
    tic_api_poke(tic, (TIC_VPU_ADDR + 101) * 8, 1, 1);
    assert(((u8*)core->vpu.ram)[101] == 1);

    // memcpy from the 96 KB to the vVPU and back, and across the line
    tic_api_poke(tic, 0x100, 7, 8);
    tic_api_memcpy(tic, TIC_VPU_ADDR + 200, 0x100, 1);
    assert(((u8*)core->vpu.ram)[200] == 7);
    tic_api_memset(tic, TIC_VPU_ADDR - 2, 9, 4);
    assert(tic_api_peek(tic, TIC_VPU_ADDR - 1, 8) == 9 && ((u8*)core->vpu.ram)[1] == 9);

    // past the end, nothing
    assert(tic_api_peek(tic, TIC_VPU_ADDR + TIC_VPU_SIZE, 8) == 0);
    tic_api_memcpy(tic, TIC_VPU_ADDR + TIC_VPU_SIZE - 1, 0, 2);

    puts("vpu memory ok");
}

// a register of the commands, written byte by byte, as a cart would
static void put(tic_mem* tic, s32 offset, u32 value, s32 size)
{
    for(s32 i = 0; i < size; i++)
        tic_api_poke(tic, TIC_VPU_ADDR + offset + i, (u8)(value >> (8 * i)), 8);
}

static u32 get(tic_mem* tic, s32 offset, s32 size)
{
    u32 value = 0;

    for(s32 i = 0; i < size; i++)
        value |= (u32)tic_api_peek(tic, TIC_VPU_ADDR + offset + i, 8) << (8 * i);

    return value;
}

static void command(tic_mem* tic, u8 cmd)
{
    put(tic, TIC_VPU_REG_CMD, cmd, 1);
    assert(get(tic, TIC_VPU_REG_CMD, 1) == 0);
}

// The commands in the registers, for languages with poke but no vec.
static void testCommands(tic_core* core)
{
    tic_mem* tic = (tic_mem*)core;
    tic_vpu_reset(core);

    // p = 3 vectors of 2, v = 1 of 2
    put(tic, TIC_VPU_REG_I, 3, 2);
    put(tic, TIC_VPU_REG_J, 2, 2);
    command(tic, TIC_VPU_CMD_NEW);
    const u32 p = get(tic, TIC_VPU_REG_DST, 2);
    assert(p && get(tic, TIC_VPU_REG_STATUS, 1) == TIC_VPU_OK);

    put(tic, TIC_VPU_REG_I, 1, 2);
    command(tic, TIC_VPU_CMD_NEW);
    const u32 v = get(tic, TIC_VPU_REG_DST, 2);

    // v = (1.5, -2)
    put(tic, TIC_VPU_REG_I, 0, 2);
    put(tic, TIC_VPU_REG_J, 0, 2);
    put(tic, TIC_VPU_REG_VALUE, 3 << 15, 4);
    command(tic, TIC_VPU_CMD_SET);
    put(tic, TIC_VPU_REG_J, 1, 2);
    put(tic, TIC_VPU_REG_VALUE, (u32) - (2 << 16), 4);
    command(tic, TIC_VPU_CMD_SET);

    // p += v * 2, by memset's write of CMD too
    put(tic, TIC_VPU_REG_WHAT, TIC_VPU_DO_MADD, 1);
    put(tic, TIC_VPU_REG_DST, p, 2);
    put(tic, TIC_VPU_REG_A, v, 2);
    put(tic, TIC_VPU_REG_VALUE, 2 << 16, 4);
    tic_api_memset(tic, TIC_VPU_ADDR + TIC_VPU_REG_CMD, TIC_VPU_CMD_RUN, 1);
    assert(get(tic, TIC_VPU_REG_STATUS, 1) == TIC_VPU_OK && get(tic, TIC_VPU_REG_CMD, 1) == 0);

    put(tic, TIC_VPU_REG_I, 2, 2);
    put(tic, TIC_VPU_REG_J, 1, 2);
    command(tic, TIC_VPU_CMD_GET);
    assert((s32)get(tic, TIC_VPU_REG_VALUE, 4) == -(4 << 16));

    // p = p max v, then a batch that isn't, shapes and an index that aren't
    put(tic, TIC_VPU_REG_WHAT, TIC_VPU_DO_OP, 1);
    put(tic, TIC_VPU_REG_OP, TIC_VPU_MAX, 1);
    put(tic, TIC_VPU_REG_B, v, 2);
    command(tic, TIC_VPU_CMD_RUN);
    assert(get(tic, TIC_VPU_REG_STATUS, 1) == TIC_VPU_OK);

    put(tic, TIC_VPU_REG_B, v + 4, 2);
    command(tic, TIC_VPU_CMD_RUN);
    assert(get(tic, TIC_VPU_REG_STATUS, 1) == TIC_VPU_NO_BATCH);

    put(tic, TIC_VPU_REG_DST, v, 2);
    put(tic, TIC_VPU_REG_A, p, 2);
    put(tic, TIC_VPU_REG_B, p, 2);
    command(tic, TIC_VPU_CMD_RUN);
    assert(get(tic, TIC_VPU_REG_STATUS, 1) == TIC_VPU_SHAPES);

    put(tic, TIC_VPU_REG_I, 1, 2);
    command(tic, TIC_VPU_CMD_GET);
    assert(get(tic, TIC_VPU_REG_STATUS, 1) == TIC_VPU_INDEX);

    command(tic, 99);
    assert(get(tic, TIC_VPU_REG_STATUS, 1) == TIC_VPU_UNKNOWN);

    put(tic, TIC_VPU_REG_WHAT, 200, 1);
    command(tic, TIC_VPU_CMD_RUN);
    assert(get(tic, TIC_VPU_REG_STATUS, 1) == TIC_VPU_UNKNOWN);

    // the RAM full, then all freed
    put(tic, TIC_VPU_REG_I, 1, 2);
    put(tic, TIC_VPU_REG_J, 60000, 2);
    command(tic, TIC_VPU_CMD_NEW);
    assert(get(tic, TIC_VPU_REG_STATUS, 1) == TIC_VPU_FULL && get(tic, TIC_VPU_REG_DST, 2) == 0);

    put(tic, TIC_VPU_REG_DST, p, 2);
    command(tic, TIC_VPU_CMD_FREE);
    put(tic, TIC_VPU_REG_DST, v, 2);
    command(tic, TIC_VPU_CMD_FREE);
    assert(reg(tic, TIC_VPU_REG_USED) == 0 && reg(tic, TIC_VPU_REG_BATCHES) == 0);

    puts("vpu commands ok");
}

int main(void)
{
    tic_mem* tic = tic_core_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_RGBA8888);
    assert(tic);

    testAlloc((tic_core*)tic);
    testOps((tic_core*)tic);
    testMemory((tic_core*)tic);
    testCommands((tic_core*)tic);

    tic_core_close(tic);
    puts("vpu tests passed");
    return 0;
}
