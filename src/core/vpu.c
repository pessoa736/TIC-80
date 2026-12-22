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
// is a batch's; then, in a batch's, its shape (count and dim, 16 bits each)
// and its floats. A batch is known by the offset of its floats alone, as the
// WASM API names it.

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
    if(count < 1 || dim < 1 || (s64)count * dim >= WORDS - FIRST - 1)
        return false;

    u32* ram = words(core);
    const u32 need = 2 + (u32)(count * dim);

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

        ram[at + 1] = (u32)count | (u32)dim << 16;
        memset(ram + at + 2, 0, (size_t)(need - 2) * 4);

        *batch = (tic_vpu_batch){.offset = (s32)(at + 2) * 4, .count = count, .dim = dim};
        settle(core);
        return true;
    }

    return false;
}

// The header of the batch at offset, -1 for none there.
static s32 headerOf(tic_core* core, s32 offset)
{
    if(offset % 4 || offset < (FIRST + 2) * 4 || offset >= TIC_VPU_SIZE)
        return -1;

    // a header is where the row of blocks says one is
    const u32* ram = words(core);
    const u32 target = (u32)offset / 4 - 2;

    for(u32 at = FIRST; at < WORDS && ram[at] >> 1; at += ram[at] >> 1)
        if(at == target)
            return (ram[at] & 1) ? (s32)at : -1;
        else if(at > target)
            break;

    return -1;
}

bool tic_vpu_batch_at(tic_core* core, s32 offset, tic_vpu_batch* batch)
{
    const s32 at = headerOf(core, offset);

    if(at < 0)
        return false;

    const u32 shape = words(core)[at + 1];
    *batch = (tic_vpu_batch){.offset = offset, .count = (s32)(shape & 0xffff), .dim = (s32)(shape >> 16)};
    return true;
}

void tic_vpu_free(tic_core* core, const tic_vpu_batch* batch)
{
    const s32 at = headerOf(core, batch->offset);

    if(at < 0)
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
// Whether b broadcasts into count vectors of dim.
static bool fitsShape(s32 count, s32 dim, const tic_vpu_batch* b)
{
    return tic_vpu_fits(&(tic_vpu_batch){.count = count, .dim = dim}, b);
}

// a's and b's widest dim, when the two go together, else 0
static s32 dim2(const tic_vpu_batch* a, const tic_vpu_batch* b)
{
    return a->dim == b->dim || b->dim == 1 ? a->dim : a->dim == 1 ? b->dim
                                                                  : 0;
}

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
    if(!(tic_vpu_fits(dst, a) && tic_vpu_fits(dst, b)))
        return;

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
    if(!(tic_vpu_fits(dst, a)))
        return;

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
    if(!(tic_vpu_fits(dst, a)))
        return;

    float* out = tic_vpu_data(core, dst);
    const float* x = tic_vpu_data(core, a);

    for(s32 i = 0; i < dst->count; i++)
        for(s32 j = 0; j < dst->dim; j++)
            out[i * dst->dim + j] = floorf(at(x, a, i, j));

    tic_vpu_cycles(core, (u64)dst->count * dst->dim);
}

void tic_vpu_madd(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* src, float k)
{
    if(!(tic_vpu_fits(dst, src)))
        return;

    float* out = tic_vpu_data(core, dst);
    const float* s = tic_vpu_data(core, src);

    for(s32 i = 0; i < dst->count; i++)
        for(s32 j = 0; j < dst->dim; j++)
            out[i * dst->dim + j] += at(s, src, i, j) * k;

    tic_vpu_cycles(core, (u64)dst->count * dst->dim);
}

void tic_vpu_lerp(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* to, float t)
{
    if(!(tic_vpu_fits(dst, to)))
        return;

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
    if(!(tic_vpu_fits(dst, size)))
        return;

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
    if(!(tic_vpu_fits(dst, lo) && tic_vpu_fits(dst, hi)))
        return;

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
    if(!(dst->dim == 1 && fitsShape(dst->count, dim2(a, b), a) && fitsShape(dst->count, dim2(a, b), b)))
        return;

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
    if(!(dst->dim == 1 && fitsShape(dst->count, a->dim, a)))
        return;

    tic_vpu_dot(core, dst, a, a);

    float* out = tic_vpu_data(core, dst);

    for(s32 i = 0; i < dst->count; i++)
        out[i] = sqrtf(out[i]);
}

void tic_vpu_distance(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b)
{
    if(!(dst->dim == 1 && fitsShape(dst->count, dim2(a, b), a) && fitsShape(dst->count, dim2(a, b), b)))
        return;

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
    if(!(tic_vpu_fits(dst, a)))
        return;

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
    if(!((dst->dim == 3 ? dim2(a, b) == 3 : dst->dim == 1 && dim2(a, b) == 2) && fitsShape(dst->count, a->dim, a) && fitsShape(dst->count, b->dim, b)))
        return;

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
    if(!(m->count == a->dim && dst->dim == m->dim && fitsShape(dst->count, a->dim, a) && dst->offset != a->offset && dst->offset != m->offset))
        return;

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

tic_vpu_status tic_vpu_run(tic_core* core, tic_vpu_do what, s32 op, s32 dstName, s32 aName, s32 bName, float k)
{
    tic_vpu_batch dst, a, b;

    // these take one batch after dst
    const bool one = what == TIC_VPU_DO_OPK || what == TIC_VPU_DO_MADD || what == TIC_VPU_DO_LERP || what == TIC_VPU_DO_WRAP || what == TIC_VPU_DO_FLOOR || what == TIC_VPU_DO_NORMALIZE || what == TIC_VPU_DO_LENGTH;

    if((u32)what > TIC_VPU_DO_MATMUL)
        return TIC_VPU_UNKNOWN;

    if(!tic_vpu_batch_at(core, dstName, &dst) || !tic_vpu_batch_at(core, aName, &a))
        return TIC_VPU_NO_BATCH;

    if(one)
        b = a;
    else if(!tic_vpu_batch_at(core, bName, &b))
        return TIC_VPU_NO_BATCH;

    const s32 dim = dim2(&a, &b);
    const bool pair = fitsShape(dst.count, a.dim, &a) && fitsShape(dst.count, b.dim, &b);
    const bool opOk = op >= TIC_VPU_ADD && op <= TIC_VPU_MAX;
    bool ok = false;

    switch(what)
    {
        case TIC_VPU_DO_OP: ok = opOk && tic_vpu_fits(&dst, &a) && tic_vpu_fits(&dst, &b); break;
        case TIC_VPU_DO_CLAMP: ok = tic_vpu_fits(&dst, &a) && tic_vpu_fits(&dst, &b); break;
        case TIC_VPU_DO_OPK: ok = opOk && tic_vpu_fits(&dst, &a); break;
        case TIC_VPU_DO_MADD:
        case TIC_VPU_DO_LERP:
        case TIC_VPU_DO_WRAP:
        case TIC_VPU_DO_FLOOR:
        case TIC_VPU_DO_NORMALIZE: ok = tic_vpu_fits(&dst, &a); break;
        case TIC_VPU_DO_LENGTH: ok = dst.dim == 1 && pair; break;
        case TIC_VPU_DO_DOT:
        case TIC_VPU_DO_DISTANCE: ok = dst.dim == 1 && dim && pair; break;
        case TIC_VPU_DO_CROSS: ok = (dst.dim == 3 ? dim == 3 : dst.dim == 1 && dim == 2) && pair; break;
        case TIC_VPU_DO_MATMUL: ok = b.count == a.dim && dst.dim == b.dim && pair && dstName != aName && dstName != bName; break;
    }

    if(!ok)
        return TIC_VPU_SHAPES;

    switch(what)
    {
        case TIC_VPU_DO_OP: tic_vpu_op2(core, (tic_vpu_op)op, &dst, &a, &b); break;
        case TIC_VPU_DO_OPK: tic_vpu_opk(core, (tic_vpu_op)op, &dst, &a, k); break;
        case TIC_VPU_DO_MADD: tic_vpu_madd(core, &dst, &a, k); break;
        case TIC_VPU_DO_LERP: tic_vpu_lerp(core, &dst, &a, k); break;
        case TIC_VPU_DO_WRAP: tic_vpu_wrap(core, &dst, &a); break;
        case TIC_VPU_DO_CLAMP: tic_vpu_clamp(core, &dst, &a, &b); break;
        case TIC_VPU_DO_FLOOR: tic_vpu_floor(core, &dst, &a); break;
        case TIC_VPU_DO_NORMALIZE: tic_vpu_normalize(core, &dst, &a); break;
        case TIC_VPU_DO_LENGTH: tic_vpu_length(core, &dst, &a); break;
        case TIC_VPU_DO_DOT: tic_vpu_dot(core, &dst, &a, &b); break;
        case TIC_VPU_DO_DISTANCE: tic_vpu_distance(core, &dst, &a, &b); break;
        case TIC_VPU_DO_CROSS: tic_vpu_cross(core, &dst, &a, &b); break;
        case TIC_VPU_DO_MATMUL: tic_vpu_matmul(core, &dst, &a, &b); break;
    }

    return TIC_VPU_OK;
}

static u32 readBytes(tic_core* core, s32 reg, s32 size)
{
    const u8* bytes = (u8*)core->vpu.ram + reg;
    u32 value = 0;

    for(s32 i = 0; i < size; i++)
        value |= (u32)bytes[i] << (8 * i);

    return value;
}

static void writeBytes(tic_core* core, s32 reg, u32 value, s32 size)
{
    u8* bytes = (u8*)core->vpu.ram + reg;

    for(s32 i = 0; i < size; i++)
        bytes[i] = (u8)(value >> (8 * i));
}

// a component of a batch by the registers, NULL with STATUS set for none
static float* component(tic_core* core, tic_vpu_status* status)
{
    tic_vpu_batch batch;

    if(!tic_vpu_batch_at(core, (s32)readBytes(core, TIC_VPU_REG_DST, 2), &batch))
    {
        *status = TIC_VPU_NO_BATCH;
        return NULL;
    }

    const s32 i = (s32)readBytes(core, TIC_VPU_REG_I, 2), j = (s32)readBytes(core, TIC_VPU_REG_J, 2);

    if(i >= batch.count || j >= batch.dim)
    {
        *status = TIC_VPU_INDEX;
        return NULL;
    }

    return tic_vpu_data(core, &batch) + i * batch.dim + j;
}

void tic_vpu_command(tic_core* core)
{
    const u32 cmd = readBytes(core, TIC_VPU_REG_CMD, 1);
    tic_vpu_status status = TIC_VPU_OK;

    if(!cmd)
        return;

    const s32 value = (s32)readBytes(core, TIC_VPU_REG_VALUE, 4);

    switch(cmd)
    {
        case TIC_VPU_CMD_NEW:
        {
            tic_vpu_batch batch;

            if(tic_vpu_new(core, (s32)readBytes(core, TIC_VPU_REG_I, 2), (s32)readBytes(core, TIC_VPU_REG_J, 2), &batch))
                writeBytes(core, TIC_VPU_REG_DST, (u32)batch.offset, 2);
            else
            {
                writeBytes(core, TIC_VPU_REG_DST, 0, 2);
                status = TIC_VPU_FULL;
            }
            break;
        }
        case TIC_VPU_CMD_FREE:
        {
            tic_vpu_batch batch;

            if(tic_vpu_batch_at(core, (s32)readBytes(core, TIC_VPU_REG_DST, 2), &batch))
                tic_vpu_free(core, &batch);
            else
                status = TIC_VPU_NO_BATCH;
            break;
        }
        case TIC_VPU_CMD_GET:
        {
            const float* x = component(core, &status);

            if(x)
            {
                const float fixed = *x * 65536.0f;
                const s32 out = fixed >= 2147483647.0f ? 2147483647 : fixed <= -2147483648.0f ? (s32)-2147483647 - 1
                                                                                              : (s32)lrintf(fixed);
                writeBytes(core, TIC_VPU_REG_VALUE, (u32)out, 4);
            }
            break;
        }
        case TIC_VPU_CMD_SET:
        {
            float* x = component(core, &status);

            if(x)
                *x = (float)value / 65536.0f;
            break;
        }
        case TIC_VPU_CMD_RUN:
            status = tic_vpu_run(core, (tic_vpu_do)readBytes(core, TIC_VPU_REG_WHAT, 1), (s32)readBytes(core, TIC_VPU_REG_OP, 1),
                                 (s32)readBytes(core, TIC_VPU_REG_DST, 2), (s32)readBytes(core, TIC_VPU_REG_A, 2),
                                 (s32)readBytes(core, TIC_VPU_REG_B, 2), (float)value / 65536.0f);
            break;
        default:
            status = TIC_VPU_UNKNOWN;
    }

    writeBytes(core, TIC_VPU_REG_STATUS, status, 1);
    writeBytes(core, TIC_VPU_REG_CMD, 0, 1);
}

void tic_vpu_init_api(tic_core* core)
{
    core->vpu.api = (tic_vpu_api){
        .alloc = tic_vpu_new,
        .at = tic_vpu_batch_at,
        .run = tic_vpu_run,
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
