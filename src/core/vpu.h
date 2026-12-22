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

#pragma once

#include "core.h"
#include "tic.h"

#include <stdbool.h>

// The vVPU: operations in C on batches of vectors, count vectors of dim
// float components each. A vector is a batch of one; a matrix is a batch
// whose vectors are its rows.
//
// Its RAM is its own, 64 KB after the 96 KB of the TIC-80's, from 0x18000
// to 0x27FFF: peek, poke and memcpy reach it, a WASM cart's memory does
// not (C and Rust use it through the API). The first 64 bytes are its
// registers, the rest holds the batches. Full, a new batch is an error, as
// on the consoles of the time. Its clock is the Super FX's, 10.7 MHz: a
// component an operation touches is a cycle.

enum
{
    TIC_VPU_ADDR = 0x18000,
    TIC_VPU_SIZE = 0x10000,
    TIC_VPU_REGS = 64,
};

// What the registers say, little endian, for the languages that read them
// with peek: the bytes the batches take, the bytes free and the batches.
enum
{
    TIC_VPU_REG_USED = 0,
    TIC_VPU_REG_FREE = 4,
    TIC_VPU_REG_BATCHES = 8,

    // Commands, for a language with peek and poke but no vec: set the
    // registers after CMD, then write CMD, which runs it and goes back to 0.
    // Batches are named by offset (16 bits); VALUE is a number in 16.16
    // fixed point, a whole number times 65536.
    TIC_VPU_REG_STATUS = 12, // u8, tic_vpu_status
    TIC_VPU_REG_CMD = 13,    // u8, TIC_VPU_CMD_*
    TIC_VPU_REG_WHAT = 14,   // u8, tic_vpu_do, for RUN
    TIC_VPU_REG_OP = 15,     // u8, tic_vpu_op, for RUN's OP and OPK
    TIC_VPU_REG_DST = 16,    // u16
    TIC_VPU_REG_A = 18,      // u16
    TIC_VPU_REG_B = 20,      // u16
    TIC_VPU_REG_I = 22,      // u16, a vector, or NEW's count
    TIC_VPU_REG_J = 24,      // u16, a component, or NEW's dim
    TIC_VPU_REG_VALUE = 28,  // s32, 16.16
};

enum
{
    TIC_VPU_CMD_NEW = 1, // DST = a batch of I vectors of J
    TIC_VPU_CMD_FREE,    // DST
    TIC_VPU_CMD_GET,     // VALUE = DST[I][J]
    TIC_VPU_CMD_SET,     // DST[I][J] = VALUE
    TIC_VPU_CMD_RUN,     // WHAT with OP, DST, A, B and VALUE as k
};

// The whole RAM free, as a cart starts.
void tic_vpu_reset(tic_core* core);

// A new batch of zeros, false when the RAM is full or the shape is wrong.
bool tic_vpu_new(tic_core* core, s32 count, s32 dim, tic_vpu_batch* batch);
void tic_vpu_free(tic_core* core, const tic_vpu_batch* batch);
// The batch whose floats start at offset, false when none does.
bool tic_vpu_batch_at(tic_core* core, s32 offset, tic_vpu_batch* batch);
float* tic_vpu_data(tic_core* core, const tic_vpu_batch* batch);

// The byte of the vVPU RAM at address (TIC_VPU_ADDR and up), NULL out of it.
u8* tic_vpu_byte(tic_core* core, s32 address);

// dst = a op b, each one broadcast when it has 1 vector, or 1 component:
// a scalar is a batch of one of dim 1. dst has the shape of the larger.
void tic_vpu_op2(tic_core* core, tic_vpu_op op, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b);
// dst = a op scalar
void tic_vpu_opk(tic_core* core, tic_vpu_op op, const tic_vpu_batch* dst, const tic_vpu_batch* a, float k);
void tic_vpu_neg(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a);
void tic_vpu_floor(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a);

// In place: dst += src * k
void tic_vpu_madd(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* src, float k);
// dst += (to - dst) * t
void tic_vpu_lerp(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* to, float t);
// every component into [0, size): the screen's sides meet
void tic_vpu_wrap(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* size);
void tic_vpu_clamp(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* lo, const tic_vpu_batch* hi);

// Into dst, of count vectors of dim 1: dot, length, distance.
void tic_vpu_dot(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b);
void tic_vpu_length(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a);
void tic_vpu_distance(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b);
void tic_vpu_normalize(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a);
// 3D: dst is 3D; 2D: dst has dim 1, the z of the 3D one
void tic_vpu_cross(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b);
// dst[i] = a[i] * m, m's vectors its rows: a's dim rows of dst's dim
void tic_vpu_matmul(tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* m);

// The cycles of the vVPU clock this frame (tic_core.clock).
void tic_vpu_cycles(tic_core* core, u64 cycles);

// The operations into core->vpu.api, for the bindings.
void tic_vpu_init_api(tic_core* core);

// dst, a and b are batches by offset; checks they are and that their shapes
// go together, then does what.
tic_vpu_status tic_vpu_run(tic_core* core, tic_vpu_do what, s32 op, s32 dst, s32 a, s32 b, float k);

// Runs the command in the registers, when CMD isn't 0.
void tic_vpu_command(tic_core* core);
