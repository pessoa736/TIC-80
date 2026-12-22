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

#include "core/core.h"

#define dbg(...) printf(__VA_ARGS__)
//define dbg(...)

#include "tools.h"

#include <ctype.h>

// Avoid redefining u* and s*
#define d_m3ShortTypesDefined 1
typedef int8_t i8;
typedef int16_t i16;
typedef int32_t i32;
typedef int64_t i64;
typedef double f64;
typedef float f32;

#include "wasm3.h"
#include "m3_exec_defs.h"
#include "m3_exception.h"
#include "m3_env.h"
#include "m3_core.h"

IM3Function BDR_function;
IM3Function SCN_function;
IM3Function TIC_function;
IM3Function BOOT_function;
IM3Function MENU_function;

#define FATAL(msg, ...)                                    \
    {                                                      \
        printf("Error: [Fatal] " msg "\n", ##__VA_ARGS__); \
        goto _onfatal;                                     \
    }
#define WASM_STACK_SIZE 64 * 1024

static M3Result SuppressLookupFailure(M3Result i_result)
{
    if(i_result == m3Err_functionLookupFailed)
        return m3Err_none;
    else
        return i_result;
}

M3Result wasm_load(IM3Runtime runtime, const char* fn)
{
    M3Result result = m3Err_none;

    u8* wasm = NULL;
    u32 fsize = 0;

    FILE* f = fopen(fn, "rb");
    if(!f)
    {
        return "cannot open file";
    }
    fseek(f, 0, SEEK_END);
    fsize = ftell(f);
    fseek(f, 0, SEEK_SET);

    if(fsize < 8)
    {
        result = "file is too small";
        goto done;
    }
    else if(fsize > 10 * 1024 * 1024)
    {
        result = "file too big";
        goto done;
    }

    wasm = (u8*)malloc(fsize);
    if(!wasm)
    {
        result = "cannot allocate memory for wasm binary";
        goto done;
    }

    if(fread(wasm, 1, fsize, f) != fsize)
    {
        free(wasm);
        result = "cannot read file";
        goto done;
    }

    {
        IM3Module module;

        result = m3_ParseModule(runtime->environment, &module, wasm, fsize);

        if(!result)
            result = m3_LoadModule(runtime, module);

        // the module reads its code out of this buffer and keeps it while it
        // is loaded; on either error it is freed or unlinked and reads nothing
        if(result)
            free(wasm);
    }

done:
    fclose(f);

    return result;
}

/*
M3Result wasm_call  (IM3Runtime runtime, const char* name, int argc, void* argv)
{
    M3Result result = m3Err_none;

    IM3Function func;
    result = m3_FindFunction (&func, runtime, name);
    if (result) return result;

    result = m3_CallWithArgs (func, argc, argv);
    if (result) return result;

    return result;
}
*/
M3Result wasm_dump(IM3Runtime runtime)
{
    uint32_t len;
    uint8_t* mem = m3_GetMemory(runtime, &len, 0);
    if(mem)
    {
        FILE* f = fopen("wasm3_dump.bin", "wb");
        if(!f)
        {
            return "cannot open file";
        }
        if(fwrite(mem, 1, len, f) != len)
        {
            return "cannot write file";
        }
        fclose(f);
    }
    return m3Err_none;
}

static tic_core* getWasmCore(IM3Runtime ctx)
{
    return (tic_core*)ctx->userdata;
}

m3ApiRawFunction(wasmtic_line)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(float, x0);
    m3ApiGetArg(float, y0);
    m3ApiGetArg(float, x1);
    m3ApiGetArg(float, y1);
    m3ApiGetArg(int32_t, color);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.line(tic, x0, y0, x1, y1, color);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_circ)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArg(int32_t, radius);
    m3ApiGetArg(int32_t, color);

    if(radius >= 0)
    {
        tic_core* core = getWasmCore(runtime);
        tic_mem* tic = (tic_mem*)core;
        core->api.circ(tic, x, y, radius, color);
    }

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_circb)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArg(int32_t, radius);
    m3ApiGetArg(int32_t, color);

    if(radius >= 0)
    {
        tic_core* core = getWasmCore(runtime);
        tic_mem* tic = (tic_mem*)core;
        core->api.circb(tic, x, y, radius, color);
    }

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_elli)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArg(int32_t, a);
    m3ApiGetArg(int32_t, b);
    m3ApiGetArg(int32_t, color);

    if(a >= 0 && b >= 0)
    {
        tic_core* core = getWasmCore(runtime);
        tic_mem* tic = (tic_mem*)core;
        core->api.elli(tic, x, y, a, b, color);
    }

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_ellib)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArg(int32_t, a);
    m3ApiGetArg(int32_t, b);
    m3ApiGetArg(int32_t, color);

    if(a >= 0 && b >= 0)
    {
        tic_core* core = getWasmCore(runtime);
        tic_mem* tic = (tic_mem*)core;
        core->api.ellib(tic, x, y, a, b, color);
    }

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_paint)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArg(int32_t, color);
    m3ApiGetArg(int8_t, bordercolor);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;
    core->api.paint(tic, x, y, color, bordercolor);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_rect)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArg(int32_t, w);
    m3ApiGetArg(int32_t, h);
    m3ApiGetArg(int32_t, color);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.rect(tic, x, y, w, h, color);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_rectb)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArg(int32_t, w);
    m3ApiGetArg(int32_t, h);
    m3ApiGetArg(int32_t, color);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.rectb(tic, x, y, w, h, color);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_rrect)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArg(int32_t, w);
    m3ApiGetArg(int32_t, h);
    m3ApiGetArg(int32_t, color);
    m3ApiGetArg(int32_t, radius);
    m3ApiGetArg(float, exponent);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.rrect(tic, x, y, w, h, color, radius, exponent);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_rrectb)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArg(int32_t, w);
    m3ApiGetArg(int32_t, h);
    m3ApiGetArg(int32_t, color);
    m3ApiGetArg(int32_t, radius);
    m3ApiGetArg(float, exponent);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.rrectb(tic, x, y, w, h, color, radius, exponent);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_tri)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(float, x1);
    m3ApiGetArg(float, y1);
    m3ApiGetArg(float, x2);
    m3ApiGetArg(float, y2);
    m3ApiGetArg(float, x3);
    m3ApiGetArg(float, y3);
    m3ApiGetArg(int32_t, color);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.tri(tic, x1, y1, x2, y2, x3, y3, color);

    m3ApiSuccess();
}

// ttri x1 y1 x2 y2 x3 y3 u1 v1 u2 v2 u3 v3 [texsrc=0] [trans=-1] [z1 z2 z3 depth]
m3ApiRawFunction(wasmtic_ttri)
{
    (void)_ctx;
    m3ApiGetArg(float, x1);
    m3ApiGetArg(float, y1);
    m3ApiGetArg(float, x2);
    m3ApiGetArg(float, y2);
    m3ApiGetArg(float, x3);
    m3ApiGetArg(float, y3);
    m3ApiGetArg(float, u1);
    m3ApiGetArg(float, v1);
    m3ApiGetArg(float, u2);
    m3ApiGetArg(float, v2);
    m3ApiGetArg(float, u3);
    m3ApiGetArg(float, v3);
    m3ApiGetArg(int32_t, texsrc);
    m3ApiGetArgMem(u8*, trans_colors);
    m3ApiGetArg(int8_t, colorCount);
    m3ApiGetArg(float, z1);
    m3ApiGetArg(float, z2);
    m3ApiGetArg(float, z3);
    m3ApiGetArg(bool, depth);
    if(trans_colors == NULL)
    {
        colorCount = 0;
    }

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.ttri(tic, x1, y1, x2, y2, x3, y3,
                   u1, v1, u2, v2, u3, v3, texsrc, trans_colors, colorCount, z1, z2, z3, depth);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_trib)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(float, x1);
    m3ApiGetArg(float, y1);
    m3ApiGetArg(float, x2);
    m3ApiGetArg(float, y2);
    m3ApiGetArg(float, x3);
    m3ApiGetArg(float, y3);
    m3ApiGetArg(int32_t, color);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.trib(tic, x1, y1, x2, y2, x3, y3, color);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_cls)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int8_t, color);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    color = (color == -1) ? 0 : color;

    core->api.cls(tic, color);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_btn)
{
    (void)_ctx;
    (void)_mem;
    // TODO: should this be boolean, how to deal with
    // this being multi-typed
    m3ApiReturnType(int32_t);

    m3ApiGetArg(int32_t, index);

    tic_core* core = getWasmCore(runtime);

    // -1 is a default placeholder here for `id`, but one that `core->api.btn` already understands, so
    // it just gets passed straight thru

    m3ApiReturn(core->api.btn((tic_mem*)core, index));
}

m3ApiRawFunction(wasmtic_btnp)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);

    m3ApiGetArg(int32_t, index);
    m3ApiGetArg(int32_t, hold);
    m3ApiGetArg(int32_t, period);

    tic_core* core = getWasmCore(runtime);

    // -1 is the "default" placeholder for index, hold, and period but the TIC side API
    // knows this so we don't need to do any transaction, we can just pass the -1 values
    // straight thru

    u32 pressed = core->api.btnp((tic_mem*)core, index, hold, period);
    m3ApiReturn((int32_t)(pressed ? 1 : 0));
}

m3ApiRawFunction(wasmtic_btnr)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);

    m3ApiGetArg(int32_t, index);

    tic_core* core = getWasmCore(runtime);

    // -1 is a default placeholder here for `id`, but one that `core->api.btnr` already understands, so
    // it just gets passed straight thru

    m3ApiReturn(core->api.btnr((tic_mem*)core, index));
}

m3ApiRawFunction(wasmtic_key)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);

    m3ApiGetArg(int32_t, index);

    if(index == -1)
    {
        index = tic_key_unknown;
    }

    tic_core* core = getWasmCore(runtime);

    m3ApiReturn(core->api.key((tic_mem*)core, (tic_key)(index)));
}

m3ApiRawFunction(wasmtic_keyp)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);

    m3ApiGetArg(int8_t, index);
    m3ApiGetArg(int32_t, hold);
    m3ApiGetArg(int32_t, period);

    if(index == -1)
    {
        index = tic_key_unknown;
    }

    tic_core* core = getWasmCore(runtime);

    m3ApiReturn(core->api.keyp((tic_mem*)core, index, hold, period));
}

m3ApiRawFunction(wasmtic_keyr)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);

    m3ApiGetArg(int32_t, index);

    if(index == -1)
    {
        index = tic_key_unknown;
    }

    tic_core* core = getWasmCore(runtime);

    m3ApiReturn(core->api.keyr((tic_mem*)core, (tic_key)(index)));
}

m3ApiRawFunction(wasmtic_fget)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);

    m3ApiGetArg(int32_t, sprite_index);
    m3ApiGetArg(int8_t, flag);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    m3ApiReturn(core->api.fget(tic, sprite_index, flag) ? 1 : 0);
}

m3ApiRawFunction(wasmtic_fset)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, sprite_index);
    m3ApiGetArg(int8_t, flag);
    m3ApiGetArg(bool, value);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.fset(tic, sprite_index, flag, value);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_mget)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);

    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    m3ApiReturn(core->api.mget(tic, x, y));
}

m3ApiRawFunction(wasmtic_mset)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArg(int32_t, value);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.mset(tic, x, y, (u8)(value));

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_peek)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);

    m3ApiGetArg(int32_t, address);
    m3ApiGetArg(int8_t, bits);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    m3ApiReturn(core->api.peek(tic, address, bits));
}

m3ApiRawFunction(wasmtic_peek4)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);

    m3ApiGetArg(int32_t, address);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    m3ApiReturn(core->api.peek4(tic, address));
}

m3ApiRawFunction(wasmtic_peek2)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);

    m3ApiGetArg(int32_t, address);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    m3ApiReturn(core->api.peek2(tic, address));
}

m3ApiRawFunction(wasmtic_peek1)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);

    m3ApiGetArg(int32_t, address);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    m3ApiReturn(core->api.peek1(tic, address));
}

m3ApiRawFunction(wasmtic_poke)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, address);
    m3ApiGetArg(int8_t, value);
    m3ApiGetArg(int8_t, bits);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.poke(tic, address, value, bits);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_poke4)
{
    (void)_ctx;
    (void)_mem;

    m3ApiGetArg(int32_t, address);
    m3ApiGetArg(int8_t, value);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.poke4(tic, address, value);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_poke2)
{
    (void)_ctx;
    (void)_mem;

    m3ApiGetArg(int32_t, address);
    m3ApiGetArg(int8_t, value);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.poke2(tic, address, value);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_poke1)
{
    (void)_ctx;
    (void)_mem;

    m3ApiGetArg(int32_t, address);
    m3ApiGetArg(int8_t, value);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.poke1(tic, address, value);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_pmem)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(uint32_t);

    m3ApiGetArg(int32_t, address);
    m3ApiGetArg(int64_t, value);
    bool writeToStorage = true;

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    // read value
    if(value == -1)
    {
        writeToStorage = false;
    };

    // TODO: this should move into core->api.pmem, should it not?
    if(address < 0 || address >= (s32)TIC_PERSISTENT_SIZE)
    {
        m3ApiReturn(0);
    }
    else
    {
        u32 val = core->api.pmem(tic, address, (u32)value, writeToStorage);
        m3ApiReturn(val);
    }
}

m3ApiRawFunction(wasmtic_pix)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);

    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArg(int8_t, color);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    bool getPixel = color < 0;
    u8 pix = core->api.pix(tic, x, y, color, getPixel);
    m3ApiReturn(pix);
}

m3ApiRawFunction(wasmtic_spr)
{
    (void)_ctx;
    m3ApiGetArg(int32_t, index);
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArgMem(u8*, trans_colors);
    m3ApiGetArg(int8_t, colorCount);
    if(trans_colors == NULL)
    {
        colorCount = 0;
    }
    m3ApiGetArg(int32_t, scale);
    m3ApiGetArg(int32_t, flip);
    m3ApiGetArg(int32_t, rotate);
    m3ApiGetArg(int32_t, w);
    m3ApiGetArg(int32_t, h);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    // defaults
    if(scale == -1)
    {
        scale = 1;
    }
    if(flip == -1)
    {
        flip = 0;
    }
    if(rotate == -1)
    {
        rotate = 0;
    }
    if(w == -1)
    {
        w = 1;
    }
    if(h == -1)
    {
        h = 1;
    }

    core->api.spr(tic, index, x, y, w, h, trans_colors, colorCount, scale, flip, rotate);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_clip)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArg(int32_t, w);
    m3ApiGetArg(int32_t, h);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    // defaults
    if(x == -1)
    {
        x = 0;
    }
    if(y == -1)
    {
        y = 0;
    }
    if(w == -1)
    {
        w = TIC80_WIDTH;
    }
    if(h == -1)
    {
        h = TIC80_HEIGHT;
    }

    core->api.clip(tic, x, y, w, h);

    m3ApiSuccess();
}

struct MapData
{
    int32_t func_index;
    uint32_t user_data;
    uint32_t res_ptr;
};
struct RemapInfo
{
    uint32_t data;
    IM3Function fun;
    tic_core* core;
    uint8_t* mem;
    RemapResult* wasm_result;
};
static void wasm_remap(void* data, s32 x, s32 y, RemapResult* result)
{
    if(data == NULL) return;
    struct RemapInfo* rdata = (struct RemapInfo*)data;
    IM3Function fun = rdata->fun;
    // : )
    uint8_t* _mem = rdata->mem;

    *rdata->wasm_result = *result;
    M3Result res = m3_CallV(fun, rdata->data, x, y, m3ApiPtrToOffset(rdata->wasm_result));
    if(res)
    {
        rdata->core->data->error(rdata->core->data->data, res);
        return;
    }

    *result = *rdata->wasm_result;
}
m3ApiRawFunction(wasmtic_map)
{
    (void)_ctx;
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArg(int32_t, w);
    m3ApiGetArg(int32_t, h);
    m3ApiGetArg(int32_t, sx);
    m3ApiGetArg(int32_t, sy);
    m3ApiGetArgMem(u8*, trans_colors);
    m3ApiGetArg(int8_t, colorCount);
    if(trans_colors == NULL)
    {
        colorCount = 0;
    }
    m3ApiGetArg(int8_t, scale);
    m3ApiGetArg(i32, map_data_ptr);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;
    // depends on their only being 1 module, which SHOULD:tm: be true
    struct RemapInfo info = {.mem = _mem, .core = (tic_core*)tic};
    // an offset that does not land on a map leaves the call without a remapper
    struct MapData* map_data = map_data_ptr > 0 ? (struct MapData*)m3ApiOffsetToPtr(map_data_ptr) : NULL;

    if(map_data)
    {
        m3_GetTableFunction(&info.fun, runtime->modules, map_data->func_index);
        info.data = map_data->user_data;
        info.wasm_result = (RemapResult*)m3ApiOffsetToPtr(map_data->res_ptr);
    }
    // defaults
    if(x == -1)
    {
        x = 0;
    }
    if(y == -1)
    {
        y = 0;
    }
    if(w == -1)
    {
        w = 30;
    }
    if(h == -1)
    {
        h = 17;
    }
    if(scale == -1)
    {
        scale = 1;
    }

    core->api.map(tic, x, y, w, h, sx, sy, trans_colors, colorCount, scale, map_data ? &wasm_remap : NULL, map_data ? &info : NULL);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_print)
{
    (void)_ctx;
    m3ApiReturnType(int32_t);

    m3ApiGetArgMem(const char*, text);
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArg(int8_t, color);
    // optional arguments, but we'll force people to pass them all
    // let the pre-language APIs deal with simplifying
    m3ApiGetArg(int8_t, fixed);
    m3ApiGetArg(int8_t, scale);
    m3ApiGetArg(int8_t, alt);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    // TODO: how to deal with defaults when we can't pass -1 as a bool?

    int32_t text_width;
    if(scale == 0)
    {
        text_width = 0;
    }
    else
    {
        text_width = core->api.print(tic, text, x, y, color, fixed, scale, alt);
    }
    m3ApiReturn(text_width);
}

m3ApiRawFunction(wasmtic_font)
{
    (void)_ctx;
    m3ApiReturnType(int32_t);

    m3ApiGetArgMem(const char*, text);
    m3ApiGetArg(int32_t, x);
    m3ApiGetArg(int32_t, y);
    m3ApiGetArgMem(u8*, trans_colors);
    m3ApiGetArg(int8_t, trans_count);
    if(trans_colors == NULL)
    {
        trans_count = 0;
    }
    m3ApiGetArg(int8_t, char_width);
    m3ApiGetArg(int8_t, char_height);
    m3ApiGetArg(bool, fixed);
    m3ApiGetArg(int8_t, scale);
    m3ApiGetArg(bool, alt);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    if(scale == -1)
    {
        scale = 1;
    }
    if(char_width == -1)
    {
        char_width = TIC_SPRITESIZE;
    }
    if(char_height == -1)
    {
        char_height = TIC_SPRITESIZE;
    }

    int32_t text_width;
    if(scale == 0)
    {
        text_width = 0;
    }
    else
    {
        text_width = core->api.font(tic, text, x, y, trans_colors, trans_count, char_width, char_height, fixed, scale, alt);
    }
    m3ApiReturn(text_width);
}

// audio

// id [note] [duration=-1] [channel=0] [volume=15] [speed=0]
m3ApiRawFunction(wasmtic_sfx)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, sfx_id);
    m3ApiGetArg(int32_t, note);
    m3ApiGetArg(int32_t, octave);
    m3ApiGetArg(int32_t, duration);
    m3ApiGetArg(int32_t, channel);
    m3ApiGetArg(int32_t, volumeLeft);
    m3ApiGetArg(int32_t, volumeRight);
    m3ApiGetArg(int32_t, speed);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    if(channel >= 0 && channel < TIC_SOUND_CHANNELS)
    {
        core->api.sfx(tic, sfx_id, note, octave, duration, channel, volumeLeft & 0xf, volumeRight & 0xf, speed);
    }

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_music)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, track);
    m3ApiGetArg(int32_t, frame);
    m3ApiGetArg(int32_t, row);
    m3ApiGetArg(bool, loop);
    m3ApiGetArg(bool, sustain);
    m3ApiGetArg(int32_t, tempo);
    m3ApiGetArg(int32_t, speed);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    // TODO: defaults... how with bool vs int

    if(track > MUSIC_TRACKS - 1)
        m3ApiTrap("invalid music track index");

    core->api.music(tic, track, frame, row, loop, sustain, tempo, speed);

    m3ApiSuccess();
}

// memory

m3ApiRawFunction(wasmtic_memset)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, address);
    m3ApiGetArg(int32_t, value);
    m3ApiGetArg(int32_t, length);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.memset(tic, address, (u8)(value), length);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_memcpy)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, dest);
    m3ApiGetArg(int32_t, src);
    m3ApiGetArg(int32_t, length);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.memcpy(tic, dest, src, length);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_exit)
{
    (void)_ctx;
    (void)_mem;
    (void)_sp;
    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    core->api.exit(tic);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_sync)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, mask);
    m3ApiGetArg(int8_t, bank);
    m3ApiGetArg(int8_t, tocart);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    bool toCart;

    if(mask == -1)
    {
        mask = 0;
    }
    if(bank == -1)
    {
        bank = 0;
    }
    toCart = (tocart == -1 || tocart == 0) ? false : true;

    // TODO: how to throw error if bank out of bounds?
    if(bank >= 0 && bank < TIC_BANKS)
        core->api.sync(tic, mask, bank, toCart);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_time)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(float); // 32 bit float

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    m3ApiReturn((float)(core->api.time(tic)));
}

m3ApiRawFunction(wasmtic_tstamp)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(uint32_t);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    m3ApiReturn(core->api.tstamp(tic));
}

m3ApiRawFunction(wasmtic_trace)
{
    (void)_ctx;
    m3ApiGetArgMem(const char*, text);
    m3ApiGetArg(int8_t, color);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    if(color == -1)
    {
        color = 15;
    }

    core->api.trace(tic, text, color);

    m3ApiSuccess();
}

m3ApiRawFunction(wasmtic_vbank)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);
    m3ApiGetArg(int8_t, bank);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    uint8_t previous_bank = (uint8_t)(core->api.vbank(tic, bank));
    m3ApiReturn(previous_bank);
}

// input

m3ApiRawFunction(wasmtic_mouse)
{
    (void)_ctx;
    struct Mouse
    {
        int16_t x;
        int16_t y;
        int8_t scrollx;
        int8_t scrolly;
        bool left;
        bool middle;
        bool right;
    };

    m3ApiGetArgMem(struct Mouse*, mouse_ptr_addy);

    tic_core* core = getWasmCore(runtime);
    tic_mem* tic = (tic_mem*)core;

    struct Mouse* mouse_data = mouse_ptr_addy;
    const tic80_mouse* mouse = &tic->ram->input.mouse;

    tic_point pos = core->api.mouse(tic);

    mouse_data->x = (int16_t)(pos.x);
    mouse_data->y = (int16_t)(pos.y);
    mouse_data->left = (bool)(mouse->left);
    mouse_data->middle = (bool)(mouse->middle);
    mouse_data->right = (bool)(mouse->right);
    mouse_data->scrollx = (int8_t)(mouse->scrollx);
    mouse_data->scrolly = (int8_t)(mouse->scrolly);

    m3ApiSuccess();
}

// The vVPU (core/vpu.h) for C and Rust. A batch is named by its offset in
// the vVPU RAM, outside the module's memory; vec_copy moves its floats to and
// from the module. A name that is no batch, or shapes that don't go
// together, trap, as an index out of an array would.

#define VEC_ARG(name, var)                  \
    tic_vpu_batch var;                      \
    if(!core->vpu.api.at(core, name, &var)) \
        m3ApiTrap("no such vVPU batch");

#define VEC_CHECK(ok) \
    if(!(ok))         \
        m3ApiTrap("vVPU batches that don't go together");

// whether b broadcasts into count vectors of dim
static bool vecFits(s32 count, s32 dim, const tic_vpu_batch* b)
{
    return tic_vpu_fits(&(tic_vpu_batch){.count = count, .dim = dim}, b);
}

// a's and b's widest dim, when the two go together, else 0
static s32 vecDim2(const tic_vpu_batch* a, const tic_vpu_batch* b)
{
    return a->dim == b->dim || b->dim == 1 ? a->dim : a->dim == 1 ? b->dim
                                                                  : 0;
}

m3ApiRawFunction(wasmtic_vec_new)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);
    m3ApiGetArg(int32_t, count);
    m3ApiGetArg(int32_t, dim);

    tic_core* core = getWasmCore(runtime);
    tic_vpu_batch batch;

    m3ApiReturn(core->vpu.api.alloc(core, count, dim, &batch) ? batch.offset : 0);
}

m3ApiRawFunction(wasmtic_vec_free)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, name);

    tic_core* core = getWasmCore(runtime);
    tic_vpu_batch batch;

    if(core->vpu.api.at(core, name, &batch))
        core->vpu.api.free(core, &batch);

    m3ApiSuccess();
}

// vec_shape(name, 0) is its count, vec_shape(name, 1) its dim; 0 for none
m3ApiRawFunction(wasmtic_vec_shape)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(int32_t);
    m3ApiGetArg(int32_t, name);
    m3ApiGetArg(int32_t, which);

    tic_core* core = getWasmCore(runtime);
    tic_vpu_batch batch;

    m3ApiReturn(core->vpu.api.at(core, name, &batch) ? (which ? batch.dim : batch.count) : 0);
}

m3ApiRawFunction(wasmtic_vec_get)
{
    (void)_ctx;
    (void)_mem;
    m3ApiReturnType(float);
    m3ApiGetArg(int32_t, name);
    m3ApiGetArg(int32_t, i);
    m3ApiGetArg(int32_t, j);

    tic_core* core = getWasmCore(runtime);
    VEC_ARG(name, batch);
    VEC_CHECK(i >= 0 && i < batch.count && j >= 0 && j < batch.dim);

    m3ApiReturn(core->vpu.api.data(core, &batch)[i * batch.dim + j]);
}

m3ApiRawFunction(wasmtic_vec_set)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, name);
    m3ApiGetArg(int32_t, i);
    m3ApiGetArg(int32_t, j);
    m3ApiGetArg(float, value);

    tic_core* core = getWasmCore(runtime);
    VEC_ARG(name, batch);
    VEC_CHECK(i >= 0 && i < batch.count && j >= 0 && j < batch.dim);

    core->vpu.api.data(core, &batch)[i * batch.dim + j] = value;
    m3ApiSuccess();
}

// vec_copy(name, floats, toBatch): all of a batch's floats, from or to it
m3ApiRawFunction(wasmtic_vec_copy)
{
    (void)_ctx;
    m3ApiGetArg(int32_t, name);
    m3ApiGetArgMem(float*, floats);
    m3ApiGetArg(int32_t, toBatch);

    tic_core* core = getWasmCore(runtime);
    VEC_ARG(name, batch);

    const size_t size = sizeof(float) * (size_t)batch.count * (size_t)batch.dim;
    m3ApiCheckMem(floats, size);

    float* data = core->vpu.api.data(core, &batch);

    if(toBatch)
        memcpy(data, floats, size);
    else
        memcpy(floats, data, size);

    m3ApiSuccess();
}

// vec_op(op, dst, a, b): dst = a op b, by components, a and b broadcast
m3ApiRawFunction(wasmtic_vec_op)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, op);
    m3ApiGetArg(int32_t, dstName);
    m3ApiGetArg(int32_t, aName);
    m3ApiGetArg(int32_t, bName);

    tic_core* core = getWasmCore(runtime);
    VEC_ARG(dstName, dst);
    VEC_ARG(aName, a);
    VEC_ARG(bName, b);
    VEC_CHECK(op >= TIC_VPU_ADD && op <= TIC_VPU_MAX && tic_vpu_fits(&dst, &a) && tic_vpu_fits(&dst, &b));

    core->vpu.api.op2(core, (tic_vpu_op)op, &dst, &a, &b);
    m3ApiSuccess();
}

// vec_opk(op, dst, a, k): dst = a op k
m3ApiRawFunction(wasmtic_vec_opk)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, op);
    m3ApiGetArg(int32_t, dstName);
    m3ApiGetArg(int32_t, aName);
    m3ApiGetArg(float, k);

    tic_core* core = getWasmCore(runtime);
    VEC_ARG(dstName, dst);
    VEC_ARG(aName, a);
    VEC_CHECK(op >= TIC_VPU_ADD && op <= TIC_VPU_MAX && tic_vpu_fits(&dst, &a));

    core->vpu.api.opk(core, (tic_vpu_op)op, &dst, &a, k);
    m3ApiSuccess();
}

// what vec_madd and vec_do do, as tic80.h numbers them
enum
{
    VEC_MADD,
    VEC_LERP,
    VEC_WRAP,
    VEC_CLAMP,
    VEC_FLOOR,
    VEC_NORMALIZE,
    VEC_LENGTH,
    VEC_DOT,
    VEC_DISTANCE,
    VEC_CROSS,
    VEC_MATMUL,
};

// vec_madd(what, dst, src, k): dst += src * k, or dst moves t = k to src
m3ApiRawFunction(wasmtic_vec_madd)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, what);
    m3ApiGetArg(int32_t, dstName);
    m3ApiGetArg(int32_t, srcName);
    m3ApiGetArg(float, k);

    tic_core* core = getWasmCore(runtime);
    VEC_ARG(dstName, dst);
    VEC_ARG(srcName, src);
    VEC_CHECK((what == VEC_MADD || what == VEC_LERP) && tic_vpu_fits(&dst, &src));

    if(what == VEC_LERP)
        core->vpu.api.lerp(core, &dst, &src, k);
    else
        core->vpu.api.madd(core, &dst, &src, k);

    m3ApiSuccess();
}

// vec_do(what, dst, a, b): the rest; b is 0 for those that take one batch
m3ApiRawFunction(wasmtic_vec_do)
{
    (void)_ctx;
    (void)_mem;
    m3ApiGetArg(int32_t, what);
    m3ApiGetArg(int32_t, dstName);
    m3ApiGetArg(int32_t, aName);
    m3ApiGetArg(int32_t, bName);

    tic_core* core = getWasmCore(runtime);
    VEC_ARG(dstName, dst);
    VEC_ARG(aName, a);

    tic_vpu_batch b = a;

    if(what == VEC_CLAMP || what == VEC_DOT || what == VEC_DISTANCE || what == VEC_CROSS || what == VEC_MATMUL)
        VEC_CHECK(core->vpu.api.at(core, bName, &b));

    const s32 dim = vecDim2(&a, &b);
    const bool pair = vecFits(dst.count, a.dim, &a) && vecFits(dst.count, b.dim, &b);

    switch(what)
    {
        case VEC_WRAP:
            VEC_CHECK(tic_vpu_fits(&dst, &a));
            core->vpu.api.wrap(core, &dst, &a);
            break;
        case VEC_CLAMP:
            VEC_CHECK(tic_vpu_fits(&dst, &a) && tic_vpu_fits(&dst, &b));
            core->vpu.api.clamp(core, &dst, &a, &b);
            break;
        case VEC_FLOOR:
            VEC_CHECK(tic_vpu_fits(&dst, &a));
            core->vpu.api.floor(core, &dst, &a);
            break;
        case VEC_NORMALIZE:
            VEC_CHECK(tic_vpu_fits(&dst, &a));
            core->vpu.api.normalize(core, &dst, &a);
            break;
        case VEC_LENGTH:
            VEC_CHECK(dst.dim == 1 && pair);
            core->vpu.api.length(core, &dst, &a);
            break;
        case VEC_DOT:
        case VEC_DISTANCE:
            VEC_CHECK(dst.dim == 1 && dim && pair);
            (what == VEC_DOT ? core->vpu.api.dot : core->vpu.api.distance)(core, &dst, &a, &b);
            break;
        case VEC_CROSS:
            VEC_CHECK((dst.dim == 3 ? dim == 3 : dst.dim == 1 && dim == 2) && pair);
            core->vpu.api.cross(core, &dst, &a, &b);
            break;
        case VEC_MATMUL:
            VEC_CHECK(b.count == a.dim && dst.dim == b.dim && pair && dst.offset != a.offset && dst.offset != b.offset);
            core->vpu.api.matmul(core, &dst, &a, &b);
            break;
        default:
            m3ApiTrap("no such vVPU operation");
    }

    m3ApiSuccess();
}

#undef VEC_ARG
#undef VEC_CHECK

M3Result linkTicAPI(IM3Module module)
{
    M3Result result = m3Err_none;
    // the vVPU
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "vec_new", "i(ii)", &wasmtic_vec_new)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "vec_free", "v(i)", &wasmtic_vec_free)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "vec_shape", "i(ii)", &wasmtic_vec_shape)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "vec_get", "f(iii)", &wasmtic_vec_get)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "vec_set", "v(iiif)", &wasmtic_vec_set)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "vec_copy", "v(i*i)", &wasmtic_vec_copy)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "vec_op", "v(iiii)", &wasmtic_vec_op)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "vec_opk", "v(iiif)", &wasmtic_vec_opk)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "vec_madd", "v(iiif)", &wasmtic_vec_madd)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "vec_do", "v(iiii)", &wasmtic_vec_do)));

    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "btn", "i(i)", &wasmtic_btn)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "btnp", "i(iii)", &wasmtic_btnp)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "btnr", "i(i)", &wasmtic_btnr)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "clip", "v(iiii)", &wasmtic_clip)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "cls", "v(i)", &wasmtic_cls)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "circ", "v(iiii)", &wasmtic_circ)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "circb", "v(iiii)", &wasmtic_circb)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "elli", "v(iiiii)", &wasmtic_elli)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "ellib", "v(iiiii)", &wasmtic_ellib)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "exit", "v()", &wasmtic_exit)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "fget", "i(ii)", &wasmtic_fget)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "fset", "v(iii)", &wasmtic_fset)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "font", "i(*iiiiiiiii)", &wasmtic_font)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "key", "i(i)", &wasmtic_key)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "keyp", "i(iii)", &wasmtic_keyp)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "keyr", "i(i)", &wasmtic_keyr)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "line", "v(ffffi)", &wasmtic_line)));
    // TODO: needs a lot of help for all the optional arguments
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "map", "v(iiiiiiiiii)", &wasmtic_map)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "memcpy", "v(iii)", &wasmtic_memcpy)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "memset", "v(iii)", &wasmtic_memset)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "mget", "i(ii)", &wasmtic_mget)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "mset", "v(iii)", &wasmtic_mset)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "mouse", "v(*)", &wasmtic_mouse)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "music", "v(iiiiiii)", &wasmtic_music)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "paint", "v(iiii)", &wasmtic_paint)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "pix", "i(iii)", &wasmtic_pix)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "peek", "i(ii)", &wasmtic_peek)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "peek4", "i(i)", &wasmtic_peek4)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "peek2", "i(i)", &wasmtic_peek2)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "peek1", "i(i)", &wasmtic_peek1)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "pmem", "i(iI)", &wasmtic_pmem)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "poke", "v(iii)", &wasmtic_poke)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "poke4", "v(ii)", &wasmtic_poke4)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "poke2", "v(ii)", &wasmtic_poke2)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "poke1", "v(ii)", &wasmtic_poke1)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "print", "i(*iiiiii)", &wasmtic_print)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "rect", "v(iiiii)", &wasmtic_rect)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "rectb", "v(iiiii)", &wasmtic_rectb)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "rrect", "v(iiiiiif)", &wasmtic_rrect)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "rrectb", "v(iiiiiif)", &wasmtic_rrectb)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "sfx", "v(iiiiiiii)", &wasmtic_sfx)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "spr", "v(iiiiiiiiii)", &wasmtic_spr)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "sync", "v(iii)", &wasmtic_sync)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "time", "f()", &wasmtic_time)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "tstamp", "i()", &wasmtic_tstamp)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "trace", "v(*i)", &wasmtic_trace)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "tri", "v(ffffffi)", &wasmtic_tri)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "trib", "v(ffffffi)", &wasmtic_trib)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "ttri", "v(ffffffffffffiiifffi)", &wasmtic_ttri)));
    _(SuppressLookupFailure(m3_LinkRawFunction(module, "env", "vbank", "i(i)", &wasmtic_vbank)));

_catch:
    return result;
}

void deinitWasmRuntime(IM3Runtime runtime)
{
    dbg("Denitializing wasm runtime\n");
    if(runtime == NULL)
    {
        printf("WARNING deinitWasm of null");
        return;
    }
    IM3Environment env = runtime->environment;
    printf("deiniting env %p\n", env);

    m3_FreeRuntime(runtime);
    m3_FreeEnvironment(env);
}

static void closeWasm(tic_mem* tic)
{
    tic_core* core = (tic_core*)tic;

    if(core->currentVM)
    {
        // this is necessary because when TIC-80 calls tic_reset_api, we
        // may not even have a VM.  Because the [non WASM] VM isn't
        // initialized yet when loading a new cartridge the "init" steps
        // are being applied to the WASM RAM, not the base RAM, so as we're
        // on our way out we need to copy the our lower 96kb back into base
        // RAM to close this loophole

        // TODO: This could also be fixed by correcting the sequencing such
        // that prior VMs were released before starting the init process
        // for an entirely different VM.  This sequencing matters a lot
        // less if one assumes (like before) that all the VMs share a
        // common memory area.
        u8* low_ram = (u8*)core->memory.base_ram;
        u8* wasm_ram = m3_GetMemory(core->currentVM, NULL, 0);
        memcpy(low_ram, wasm_ram, TIC_RAM_SIZE);
        deinitWasmRuntime(core->currentVM);
        core->currentVM = NULL;
        core->memory.ram = NULL;
    }
}

// TODO: restore functionality
// static u64 ForceExitCounter = 0;

// s32 wasm_timeout_check(void* udata)
// {
//     tic_core* core = (tic_core*)udata;
//     tic_tick_data* tick = core->data;

//     return ForceExitCounter++ > 1000 ? tick->forceExit && tick->forceExit(tick->data) : false;
// }

static bool initWasm(tic_mem* tic, const char* code)
{
    (void)code;
    // closeWasm(tic);
    tic_core* core = (tic_core*)tic;
    dbg("Initializing WASM3 runtime %p\n", core);

    IM3Environment env = m3_NewEnvironment();
    if(!env)
    {
        core->data->error(core->data->data, "Unable to init WASM env");
        return false;
    }
    IM3Runtime runtime = m3_NewRuntime(env, WASM_STACK_SIZE, core);
    if(!runtime)
    {
        core->data->error(core->data->data, "Unable to init WASM runtime");
        return false;
    }

    runtime->memory.maxPages = TIC_WASM_PAGE_COUNT;
    ResizeMemory(runtime, TIC_WASM_PAGE_COUNT);

    u8* low_ram = (u8*)core->memory.ram;
    u8* wasm_ram = m3_GetMemory(runtime, NULL, 0);
    memcpy(wasm_ram, low_ram, TIC_RAM_SIZE);
    core->memory.ram = (tic_ram*)wasm_ram;

    core->currentVM = runtime;

    // TODO: if compiling from WAT is an option where should this
    // code go?

    // long unsigned int srcSize = strlen(code);
    // long unsigned int fsize;
    // char* error;
    // void* wasmcode = wat2wasm(code ,srcSize, &fsize, &error);
    // if (!wasmcode){
    //     core->data->error(core->data->data, error);
    // free(error);
    //  return false;
    // }

    void* wasmcode = tic->cart.binary.data;
    // TODO: will this blow up or have bad effects if we are zero-padded?
    // if so we'll need to find a way to pass in size here
    // int fsize = TIC_BINARY_SIZE;
    int fsize = tic->cart.binary.size;

    IM3Module module;
    M3Result result = m3_ParseModule(runtime->environment, &module, wasmcode, fsize);

    if(result)
    {
        core->data->error(core->data->data, result);
        return false;
    }

    result = m3_LoadModule(runtime, module);
    if(result)
    {
        core->data->error(core->data->data, result);
        return false;
    }

    // A module that uses no memory imports none, and loading it gave the
    // runtime's memory up: the RAM is the module's memory, so it comes back.
    if(m3_GetMemory(runtime, NULL, 0) != wasm_ram)
    {
        runtime->memory.maxPages = TIC_WASM_PAGE_COUNT;
        ResizeMemory(runtime, TIC_WASM_PAGE_COUNT);
        wasm_ram = m3_GetMemory(runtime, NULL, 0);

        if(!wasm_ram)
        {
            core->memory.ram = (tic_ram*)low_ram;
            core->data->error(core->data->data, "Unable to give WASM its memory");
            return false;
        }

        memcpy(wasm_ram, low_ram, TIC_RAM_SIZE);
        core->memory.ram = (tic_ram*)wasm_ram;
    }

    result = linkTicAPI(runtime->modules);
    if(result)
    {
        core->data->error(core->data->data, result);
        return false;
    }

    m3_FindFunction(&BDR_function, runtime, BDR_FN);
    m3_FindFunction(&SCN_function, runtime, SCN_FN);
    m3_FindFunction(&BOOT_function, runtime, BOOT_FN);
    m3_FindFunction(&MENU_function, runtime, MENU_FN);
    result = m3_FindFunction(&TIC_function, runtime, TIC_FN);

    // a file another one requires is a library, with no TIC of its own
    if(result && !core->files.library(tic))
    {
        core->data->error(core->data->data, "Error: WASM must export a TIC function.");
        return false;
    }

    return true;
}

// The bridge to the cart's other files (core/vms.c): an exported function
// takes numbers and gives back one number or nothing.
static bool callWasm(tic_mem* tic, const char* name, const tic_value* args, s32 argc, tic_value* ret)
{
    tic_core* core = (tic_core*)tic;
    IM3Function func = NULL;

    if(m3_FindFunction(&func, core->currentVM, name))
        return false;

    if((s32)m3_GetArgCount(func) != argc)
    {
        *ret = (tic_value){.type = tic_value_string, .string = core->files.keep(tic, "wrong number of arguments for a WASM function")};
        return false;
    }

    union
    {
        i32 i32;
        i64 i64;
        f32 f32;
        f64 f64;
    } values[TIC_CALL_ARGS], result = {0};

    const void* argv[TIC_CALL_ARGS];

    for(s32 i = 0; i < argc; i++)
    {
        const double number = args[i].type == tic_value_string ? 0 : args[i].number;

        switch(m3_GetArgType(func, i))
        {
            case c_m3Type_i32: values[i].i32 = (i32)number; break;
            case c_m3Type_i64: values[i].i64 = (i64)number; break;
            case c_m3Type_f32: values[i].f32 = (f32)number; break;
            default: values[i].f64 = number;
        }

        argv[i] = &values[i];
    }

    M3Result error = m3_Call(func, argc, argv);

    if(error)
    {
        *ret = (tic_value){.type = tic_value_string, .string = core->files.keep(tic, error)};
        return false;
    }

    if(m3_GetRetCount(func))
    {
        const void* retv[] = {&result};
        m3_GetResults(func, 1, retv);

        ret->type = tic_value_number;

        switch(m3_GetRetType(func, 0))
        {
            case c_m3Type_i32: ret->number = result.i32; break;
            case c_m3Type_i64: ret->number = (double)result.i64; break;
            case c_m3Type_f32: ret->number = result.f32; break;
            default: ret->number = result.f64;
        }
    }

    return true;
}

static void callWasmTick(tic_mem* tic)
{
    // ForceExitCounter = 0;

    tic_core* core = (tic_core*)tic;

    IM3Runtime runtime = core->currentVM;

    if(!runtime)
    {
        return;
    }

    M3Result res = m3_CallV(TIC_function);
    if(res)
    {
        core->data->error(core->data->data, res);
    }
}

static void callWasmBoot(tic_mem* tic)
{
    tic_core* core = (tic_core*)tic;

#if defined(BUILD_RENDER_CACHE)
    core->state.has_scn = (SCN_function != NULL);
    core->state.has_bdr = (BDR_function != NULL);
#endif

    IM3Runtime runtime = core->currentVM;

    if(!runtime)
    {
        return;
    }
    if(BOOT_function == NULL)
    {
        return;
    }

    M3Result res = m3_CallV(BOOT_function);
    if(res)
    {
        core->data->error(core->data->data, res);
    }
}

static void callWasmIntFunc(tic_mem* tic, IM3Function func, s32 value, void* data)
{
    (void)data;
    tic_core* core = (tic_core*)tic;

    IM3Runtime runtime = core->currentVM;

    if(!runtime)
    {
        return;
    }
    if(func == NULL)
    {
        return;
    }

    M3Result res = m3_CallV(func, value);
    if(res)
    {
        core->data->error(core->data->data, res);
    }
}

static void callWasmScanline(tic_mem* tic, s32 row, void* data)
{
    callWasmIntFunc(tic, SCN_function, row, data);
}

static void callWasmBorder(tic_mem* tic, s32 row, void* data)
{
    callWasmIntFunc(tic, BDR_function, row, data);
}

static void callWasmMenu(tic_mem* tic, s32 index, void* data)
{
    callWasmIntFunc(tic, MENU_function, index, data);
}

static inline bool isalnum_(char c)
{
    return isalnum((u8)c) || c == '_';
}

static const tic_outline_item* getWasmOutline(const char* code, s32* size)
{
    enum
    {
        Size = sizeof(tic_outline_item)
    };

    *size = 0;

    static tic_outline_item* items = NULL;

    if(items)
    {
        free(items);
        items = NULL;
    }

    const char* ptr = code;

    while(true)
    {
        static const char FuncString[] = "function ";

        ptr = strstr(ptr, FuncString);

        if(ptr)
        {
            ptr += sizeof FuncString - 1;

            const char* start = ptr;
            const char* end = start;

            while(*ptr)
            {
                char c = *ptr;

                if(isalnum_(c))
                    ;
                else if(c == '(')
                {
                    end = ptr;
                    break;
                }
                else
                    break;

                ptr++;
            }

            if(end > start)
            {
                items = realloc(items, (*size + 1) * Size);

                items[*size].pos = start;
                items[*size].size = (s32)(end - start);

                (*size)++;
            }
        }
        else
            break;
    }

    return items;
}

void evalWasm(tic_mem* tic, const char* code)
{
    (void)code;
    (void)tic;
    printf("TODO: Wasm eval not yet implemented\n.");
}

static const u8 DemoRom[] =
    {
#include "../build/assets/wasmdemo.tic.dat"
};

static const u8 MarkRom[] =
    {
#include "../build/assets/wasmmark.tic.dat"
};

TIC_EXPORT const tic_script EXPORT_SCRIPT(Wasm) =
    {
        .id = 17,
        .name = "wasm",
        .fileExtension = ".wasmp",
        .projectComment = "--",
        {
            .init = initWasm,
            .close = closeWasm,
            .tick = callWasmTick,
            .boot = callWasmBoot,

            .callback =
                {
                    .scanline = callWasmScanline,
                    .border = callWasmBorder,
                    .menu = callWasmMenu,
                },
        },

        .call = callWasm,
        .getOutline = getWasmOutline,
        .eval = evalWasm,

        .blockCommentStart = "(;",
        .blockCommentEnd = ";)",
        .blockCommentStart2 = NULL,
        .blockCommentEnd2 = NULL,
        .blockStringStart = "**",
        .blockStringEnd = "**",
        .singleComment = "--",

        .keywords = NULL,
        .keywordsCount = 0,
        .useBinarySection = true,

        .demo = {DemoRom, sizeof DemoRom, NULL},
        .mark = {MarkRom, sizeof MarkRom, "wasmmark.tic"},
};

#if defined(TIC_BUILD_WITH_C)

// C: the cart keeps its source, the clang of the PC compiles it to WASM
// (studio/ccompile.c), and the module in the binary chunk runs here, as a
// WASM cart does.

static const char* const CKeywords[] =
    {
        "auto",
        "break",
        "case",
        "char",
        "const",
        "continue",
        "default",
        "do",
        "double",
        "else",
        "enum",
        "extern",
        "float",
        "for",
        "goto",
        "if",
        "inline",
        "int",
        "long",
        "register",
        "restrict",
        "return",
        "short",
        "signed",
        "sizeof",
        "static",
        "struct",
        "switch",
        "typedef",
        "union",
        "unsigned",
        "void",
        "volatile",
        "while",
        "bool",
        "true",
        "false",
        "NULL",
        "_Bool",
        "_Static_assert",
        "_Alignas",
        "_Alignof",
        "#include",
        "#define",
        "#if",
        "#ifdef",
        "#ifndef",
        "#else",
        "#elif",
        "#endif",
        "#undef",
        "#pragma",
        "uint8_t",
        "uint16_t",
        "uint32_t",
        "int8_t",
        "int16_t",
        "int32_t",
        "size_t",
};

// The functions of C source: a line from the first column whose name comes
// right before a "(", and which is no declaration (";") or directive.
static const tic_outline_item* getCOutline(const char* code, s32* size)
{
    static tic_outline_item* items = NULL;

    free(items);
    items = NULL;
    *size = 0;

    for(const char* line = code; *line;)
    {
        const char* end = strchr(line, '\n');
        const char* next = end ? end + 1 : line + strlen(line);

        if(!end)
            end = next;

        const char* paren = memchr(line, '(', end - line);

        if((isalpha((u8)*line) || *line == '_') && paren && !memchr(line, ';', end - line) && !memchr(line, '=', paren - line))
        {
            const char* nameEnd = paren;

            while(nameEnd > line && nameEnd[-1] == ' ')
                nameEnd--;

            const char* nameStart = nameEnd;

            while(nameStart > line && isalnum_(nameStart[-1]))
                nameStart--;

            if(nameEnd > nameStart && nameStart > line)
            {
                tic_outline_item* grown = realloc(items, (*size + 1) * sizeof(tic_outline_item));

                if(!grown)
                    break;

                items = grown;
                items[*size].pos = nameStart;
                items[*size].size = (s32)(nameEnd - nameStart);
                (*size)++;
            }
        }

        line = next;
    }

    return items;
}

// The line of the first error of the compiler's messages: "cart:12:5: error".
static s32 getCErrorLine(tic_mem* memory, const char* text)
{
    (void)memory;

    for(const char* at = strstr(text, "cart:"); at; at = strstr(at + 1, "cart:"))
    {
        char* end = NULL;
        const long line = strtol(at + 5, &end, 10);

        if(end != at + 5 && *end == ':' && line > 0)
            return (s32)line;
    }

    return 0;
}

// The demo: templates/c's, with its sprites, compiled by studio/ccompile.c's
// options from src/studio/c/cdemo.c; the cart is wasmdemo.tic's with that
// code and module, written by bin2txt -z.
static const u8 CDemoRom[] =
    {
#include "../build/assets/cdemo.tic.dat"
};

TIC_EXPORT const tic_script EXPORT_SCRIPT(C) =
    {
        .id = 25,
        .name = "c",
        .fileExtension = ".c",
        .projectComment = "//",
        {
            .init = initWasm,
            .close = closeWasm,
            .tick = callWasmTick,
            .boot = callWasmBoot,

            .callback =
                {
                    .scanline = callWasmScanline,
                    .border = callWasmBorder,
                    .menu = callWasmMenu,
                },
        },

        .call = callWasm,
        .getOutline = getCOutline,
        .errorLine = getCErrorLine,
        .eval = evalWasm,

        .blockCommentStart = "/*",
        .blockCommentEnd = "*/",
        .blockCommentStart2 = NULL,
        .blockCommentEnd2 = NULL,
        .blockStringStart = NULL,
        .blockStringEnd = NULL,
        .stdStringStartEnd = "\"'",
        .singleComment = "//",

        .keywords = CKeywords,
        .keywordsCount = COUNT_OF(CKeywords),
        .useBinarySection = true,

        .demo = {CDemoRom, sizeof CDemoRom, NULL},
};

#endif

#if !defined(TIC_RUNTIME_STATIC)

#include "../../build/runtime_versions.h"
TIC_EXPORT const char* SCRIPT_RUNTIME_VERSION = TIC_RUNTIME_VERSION_WASM;

#endif