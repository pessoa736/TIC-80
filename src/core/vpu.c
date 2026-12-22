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

#include "vpu.h"
#include "core.h"

#include <math.h>
#include <string.h>

// The RAM after the registers is a row of blocks: a 32-bit header, its size
// in 4-byte words with the header, shifted left one, and a bit set when it
// is a batch's; then the batch's floats.

enum
{
    WORDS = TIC_VPU_SIZE / 4,
    FIRST = TIC_VPU_REGS / 4,
};

static u32* words(tic_core* core)
{
    return core->vpu.ram;
}

static void writeRegister(tic_core* core, s32 reg, u32 value)
{
    u8* bytes = (u8*)core->vpu.ram + reg;

    for(s32 i = 0; i < 4; i++)
        bytes[i] = (u8)(value >> (8 * i));
}

// The registers, after the blocks changed; neighbours that are both free
// become one.
static void settle(tic_core* core)
{
    u32* ram = words(core);
    u32 used = 0, batches = 0;

    for(u32 at = FIRST; at < WORDS;)
    {
        u32 size = ram[at] >> 1;

        if(!(ram[at] & 1))
        {
            while(at + size < WORDS && !(ram[at + size] & 1))
                size += ram[at + size] >> 1;

            ram[at] = size << 1;
        }
        else
        {
            used += size * 4;
            batches++;
        }

        at += size;
    }

    writeRegister(core, TIC_VPU_REG_USED, used);
    writeRegister(core, TIC_VPU_REG_FREE, (WORDS - FIRST) * 4 - used);
    writeRegister(core, TIC_VPU_REG_BATCHES, batches);
}

void tic_vpu_reset(tic_core* core)
{
    memset(core->vpu.ram, 0, sizeof core->vpu.ram);
    words(core)[FIRST] = (u32)(WORDS - FIRST) << 1;
    settle(core);
}

bool tic_vpu_new(tic_core* core, s32 count, s32 dim, tic_vpu_batch* batch)
{
    if(count < 1 || dim < 1 || (s64)count * dim >= WORDS - FIRST)
        return false;

    u32* ram = words(core);
    const u32 need = 1 + (u32)(count * dim);

    for(u32 at = FIRST; at < WORDS; at += ram[at] >> 1)
    {
        const u32 size = ram[at] >> 1;

        if(size == 0)
            break;

        if((ram[at] & 1) || size < need)
            continue;

        // the rest stays a free block, when there is room for one
        if(size - need >= 2)
        {
            ram[at + need] = (size - need) << 1;
            ram[at] = need << 1 | 1;
        }
        else
            ram[at] = size << 1 | 1;

        memset(ram + at + 1, 0, (size_t)(need - 1) * 4);

        *batch = (tic_vpu_batch){.offset = (s32)(at + 1) * 4, .count = count, .dim = dim};
        settle(core);
        return true;
    }

    return false;
}

void tic_vpu_free(tic_core* core, const tic_vpu_batch* batch)
{
    const s32 at = batch->offset / 4 - 1;

    if(at < FIRST || at >= WORDS || !(words(core)[at] & 1))
        return;

    words(core)[at] &= ~1u;
    settle(core);
}

float* tic_vpu_data(tic_core* core, const tic_vpu_batch* batch)
{
    return (float*)((u8*)core->vpu.ram + batch->offset);
}

u8* tic_vpu_byte(tic_core* core, s32 address)
{
    return address >= TIC_VPU_ADDR && address < TIC_VPU_ADDR + TIC_VPU_SIZE ? (u8*)core->vpu.ram + (address - TIC_VPU_ADDR) : NULL;
}

void tic_vpu_cycles(tic_core* core, u64 cycles)
{
    core->clock.vpuUsed += cycles;
}

// A component of a batch, broadcast over vectors and components it lacks.
static inline float at(const float* data, const tic_vpu_batch* b, s32 i, s32 j)
{
    return data[(b->count == 1 ? 0 : i) * b->dim + (b->dim == 1 ? 0 : j)];
}

static inline float apply(tic_vpu_op op, float x, float y)
{
    switch(op)
    {
        case TIC_VPU_ADD: return x + y;
        case TIC_VPU_SUB: return x - y;
        case TIC_VPU_MUL: return x * y;
        case TIC_VPU_DIV: return x / y;
        case TIC_VPU_MIN: return x < y ? x : y;
        case TIC_VPU_MAX: return x > y ? x : y;
    }

    return x;
}

void tic_vpu_op2(tic_core* core, tic_vpu_op op, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b)
{
    float* out = tic_vpu_data(core, dst);
    const float* x = tic_vpu_data(core, a);
    const float* y = tic_vpu_data(core, b);

    for(s32 i = 0; i < dst->count; i++)
        for(s32 j = 0; j < dst->dim; j++)
            out[i * dst->dim + j] = apply(op, at(x, a, i, j), at(y, b, i, j));

    tic_vpu_cycles(core, (u64)dst->count * dst->dim);
}

void tic_vpu_opk(tic_core* core, tic_vpu_op op, const tic_vpu_batch* dst, const tic_vpu_batch* a, float k)
{
    float* out = tic_vpu_data(core, dst);
    const float* x = tic_vpu_data(core, a);

    for(s32 i = 0; i < dst->count; i++)
        for(s32 j = 0; j < dst->dim; j++)
            out[i * dst->dim + j] = apply(op, at(x, a, i, j), k);

    tic_vpu_cycles(core, (u64)dst->count * dst->dim);
}

void tic_vpu_neg(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a)
{
    tic_vpu_opk(core, TIC_VPU_MUL, dst, a, -1.0f);
}

void tic_vpu_floor(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a)
{
    float* out = tic_vpu_data(core, dst);
    const float* x = tic_vpu_data(core, a);

    for(s32 i = 0; i < dst->count; i++)
        for(s32 j = 0; j < dst->dim; j++)
            out[i * dst->dim + j] = floorf(at(x, a, i, j));

    tic_vpu_cycles(core, (u64)dst->count * dst->dim);
}

void tic_vpu_madd(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* src, float k)
{
    float* out = tic_vpu_data(core, dst);
    const float* s = tic_vpu_data(core, src);

    for(s32 i = 0; i < dst->count; i++)
        for(s32 j = 0; j < dst->dim; j++)
            out[i * dst->dim + j] += at(s, src, i, j) * k;

    tic_vpu_cycles(core, (u64)dst->count * dst->dim);
}

void tic_vpu_lerp(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* to, float t)
{
    float* out = tic_vpu_data(core, dst);
    const float* s = tic_vpu_data(core, to);

    for(s32 i = 0; i < dst->count; i++)
        for(s32 j = 0; j < dst->dim; j++)
        {
            float* v = &out[i * dst->dim + j];
            *v += (at(s, to, i, j) - *v) * t;
        }

    tic_vpu_cycles(core, (u64)dst->count * dst->dim);
}

void tic_vpu_wrap(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* size)
{
    float* out = tic_vpu_data(core, dst);
    const float* s = tic_vpu_data(core, size);

    for(s32 i = 0; i < dst->count; i++)
        for(s32 j = 0; j < dst->dim; j++)
        {
            const float m = at(s, size, i, j);
            float* v = &out[i * dst->dim + j];

            if(m > 0)
            {
                *v = fmodf(*v, m);

                if(*v < 0)
                    *v += m;
            }
        }

    tic_vpu_cycles(core, (u64)dst->count * dst->dim);
}

void tic_vpu_clamp(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* lo, const tic_vpu_batch* hi)
{
    float* out = tic_vpu_data(core, dst);
    const float* l = tic_vpu_data(core, lo);
    const float* h = tic_vpu_data(core, hi);

    for(s32 i = 0; i < dst->count; i++)
        for(s32 j = 0; j < dst->dim; j++)
        {
            float* v = &out[i * dst->dim + j];
            const float a = at(l, lo, i, j), b = at(h, hi, i, j);

            *v = *v < a ? a : *v > b ? b
                                     : *v;
        }

    tic_vpu_cycles(core, (u64)dst->count * dst->dim);
}

void tic_vpu_dot(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b)
{
    float* out = tic_vpu_data(core, dst);
    const float* x = tic_vpu_data(core, a);
    const float* y = tic_vpu_data(core, b);
    const s32 dim = a->dim > b->dim ? a->dim : b->dim;

    for(s32 i = 0; i < dst->count; i++)
    {
        float sum = 0;

        for(s32 j = 0; j < dim; j++)
            sum += at(x, a, i, j) * at(y, b, i, j);

        out[i] = sum;
    }

    tic_vpu_cycles(core, (u64)dst->count * dim);
}

void tic_vpu_length(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a)
{
    tic_vpu_dot(core, dst, a, a);

    float* out = tic_vpu_data(core, dst);

    for(s32 i = 0; i < dst->count; i++)
        out[i] = sqrtf(out[i]);
}

void tic_vpu_distance(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b)
{
    float* out = tic_vpu_data(core, dst);
    const float* x = tic_vpu_data(core, a);
    const float* y = tic_vpu_data(core, b);
    const s32 dim = a->dim > b->dim ? a->dim : b->dim;

    for(s32 i = 0; i < dst->count; i++)
    {
        float sum = 0;

        for(s32 j = 0; j < dim; j++)
        {
            const float d = at(x, a, i, j) - at(y, b, i, j);
            sum += d * d;
        }

        out[i] = sqrtf(sum);
    }

    tic_vpu_cycles(core, (u64)dst->count * dim);
}

void tic_vpu_normalize(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a)
{
    float* out = tic_vpu_data(core, dst);
    const float* x = tic_vpu_data(core, a);

    for(s32 i = 0; i < dst->count; i++)
    {
        float sum = 0;

        for(s32 j = 0; j < dst->dim; j++)
            sum += at(x, a, i, j) * at(x, a, i, j);

        const float length = sqrtf(sum);

        for(s32 j = 0; j < dst->dim; j++)
            out[i * dst->dim + j] = length > 0 ? at(x, a, i, j) / length : 0;
    }

    tic_vpu_cycles(core, (u64)dst->count * dst->dim * 2);
}

void tic_vpu_cross(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b)
{
    float* out = tic_vpu_data(core, dst);
    const float* x = tic_vpu_data(core, a);
    const float* y = tic_vpu_data(core, b);

    for(s32 i = 0; i < dst->count; i++)
    {
        const float ax = at(x, a, i, 0), ay = at(x, a, i, 1);
        const float bx = at(y, b, i, 0), by = at(y, b, i, 1);

        if(dst->dim == 1)
            out[i] = ax * by - ay * bx;
        else
        {
            const float az = a->dim > 2 ? at(x, a, i, 2) : 0, bz = b->dim > 2 ? at(y, b, i, 2) : 0;
            float* v = &out[i * 3];

            v[0] = ay * bz - az * by;
            v[1] = az * bx - ax * bz;
            v[2] = ax * by - ay * bx;
        }
    }

    tic_vpu_cycles(core, (u64)dst->count * 6);
}

void tic_vpu_matmul(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* m)
{
    float* out = tic_vpu_data(core, dst);
    const float* x = tic_vpu_data(core, a);
    const float* rows = tic_vpu_data(core, m);

    for(s32 i = 0; i < dst->count; i++)
        for(s32 c = 0; c < dst->dim; c++)
        {
            float sum = 0;

            for(s32 r = 0; r < m->count; r++)
                sum += at(x, a, i, r) * rows[r * m->dim + c];

            out[i * dst->dim + c] = sum;
        }

    tic_vpu_cycles(core, (u64)dst->count * dst->dim * m->count);
}

void tic_vpu_init_api(tic_core* core)
{
    core->vpu.api = (tic_vpu_api){
        .alloc = tic_vpu_new,
        .free = tic_vpu_free,
        .data = tic_vpu_data,
        .op2 = tic_vpu_op2,
        .opk = tic_vpu_opk,
        .neg = tic_vpu_neg,
        .floor = tic_vpu_floor,
        .madd = tic_vpu_madd,
        .lerp = tic_vpu_lerp,
        .wrap = tic_vpu_wrap,
        .clamp = tic_vpu_clamp,
        .dot = tic_vpu_dot,
        .length = tic_vpu_length,
        .distance = tic_vpu_distance,
        .normalize = tic_vpu_normalize,
        .cross = tic_vpu_cross,
        .matmul = tic_vpu_matmul,
    };
}
