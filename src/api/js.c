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

#include "tools.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <quickjs.h>

extern bool parse_note(const char* noteStr, s32* note, s32* octave);

static inline tic_core* getCore(JSContext* ctx)
{
    return JS_GetContextOpaque(ctx);
}

static s32 getInteger(JSContext* ctx, JSValueConst val)
{
    s32 res;
    JS_ToInt32(ctx, &res, val);
    return res;
}

static s32 getInteger2(JSContext* ctx, JSValueConst val, s32 defValue)
{
    s32 res;
    if(JS_IsUndefined(val))
    {
        res = defValue;
    }
    else
    {
        JS_ToInt32(ctx, &res, val);
    }

    return res;
}

static float getNumber(JSContext* ctx, JSValueConst val)
{
    double res;
    JS_ToFloat64(ctx, &res, val);

    return (float)res;
}

static bool isArray(JSContext* ctx, JSValueConst val)
{
    // QuickJS-ng's JS_IsArray checks the object itself; keep accepting arrays
    // wrapped in proxies, as the original context-taking API did.
    if(!JS_IsProxy(val)) return JS_IsArray(val);

    JSValue target = JS_GetProxyTarget(ctx, val);
    while(JS_IsProxy(target))
    {
        JSValue next = JS_GetProxyTarget(ctx, target);
        JS_FreeValue(ctx, target);
        target = next;
    }

    bool result = JS_IsArray(target);
    JS_FreeValue(ctx, target);
    return result;
}

// The text of an exception, with its stack when it has one; NULL without
// memory. Free it with free().
static char* js_error_text(JSContext* ctx, JSValueConst exception_val)
{
    JSValue stack_val = JS_IsError(exception_val) ? JS_GetPropertyStr(ctx, exception_val, "stack") : JS_UNDEFINED;
    const char* message = JS_ToCString(ctx, exception_val);
    const char* stack = JS_IsUndefined(stack_val) ? NULL : JS_ToCString(ctx, stack_val);
    const char* first = message ? message : "[exception]";

    size_t size = strlen(first) + (stack ? strlen(stack) : 0) + sizeof "\n";
    char* text = malloc(size);

    if(text && stack)
        snprintf(text, size, "%s\n%s", first, stack);
    else if(text)
        snprintf(text, size, "%s", first);

    JS_FreeCString(ctx, stack);
    JS_FreeCString(ctx, message);
    JS_FreeValue(ctx, stack_val);

    return text;
}

static void js_report_error(JSContext* ctx, JSValueConst exception_val)
{
    tic_core* core = getCore(ctx);
    char* text = js_error_text(ctx, exception_val);

    core->data->error(core->data->data, text ? text : "[exception]\n");
    free(text);
}

static void js_std_dump_error(JSContext* ctx)
{
    JSValue exception_val = JS_GetException(ctx);

    js_report_error(ctx, exception_val);
    JS_FreeValue(ctx, exception_val);
}

// A QuickJS stack line is "    at TIC (index.js:8:9)"; the cart's global eval
// file is "index.js", while an eval snippet runs as "<eval>".
static s32 jsErrorLine(tic_mem* memory, const char* text)
{
    (void)memory;

    for(const char* line = text; *line;)
    {
        const char* end = strchr(line, '\n');
        if(!end)
            end = line + strlen(line);

        const char* ptr = line;
        while(ptr < end && isspace((u8)*ptr))
            ptr++;

        if(end - ptr > 3 && memcmp(ptr, "at ", 3) == 0)
        {
            static const char File[] = "index.js:";
            const char* file = strstr(ptr, File);

            if(file && file < end)
            {
                const char* num = file + sizeof File - 1;
                s32 value = 0;

                while(num < end && isdigit((u8)*num))
                    value = value * 10 + (*num++ - '0');

                if(num > file + sizeof File - 1 && (num >= end || *num == ':' || *num == ')'))
                    return value;
            }
        }

        line = *end ? end + 1 : end;
    }

    return 0;
}

static void closeJavascript(tic_mem* tic)
{
    tic_core* core = (tic_core*)tic;
    JSContext* ctx = core->currentVM;

    if(ctx)
    {
        JSRuntime* rt = JS_GetRuntime(ctx);
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
        core->currentVM = NULL;
    }
}

static JSValue throwError(JSContext* ctx, const char* message);

static bool jsVecBatch(JSValueConst value, tic_vpu_batch* batch);

typedef JSValue (*JsApiFunc)(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv);

enum
{
    JS_POINT_ARGS = 32,
};

// The draw and map functions take a Vec where they take x and y, and a
// batch of them to do it at each. at gives where each point's x is, once
// the points before it are numbers; a batch goes only where a function takes
// one point. True when it called fn itself, with *result what to return.
static bool jsVecArgs(JSContext* ctx, JsApiFunc fn, JSValueConst this_val, s32 argc, JSValueConst* argv, const char* at, JSValue* result)
{
    bool any = false;

    for(s32 k = 0; k < argc && !any; k++)
        any = JS_IsObject(argv[k]);

    if(!any || argc > JS_POINT_ARGS - 4)
        return false;

    // QuickJS gives a function at least as many arguments as it declares
    JSValueConst args[JS_POINT_ARGS];
    s32 count = argc;
    bool expanded = false;

    for(s32 k = 0; k < JS_POINT_ARGS; k++)
        args[k] = k < argc ? argv[k] : JS_UNDEFINED;

    for(const char* p = at; *p; p++)
    {
        const s32 index = *p - '1';
        tic_vpu_batch batch;

        if(index >= count || !jsVecBatch(args[index], &batch))
            continue;

        tic_core* core = getCore(ctx);
        const float* data = core->vpu.api.data(core, &batch);

        if(batch.dim < 2)
        {
            *result = JS_ThrowRangeError(ctx, "a point takes a Vec of 2 or more");
            return true;
        }

        if(batch.count == 1)
        {
            memmove(args + index + 2, args + index + 1, sizeof(JSValueConst) * (size_t)(JS_POINT_ARGS - index - 2));
            args[index] = JS_NewFloat64(ctx, data[0]);
            args[index + 1] = JS_NewFloat64(ctx, data[1]);
            count++;
            expanded = true;
            continue;
        }

        if(at[1])
        {
            *result = JS_ThrowRangeError(ctx, "a point takes a Vec, not a batch of %d", batch.count);
            return true;
        }

        JSValueConst each[JS_POINT_ARGS];
        memcpy(each, args, sizeof each);
        memmove(each + index + 2, each + index + 1, sizeof(JSValueConst) * (size_t)(JS_POINT_ARGS - index - 2));

        for(s32 i = 0; i < batch.count; i++)
        {
            each[index] = JS_NewFloat64(ctx, data[i * batch.dim]);
            each[index + 1] = JS_NewFloat64(ctx, data[i * batch.dim + 1]);

            JSValue value = fn(ctx, this_val, count + 1, each);

            if(JS_IsException(value))
            {
                *result = value;
                return true;
            }

            JS_FreeValue(ctx, value);
        }

        *result = JS_UNDEFINED;
        return true;
    }

    // other objects, such as a colorkey array, are the function's own
    if(!expanded)
        return false;

    *result = fn(ctx, this_val, count, args);
    return true;
}

static JSValue js_print(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_print, this_val, argc, argv, "2", &points))
        return points;

    (void)this_val;

    if(argc == 0)
        return JS_UNDEFINED;

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    const char* text = JS_ToCStringLen(ctx, NULL, argv[0]);
    s32 x = getInteger2(ctx, argv[1], 0);
    s32 y = getInteger2(ctx, argv[2], 0);
    s32 color = getInteger2(ctx, argv[3], TIC_DEFAULT_COLOR);
    bool fixed = JS_ToBool(ctx, argv[4]);
    s32 scale = getInteger2(ctx, argv[5], 1);
    bool alt = JS_ToBool(ctx, argv[6]);

    const char* source = text ? text : "nil";

    s32 size = core->api.print(tic, source, x, y, (u8)(color), fixed, scale, alt);

    JS_FreeCString(ctx, text);

    return JS_NewInt32(ctx, size);
}

static JSValue js_cls(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    s32 color = getInteger2(ctx, argv[0], tic_color_black);

    core->api.cls(tic, (u8)(color));

    return JS_UNDEFINED;
}

static JSValue js_pix(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_pix, this_val, argc, argv, "1", &points))
        return points;

    (void)this_val;

    if(argc < 2)
        return throwError(ctx, "invalid parameters, pix(x y [color])");

    s32 x = getInteger2(ctx, argv[0], 0);
    s32 y = getInteger2(ctx, argv[1], 0);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    if(JS_IsUndefined(argv[2]))
    {
        return JS_NewInt32(ctx, core->api.pix(tic, x, y, 0, true));
    }
    else
    {
        s32 color = getInteger(ctx, argv[2]);
        core->api.pix(tic, x, y, (u8)(color), false);
    }

    return JS_UNDEFINED;
}

static JSValue js_line(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_line, this_val, argc, argv, "13", &points))
        return points;

    (void)this_val;

    if(argc < 5)
        return throwError(ctx, "invalid parameters, line(x0 y0 x1 y1 color)");

    float x0 = getNumber(ctx, argv[0]);
    float y0 = getNumber(ctx, argv[1]);
    float x1 = getNumber(ctx, argv[2]);
    float y1 = getNumber(ctx, argv[3]);
    s32 color = getInteger2(ctx, argv[4], tic_color_black);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    core->api.line(tic, x0, y0, x1, y1, (u32)(color));

    return JS_UNDEFINED;
}

static JSValue js_rect(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_rect, this_val, argc, argv, "1", &points))
        return points;

    (void)this_val;

    if(argc < 5)
        return throwError(ctx, "invalid parameters, rect(x y w h color)");

    s32 x = getInteger2(ctx, argv[0], 0);
    s32 y = getInteger2(ctx, argv[1], 0);
    s32 w = getInteger2(ctx, argv[2], 0);
    s32 h = getInteger2(ctx, argv[3], 0);
    s32 color = getInteger2(ctx, argv[4], 0);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    core->api.rect(tic, x, y, w, h, (u32)(color));

    return JS_UNDEFINED;
}

static JSValue js_rectb(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_rectb, this_val, argc, argv, "1", &points))
        return points;

    (void)this_val;

    if(argc < 5)
        return throwError(ctx, "invalid parameters, rectb(x y w h color)");

    s32 x = getInteger2(ctx, argv[0], 0);
    s32 y = getInteger2(ctx, argv[1], 0);
    s32 w = getInteger2(ctx, argv[2], 0);
    s32 h = getInteger2(ctx, argv[3], 0);
    s32 color = getInteger2(ctx, argv[4], 0);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    core->api.rectb(tic, x, y, w, h, (u32)(color));

    return JS_UNDEFINED;
}

static JSValue js_rrect(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)this_val;
    s32 x = getInteger2(ctx, argv[0], 0);
    s32 y = getInteger2(ctx, argv[1], 0);
    s32 w = getInteger2(ctx, argv[2], 0);
    s32 h = getInteger2(ctx, argv[3], 0);
    s32 color = getInteger2(ctx, argv[4], 0);
    s32 radius = argc >= 6 ? getInteger2(ctx, argv[5], 0) : -1;
    float exponent = argc >= 7 ? getNumber(ctx, argv[6]) : 2;

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    core->api.rrect(tic, x, y, w, h, (u32)color, radius, exponent);

    return JS_UNDEFINED;
}

static JSValue js_rrectb(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)this_val;
    s32 x = getInteger2(ctx, argv[0], 0);
    s32 y = getInteger2(ctx, argv[1], 0);
    s32 w = getInteger2(ctx, argv[2], 0);
    s32 h = getInteger2(ctx, argv[3], 0);
    s32 color = getInteger2(ctx, argv[4], 0);
    s32 radius = argc >= 6 ? getInteger2(ctx, argv[5], 0) : -1;
    float exponent = argc >= 7 ? getNumber(ctx, argv[6]) : 2;

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    core->api.rrectb(tic, x, y, w, h, (u32)color, radius, exponent);

    return JS_UNDEFINED;
}

static JSValue js_spr(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_spr, this_val, argc, argv, "2", &points))
        return points;

    (void)this_val;
    static u8 colors[TIC_PALETTE_SIZE];
    s32 count = 0;

    s32 index = getInteger2(ctx, argv[0], 0);
    s32 x = getInteger2(ctx, argv[1], 0);
    s32 y = getInteger2(ctx, argv[2], 0);

    if(argc >= 4)
    {
        if(isArray(ctx, argv[3]))
        {
            for(s32 i = 0; i < TIC_PALETTE_SIZE; i++)
            {
                JSValue val = JS_GetPropertyUint32(ctx, argv[3], i);
                colors[i] = (u8)(getInteger2(ctx, val, -1));
                JS_FreeValue(ctx, val);
                count++;
            }
        }
        else
        {
            colors[0] = (u8)(getInteger2(ctx, argv[3], -1));
            count = 1;
        }
    }

    s32 scale = getInteger2(ctx, argv[4], 1);

    tic_flip flip = JS_IsBool(argv[5])
                        ? JS_ToBool(ctx, argv[5]) ? tic_horz_flip : tic_no_flip
                        : getInteger2(ctx, argv[5], tic_no_flip);

    tic_rotate rotate = getInteger2(ctx, argv[6], tic_no_rotate);
    s32 w = getInteger2(ctx, argv[7], 1);
    s32 h = getInteger2(ctx, argv[8], 1);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    core->api.spr(tic, index, x, y, w, h, colors, (u8)(count), scale, flip, rotate);

    return JS_UNDEFINED;
}

static JSValue js_btn(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    return JS_IsUndefined(argv[0])
               ? JS_NewUint32(ctx, core->api.btn(tic, -1))
               : JS_NewBool(ctx, core->api.btn(tic, getInteger(ctx, argv[0]) & 0x1f));
}

static JSValue js_btnp(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    if(JS_IsUndefined(argv[0]))
    {
        return JS_NewUint32(ctx, core->api.btnp(tic, -1, -1, -1));
    }

    s32 index = getInteger(ctx, argv[0]);
    u32 hold = getInteger2(ctx, argv[1], -1);
    u32 period = getInteger2(ctx, argv[2], -1);

    return JS_NewBool(ctx, core->api.btnp(tic, index & 0x1f, hold, period));
}

static JSValue js_btnr(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    return JS_IsUndefined(argv[0])
               ? JS_NewUint32(ctx, core->api.btnr(tic, -1))
               : JS_NewBool(ctx, core->api.btnr(tic, getInteger(ctx, argv[0]) & 0x1f));
}

static JSValue js_key(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = &core->memory;

    if(JS_IsUndefined(argv[0]))
        return JS_NewBool(ctx, core->api.key(tic, tic_key_unknown));

    tic_key key = (tic_key)(getInteger(ctx, argv[0]));

    if(key >= tic_keys_count)
        return JS_NewBool(ctx, false);

    return JS_NewBool(ctx, core->api.key(tic, key));
}

static JSValue js_keyr(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = &core->memory;

    if(JS_IsUndefined(argv[0]))
        return JS_NewBool(ctx, core->api.keyr(tic, tic_key_unknown));

    tic_key key = (tic_key)(getInteger(ctx, argv[0]));

    if(key >= tic_keys_count)
        return JS_NewBool(ctx, false);

    return JS_NewBool(ctx, core->api.keyr(tic, key));
}

static JSValue throwError(JSContext* ctx, const char* message)
{
    JSValue err = JS_NewError(ctx);
    JS_SetPropertyStr(ctx, err, "message", JS_NewString(ctx, message));
    return JS_Throw(ctx, err);
}

static JSValue js_keyp(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = &core->memory;

    if(JS_IsUndefined(argv[0]))
        return JS_NewBool(ctx, core->api.keyp(tic, tic_key_unknown, -1, -1));

    tic_key key = (tic_key)(getInteger(ctx, argv[0]));

    if(key >= tic_keys_count)
        return JS_NewBool(ctx, false);

    u32 hold = getInteger2(ctx, argv[1], -1);
    u32 period = getInteger2(ctx, argv[2], -1);

    return JS_NewBool(ctx, core->api.keyp(tic, key, hold, period));
}

static JSValue js_sfx(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    if(argc < 1)
        return throwError(ctx, "invalid sfx index");

    s32 index = getInteger2(ctx, argv[0], -1);

    s32 note = -1;
    s32 octave = -1;
    s32 speed = SFX_DEF_SPEED;

    if(index < SFX_COUNT)
    {
        if(index >= 0)
        {
            tic_sample* effect = tic->ram->sfx.samples.data + index;

            note = effect->note;
            octave = effect->octave;
            speed = effect->speed;

            if(!JS_IsUndefined(argv[1]))
            {
                if(JS_IsString(argv[1]))
                {
                    const char* noteStr = JS_ToCStringLen(ctx, NULL, argv[1]);

                    if(!parse_note(noteStr, &note, &octave))
                    {
                        JS_FreeCString(ctx, noteStr);
                        return throwError(ctx, "invalid note, should be like C#4");
                    }

                    JS_FreeCString(ctx, noteStr);
                }
                else
                {
                    s32 id = getInteger(ctx, argv[1]);
                    note = id % NOTES;
                    octave = id / NOTES;
                }
            }
        }
    }
    else
    {
        return throwError(ctx, "unknown sfx index");
    }

    s32 duration = getInteger2(ctx, argv[2], -1);
    s32 channel = getInteger2(ctx, argv[3], 0);
    s32 volumes[TIC80_SAMPLE_CHANNELS];

    if(isArray(ctx, argv[4]))
    {
        for(s32 i = 0; i < COUNT_OF(volumes); i++)
        {
            JSValue val = JS_GetPropertyUint32(ctx, argv[4], i);
            volumes[i] = getInteger(ctx, val);
            JS_FreeValue(ctx, val);
        }
    }
    else
        volumes[0] = volumes[1] = getInteger2(ctx, argv[4], MAX_VOLUME);

    speed = getInteger2(ctx, argv[5], speed);

    if(channel >= 0 && channel < TIC_SOUND_CHANNELS)
    {
        core->api.sfx(tic, index, note, octave, duration, channel, volumes[0] & 0xf, volumes[1] & 0xf, speed);
    }
    else
        return throwError(ctx, "unknown channel");

    return JS_UNDEFINED;
}

typedef struct
{
    JSContext* ctx;
    JSValueConst func;
} RemapData;

static void remapCallback(void* data, s32 x, s32 y, RemapResult* result)
{
    RemapData* remap = (RemapData*)data;
    JSContext* ctx = remap->ctx;

    JSValue res = JS_Call(ctx, remap->func, JS_UNDEFINED, 3,
                          (JSValueConst[]){
                              JS_NewInt32(ctx, result->index),
                              JS_NewInt32(ctx, x),
                              JS_NewInt32(ctx, y),
                          });

    if(isArray(ctx, res))
    {
        JSValue val = JS_GetPropertyUint32(ctx, res, 0);
        result->index = (u8)(getInteger(ctx, val));
        JS_FreeValue(ctx, val);
        val = JS_GetPropertyUint32(ctx, res, 1);
        result->flip = getInteger2(ctx, val, result->flip);
        JS_FreeValue(ctx, val);
        val = JS_GetPropertyUint32(ctx, res, 2);
        result->rotate = getInteger2(ctx, val, result->rotate);
        JS_FreeValue(ctx, val);
    }
    else
    {
        result->index = JS_IsUndefined(res) ? 0 : (u8)(getInteger(ctx, res));
    }
    JS_FreeValue(ctx, res);
}

static JSValue js_map(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_map, this_val, argc, argv, "15", &points))
        return points;

    (void)this_val;
    s32 x = getInteger2(ctx, argv[0], 0);
    s32 y = getInteger2(ctx, argv[1], 0);
    s32 w = getInteger2(ctx, argv[2], TIC_MAP_SCREEN_WIDTH);
    s32 h = getInteger2(ctx, argv[3], TIC_MAP_SCREEN_HEIGHT);
    s32 sx = getInteger2(ctx, argv[4], 0);
    s32 sy = getInteger2(ctx, argv[5], 0);
    s32 scale = getInteger2(ctx, argv[7], 1);

    static u8 colors[TIC_PALETTE_SIZE];
    s32 count = 0;

    if(argc >= 7)
    {
        if(isArray(ctx, argv[6]))
        {
            for(s32 i = 0; i < TIC_PALETTE_SIZE; i++)
            {
                JSValue val = JS_GetPropertyUint32(ctx, argv[6], i);
                colors[i] = (u8)(getInteger2(ctx, val, -1));
                JS_FreeValue(ctx, val);
                count++;
            }
        }
        else
        {
            colors[0] = (u8)(getInteger2(ctx, argv[6], 0));
            count = 1;
        }
    }

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    if(JS_IsFunction(ctx, argv[8]))
    {
        RemapData data = {ctx, argv[8]};
        core->api.map((tic_mem*)getCore(ctx), x, y, w, h, sx, sy, colors, (u8)(count), scale, remapCallback, &data);
    }
    else
    {
        core->api.map(tic, x, y, w, h, sx, sy, colors, (u8)(count), scale, NULL, NULL);
    }

    return JS_UNDEFINED;
}

static JSValue js_mget(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_mget, this_val, argc, argv, "1", &points))
        return points;

    (void)this_val;

    if(argc < 2)
        return throwError(ctx, "invalid parameters, mget(x y)");

    s32 x = getInteger2(ctx, argv[0], 0);
    s32 y = getInteger2(ctx, argv[1], 0);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    u8 value = core->api.mget(tic, x, y);
    return JS_NewInt32(ctx, value);
}

static JSValue js_mset(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_mset, this_val, argc, argv, "1", &points))
        return points;

    (void)this_val;

    if(argc < 3)
        return throwError(ctx, "invalid parameters, mset(x y tile_id)");

    s32 x = getInteger2(ctx, argv[0], 0);
    s32 y = getInteger2(ctx, argv[1], 0);
    u8 value = (u8)(getInteger2(ctx, argv[2], 0));

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    core->api.mset(tic, x, y, value);

    return JS_UNDEFINED;
}

static JSValue js_peek(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)this_val;

    if(argc < 1)
        return throwError(ctx, "invalid parameters, peek(addr [bits])");

    s32 address = getInteger(ctx, argv[0]);
    s32 bits = getInteger2(ctx, argv[1], BITS_IN_BYTE);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    return JS_NewInt32(ctx, core->api.peek(tic, address, bits));
}

static JSValue js_poke(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)this_val;

    if(argc < 2)
        return throwError(ctx, "invalid parameters, poke(addr value [bits])");

    s32 address = getInteger(ctx, argv[0]);
    u8 value = (u8)(getInteger(ctx, argv[1]));
    s32 bits = getInteger2(ctx, argv[2], BITS_IN_BYTE);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    core->api.poke(tic, address, value, bits);

    return JS_UNDEFINED;
}

static JSValue js_peek1(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    s32 address = getInteger(ctx, argv[0]);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    return JS_NewInt32(ctx, core->api.peek1(tic, address));
}

static JSValue js_poke1(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    s32 address = getInteger(ctx, argv[0]);
    u8 value = (u8)(getInteger(ctx, argv[1]));

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    core->api.poke1(tic, address, value);

    return JS_UNDEFINED;
}

static JSValue js_peek2(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    s32 address = getInteger(ctx, argv[0]);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    return JS_NewInt32(ctx, core->api.peek2(tic, address));
}

static JSValue js_poke2(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    s32 address = getInteger(ctx, argv[0]);
    u8 value = (u8)(getInteger(ctx, argv[1]));

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    core->api.poke2(tic, address, value);

    return JS_UNDEFINED;
}

static JSValue js_peek4(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    s32 address = getInteger(ctx, argv[0]);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    return JS_NewInt32(ctx, core->api.peek4(tic, address));
}

static JSValue js_poke4(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    s32 address = getInteger(ctx, argv[0]);
    u8 value = (u8)(getInteger(ctx, argv[1]));

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    core->api.poke4(tic, address, value);

    return JS_UNDEFINED;
}

static JSValue js_memcpy(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    s32 dest = getInteger(ctx, argv[0]);
    s32 src = getInteger(ctx, argv[1]);
    s32 size = getInteger(ctx, argv[2]);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    core->api.memcpy(tic, dest, src, size);

    return JS_UNDEFINED;
}

static JSValue js_memset(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    s32 dest = getInteger(ctx, argv[0]);
    u8 value = (u8)(getInteger(ctx, argv[1]));
    s32 size = getInteger(ctx, argv[2]);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    core->api.memset(tic, dest, value, size);

    return JS_UNDEFINED;
}

static JSValue js_trace(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    const char* text = JS_ToCString(ctx, argv[0]);
    u8 color = (u8)(getInteger2(ctx, argv[1], TIC_DEFAULT_COLOR));

    core->api.trace(tic, text, color);

    JS_FreeCString(ctx, text);
    return JS_UNDEFINED;
}

static JSValue js_pmem(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    u32 index = getInteger(ctx, argv[0]);

    if(index < TIC_PERSISTENT_SIZE)
    {
        u32 val = core->api.pmem(tic, index, 0, false);

        if(!JS_IsUndefined(argv[1]))
        {
            core->api.pmem(tic, index, getInteger(ctx, argv[1]), true);
        }

        return JS_NewInt32(ctx, val);
    }

    return throwError(ctx, "invalid persistent tic index");
}

static JSValue js_time(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)argv;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    return JS_NewFloat64(ctx, core->api.time(tic));
}

static JSValue js_tstamp(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)argv;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    return JS_NewInt32(ctx, core->api.tstamp(tic));
}

static JSValue js_exit(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)argv;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    core->api.exit(tic);

    return JS_UNDEFINED;
}

static JSValue js_font(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_font, this_val, argc, argv, "2", &points))
        return points;

    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    const char* text = JS_ToCString(ctx, argv[0]);
    s32 x = getInteger(ctx, argv[1]);
    s32 y = getInteger(ctx, argv[2]);
    u8 chromakey = (u8)(getInteger(ctx, argv[3]));
    s32 width = getInteger2(ctx, argv[4], TIC_SPRITESIZE);
    s32 height = getInteger2(ctx, argv[5], TIC_SPRITESIZE);
    bool fixed = JS_ToBool(ctx, argv[6]);
    s32 scale = getInteger2(ctx, argv[7], 1);
    bool alt = JS_ToBool(ctx, argv[8]);

    char* bytes = tic_tool_utf8_latin1(text);

    s32 size = scale ? core->api.font(tic, bytes ? bytes : text, x, y, &chromakey, 1, width, height, fixed, scale, alt) : 0;

    free(bytes);
    JS_FreeCString(ctx, text);
    return JS_NewInt32(ctx, size);
}

static JSValue js_mouse(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)argv;
    (void)this_val;
    tic_core* core = getCore(ctx);

    const tic80_mouse* mouse = &core->memory.ram->input.mouse;

    JSValue arr = JS_NewArray(ctx);

    tic_point pos = core->api.mouse((tic_mem*)core);

    JS_SetPropertyUint32(ctx, arr, 0, JS_NewInt32(ctx, pos.x));
    JS_SetPropertyUint32(ctx, arr, 1, JS_NewInt32(ctx, pos.y));
    JS_SetPropertyUint32(ctx, arr, 2, JS_NewBool(ctx, (bool)(mouse->left)));
    JS_SetPropertyUint32(ctx, arr, 3, JS_NewBool(ctx, (bool)(mouse->middle)));
    JS_SetPropertyUint32(ctx, arr, 4, JS_NewBool(ctx, (bool)(mouse->right)));
    JS_SetPropertyUint32(ctx, arr, 5, JS_NewInt32(ctx, mouse->scrollx));
    JS_SetPropertyUint32(ctx, arr, 6, JS_NewInt32(ctx, mouse->scrolly));

    return arr;
}

static JSValue js_circ(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_circ, this_val, argc, argv, "1", &points))
        return points;

    (void)this_val;

    if(argc < 4)
        return throwError(ctx, "invalid parameters, circ(x y radius color)");

    s32 x = getInteger(ctx, argv[0]);
    s32 y = getInteger(ctx, argv[1]);
    s32 radius = getInteger(ctx, argv[2]);
    s32 color = getInteger(ctx, argv[3]);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    core->api.circ(tic, x, y, radius, (u32)(color));

    return JS_UNDEFINED;
}

static JSValue js_circb(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_circb, this_val, argc, argv, "1", &points))
        return points;

    (void)this_val;

    if(argc < 4)
        return throwError(ctx, "invalid parameters, circb(x y radius color)");

    s32 x = getInteger(ctx, argv[0]);
    s32 y = getInteger(ctx, argv[1]);
    s32 radius = getInteger(ctx, argv[2]);
    s32 color = getInteger(ctx, argv[3]);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    core->api.circb(tic, x, y, radius, (u32)(color));

    return JS_UNDEFINED;
}

static JSValue js_elli(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_elli, this_val, argc, argv, "1", &points))
        return points;

    (void)this_val;

    if(argc < 5)
        return throwError(ctx, "invalid parameters, elli(x y a b color)");

    s32 x = getInteger(ctx, argv[0]);
    s32 y = getInteger(ctx, argv[1]);
    s32 a = getInteger(ctx, argv[2]);
    s32 b = getInteger(ctx, argv[3]);
    s32 color = getInteger(ctx, argv[4]);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    core->api.elli(tic, x, y, a, b, (u32)(color));

    return JS_UNDEFINED;
}

static JSValue js_ellib(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_ellib, this_val, argc, argv, "1", &points))
        return points;

    (void)this_val;

    if(argc < 5)
        return throwError(ctx, "invalid parameters, ellib(x y a b color)");

    s32 x = getInteger(ctx, argv[0]);
    s32 y = getInteger(ctx, argv[1]);
    s32 a = getInteger(ctx, argv[2]);
    s32 b = getInteger(ctx, argv[3]);
    s32 color = getInteger(ctx, argv[4]);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    core->api.ellib(tic, x, y, a, b, (u32)(color));

    return JS_UNDEFINED;
}

static JSValue js_paint(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)this_val;

    if(argc < 3)
        return throwError(ctx, "invalid parameters, paint(x y color [bordercolor])");

    s32 x = getInteger(ctx, argv[0]);
    s32 y = getInteger(ctx, argv[1]);
    s32 color = getInteger(ctx, argv[2]);
    s32 bordercolor = getInteger2(ctx, argv[3], -1);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    core->api.paint(tic, x, y, (u32)(color), (u8)(bordercolor));

    return JS_UNDEFINED;
}

static JSValue js_tri(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_tri, this_val, argc, argv, "135", &points))
        return points;

    (void)this_val;

    if(argc < 7)
        return throwError(ctx, "invalid parameters, tri(x1 y1 x2 y2 x3 y3 color)");

    float pt[6];

    for(s32 i = 0; i < COUNT_OF(pt); i++)
        pt[i] = getNumber(ctx, argv[i]);

    s32 color = getInteger(ctx, argv[6]);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    core->api.tri(tic, pt[0], pt[1], pt[2], pt[3], pt[4], pt[5], (u32)(color));

    return JS_UNDEFINED;
}

static JSValue js_trib(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_trib, this_val, argc, argv, "135", &points))
        return points;

    (void)this_val;

    if(argc < 7)
        return throwError(ctx, "invalid parameters, trib(x1 y1 x2 y2 x3 y3 color)");

    float pt[6];

    for(s32 i = 0; i < COUNT_OF(pt); i++)
        pt[i] = getNumber(ctx, argv[i]);

    s32 color = getInteger(ctx, argv[6]);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    core->api.trib(tic, pt[0], pt[1], pt[2], pt[3], pt[4], pt[5], (u32)(color));

    return JS_UNDEFINED;
}

#if defined(BUILD_DEPRECATED)

static JSValue js_textri(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    float pt[12];

    for(s32 i = 0; i < COUNT_OF(pt); i++)
        pt[i] = getNumber(ctx, argv[i]);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    bool use_map = JS_ToBool(ctx, argv[12]);

    static u8 colors[TIC_PALETTE_SIZE];
    s32 count = 0;
    if(isArray(ctx, argv[13]))
    {
        for(s32 i = 0; i < TIC_PALETTE_SIZE; i++)
        {
            JSValue val = JS_GetPropertyUint32(ctx, argv[13], i);
            colors[i] = (u8)(getInteger2(ctx, val, -1));
            JS_FreeValue(ctx, val);
            count++;
        }
    }
    else
    {
        colors[0] = (u8)(getInteger2(ctx, argv[13], 0));
        count = 1;
    }

    core->api.textri(tic,
                     pt[0], pt[1],   //  xy 1
                     pt[2], pt[3],   //  xy 2
                     pt[4], pt[5],   //  xy 3
                     pt[6], pt[7],   //  uv 1
                     pt[8], pt[9],   //  uv 2
                     pt[10], pt[11], //  uv 3
                     use_map,        //  use_map
                     colors, count); //  chroma

    return JS_UNDEFINED;
}

#endif

static JSValue js_ttri(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)this_val;
    float pt[12];

    for(s32 i = 0; i < COUNT_OF(pt); i++)
        pt[i] = getNumber(ctx, argv[i]);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    tic_texture_src src = argc >= 13 ? getInteger(ctx, argv[12]) : tic_tiles_texture;

    static u8 colors[TIC_PALETTE_SIZE];
    s32 count = 0;
    if(argc >= 14)
    {
        if(isArray(ctx, argv[13]))
        {
            for(s32 i = 0; i < TIC_PALETTE_SIZE; i++)
            {
                JSValue val = JS_GetPropertyUint32(ctx, argv[13], i);
                colors[i] = (u8)(getInteger2(ctx, val, -1));
                JS_FreeValue(ctx, val);
                count++;
            }
        }
        else
        {
            colors[0] = (u8)(getInteger2(ctx, argv[13], 0));
            count = 1;
        }
    }

    float z[3] = {0, 0, 0};
    bool depth = argc >= 17;

    if(depth)
    {
        for(s32 i = 0; i < COUNT_OF(z); i++)
        {
            if(JS_IsUndefined(argv[14 + i]))
                depth = false;
            else
                z[i] = getNumber(ctx, argv[14 + i]);
        }
    }

    core->api.ttri(tic, pt[0], pt[1],        //  xy 1
                   pt[2], pt[3],             //  xy 2
                   pt[4], pt[5],             //  xy 3
                   pt[6], pt[7],             //  uv 1
                   pt[8], pt[9],             //  uv 2
                   pt[10], pt[11],           //  uv 3
                   src,                      //  texture source
                   colors, count,            //  chroma
                   z[0], z[1], z[2], depth); //  depth

    return JS_UNDEFINED;
}

static JSValue js_clip(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    JSValue points;
    if(jsVecArgs(ctx, js_clip, this_val, argc, argv, "1", &points))
        return points;

    (void)argc;
    (void)this_val;
    s32 x = getInteger(ctx, argv[0]);
    s32 y = getInteger(ctx, argv[1]);
    s32 w = getInteger2(ctx, argv[2], TIC80_WIDTH);
    s32 h = getInteger2(ctx, argv[3], TIC80_HEIGHT);

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    core->api.clip(tic, x, y, w, h);

    return JS_UNDEFINED;
}

static JSValue js_music(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    s32 track = getInteger2(ctx, argv[0], -1);
    core->api.music(tic, -1, 0, 0, false, false, -1, -1);

    if(track >= 0)
    {
        if(track > MUSIC_TRACKS - 1)
        {
            return throwError(ctx, "invalid music track index");
        }

        s32 frame = getInteger2(ctx, argv[1], -1);
        s32 row = getInteger2(ctx, argv[2], -1);
        bool loop = JS_IsUndefined(argv[3]) ? true : JS_ToBool(ctx, argv[3]);
        bool sustain = JS_ToBool(ctx, argv[4]);
        s32 tempo = getInteger2(ctx, argv[5], -1);
        s32 speed = getInteger2(ctx, argv[6], -1);

        core->api.music(tic, track, frame, row, loop, sustain, tempo, speed);
    }

    return JS_UNDEFINED;
}

static JSValue js_vbank(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    s32 prev = core->state.vbank.id;

    if(!JS_IsUndefined(argv[0]))
        core->api.vbank(tic, getInteger2(ctx, argv[0], 0));

    return JS_NewUint32(ctx, prev);
}

static JSValue js_sync(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    u32 mask = getInteger2(ctx, argv[0], 0);
    s32 bank = getInteger2(ctx, argv[1], 0);
    bool toCart = JS_ToBool(ctx, argv[2]);

    if(bank >= 0 && bank < TIC_BANKS)
        core->api.sync(tic, mask, bank, toCart);
    else
        return throwError(ctx, "sync() error, invalid bank");

    return JS_UNDEFINED;
}

static JSValue js_reset(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)argv;
    (void)this_val;
    tic_core* core = getCore(ctx);

    core->state.initialized = false;

    return JS_UNDEFINED;
}

static JSValue js_fget(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    u32 index = getInteger2(ctx, argv[0], 0);
    u32 flag = getInteger2(ctx, argv[1], 0);

    bool value = core->api.fget(tic, index, (u8)(flag));

    return JS_NewBool(ctx, value);
}

static JSValue js_fset(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)this_val;

    if(argc < 3)
        return throwError(ctx, "invalid parameters, fset(sprite_id flag bool)");

    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;

    u32 index = getInteger2(ctx, argv[0], 0);
    u32 flag = getInteger2(ctx, argv[1], 0);
    bool value = JS_ToBool(ctx, argv[2]);

    core->api.fset(tic, index, (u8)(flag), value);

    return JS_UNDEFINED;
}

static JSValue js_vqt(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    s32 bin = getInteger(ctx, argv[0]);

    return JS_NewFloat64(ctx, core->api.vqt(tic, bin));
}

static JSValue js_vqts(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    s32 bin = getInteger(ctx, argv[0]);

    return JS_NewFloat64(ctx, core->api.vqts(tic, bin));
}

static JSValue js_vqtr(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    s32 bin = getInteger(ctx, argv[0]);

    return JS_NewFloat64(ctx, core->api.vqtr(tic, bin));
}

static JSValue js_vqtrs(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    s32 bin = getInteger(ctx, argv[0]);

    return JS_NewFloat64(ctx, core->api.vqtrs(tic, bin));
}

static JSValue js_vqtw(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    s32 bin = getInteger(ctx, argv[0]);

    return JS_NewFloat64(ctx, core->api.vqtw(tic, bin));
}

static JSValue js_vqtsw(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    s32 bin = getInteger(ctx, argv[0]);

    return JS_NewFloat64(ctx, core->api.vqtsw(tic, bin));
}

static JSValue js_vqtrw(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    s32 bin = getInteger(ctx, argv[0]);

    return JS_NewFloat64(ctx, core->api.vqtrw(tic, bin));
}

static JSValue js_vqtrsw(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    s32 bin = getInteger(ctx, argv[0]);

    return JS_NewFloat64(ctx, core->api.vqtrsw(tic, bin));
}

static JSValue js_fft(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    s32 start_freq = getInteger(ctx, argv[0]);
    s32 end_freq = getInteger2(ctx, argv[1], -1);

    return JS_NewFloat64(ctx, core->api.fft(tic, start_freq, end_freq));
}

static JSValue js_fftr(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    s32 start_freq = getInteger(ctx, argv[0]);
    s32 end_freq = getInteger2(ctx, argv[1], -1);

    return JS_NewFloat64(ctx, core->api.fftr(tic, start_freq, end_freq));
}

static JSValue js_fftrs(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    s32 start_freq = getInteger(ctx, argv[0]);
    s32 end_freq = getInteger2(ctx, argv[1], -1);

    return JS_NewFloat64(ctx, core->api.fftrs(tic, start_freq, end_freq));
}

static JSValue js_ffts(JSContext* ctx, JSValueConst this_val, s32 argc, JSValueConst* argv)
{
    (void)argc;
    (void)this_val;
    tic_core* core = getCore(ctx);
    tic_mem* tic = (tic_mem*)core;
    s32 start_freq = getInteger(ctx, argv[0]);
    s32 end_freq = getInteger2(ctx, argv[1], -1);

    return JS_NewFloat64(ctx, core->api.ffts(tic, start_freq, end_freq));
}

// The bridge to the cart's files in other languages (core/vms.c): numbers,
// booleans and strings cross it, anything else arrives as undefined.

static JSValue fromValue(JSContext* ctx, const tic_value* value)
{
    switch(value->type)
    {
        case tic_value_bool: return JS_NewBool(ctx, value->number != 0);
        case tic_value_number: return JS_NewFloat64(ctx, value->number);
        case tic_value_string: return JS_NewString(ctx, value->string);
        default: return JS_UNDEFINED;
    }
}

// A string's text is the caller's to give back with JS_FreeCString.
static tic_value toValue(JSContext* ctx, JSValueConst value)
{
    if(JS_IsBool(value))
        return (tic_value){.type = tic_value_bool, .number = JS_ToBool(ctx, value)};

    if(JS_IsNumber(value))
    {
        double number = 0;
        JS_ToFloat64(ctx, &number, value);
        return (tic_value){.type = tic_value_number, .number = number};
    }

    if(JS_IsString(value))
        return (tic_value){.type = tic_value_string, .string = JS_ToCString(ctx, value)};

    return (tic_value){.type = tic_value_nil};
}

static void freeValue(JSContext* ctx, const tic_value* value)
{
    if(value->type == tic_value_string)
        JS_FreeCString(ctx, value->string);
}

static bool callJavascript(tic_mem* tic, const char* name, const tic_value* args, s32 argc, tic_value* ret)
{
    tic_core* core = (tic_core*)tic;
    JSContext* ctx = core->currentVM;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue func = JS_GetPropertyStr(ctx, global, name);
    bool done = false;

    if(JS_IsFunction(ctx, func))
    {
        JSValue argv[TIC_CALL_ARGS];

        for(s32 i = 0; i < argc; i++)
            argv[i] = fromValue(ctx, &args[i]);

        JSValue value = JS_Call(ctx, func, global, argc, (JSValueConst*)argv);

        for(s32 i = 0; i < argc; i++)
            JS_FreeValue(ctx, argv[i]);

        done = !JS_IsException(value);

        if(done)
        {
            tic_value result = toValue(ctx, value);
            *ret = result;

            if(result.type == tic_value_string)
                ret->string = core->files.keep(tic, result.string);

            freeValue(ctx, &result);
        }
        else
        {
            // the error text goes back for the caller to raise
            JSValue exception = JS_GetException(ctx);
            char* text = js_error_text(ctx, exception);

            *ret = (tic_value){.type = tic_value_string, .string = core->files.keep(tic, text)};

            free(text);
            JS_FreeValue(ctx, exception);
        }

        JS_FreeValue(ctx, value);
    }

    JS_FreeValue(ctx, func);
    JS_FreeValue(ctx, global);

    return done;
}

// A function of a file in another language: data holds the file's name, the
// call (name, ...args).
static JSValue js_foreign_call(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic, JSValueConst* data)
{
    (void)this_val;
    (void)magic;

    tic_core* core = getCore(ctx);
    const char* name = JS_ToCString(ctx, data[0]);
    const char* func = argc ? JS_ToCString(ctx, argv[0]) : NULL;
    const tic_cart_file* file = name ? core->files.find((tic_mem*)core, name) : NULL;
    JSValue result = JS_UNDEFINED;

    if(!file || !func)
        result = JS_ThrowInternalError(ctx, "no such file in the cart");
    else if(argc - 1 > TIC_CALL_ARGS)
        result = JS_ThrowRangeError(ctx, "%s.%s takes %d arguments at most", name, func, TIC_CALL_ARGS);
    else
    {
        tic_value args[TIC_CALL_ARGS], ret;

        for(s32 i = 1; i < argc; i++)
            args[i - 1] = toValue(ctx, argv[i]);

        const bool done = core->files.call((tic_mem*)core, file, func, args, argc - 1, &ret);

        for(s32 i = 1; i < argc; i++)
            freeValue(ctx, &args[i - 1]);

        if(done)
            result = fromValue(ctx, &ret);
        else if(ret.type == tic_value_string && ret.string)
            result = JS_ThrowInternalError(ctx, "%s", ret.string);
        else
            result = JS_ThrowReferenceError(ctx, "'%s' has no function '%s'", name, func);
    }

    JS_FreeCString(ctx, func);
    JS_FreeCString(ctx, name);

    return result;
}

// Builds the proxy of a file in another language from its call function.
static const char ProxyMaker[] =
    "(call) => new Proxy({}, {get: (cache, key) => typeof key !== 'string' ? undefined :"
    " key in cache ? cache[key] : (cache[key] = (...args) => call(key, ...args))})";

// require(name): a file of the cart in this language is a module of this
// context, run once with module, exports and require; a file in another
// language answers through a proxy, whose functions call into its own VM.
// data holds the proxy maker and the cache of what require gave.
#if defined(TIC_TS)
static char* transpile(tic_core* core, const char* code);
#endif

static JSValue js_require(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic, JSValueConst* data)
{
    (void)this_val;
    (void)magic;

    tic_core* core = getCore(ctx);
    const char* name = argc ? JS_ToCString(ctx, argv[0]) : NULL;

    if(!name)
        return JS_ThrowTypeError(ctx, "require takes the name of a file");

    JSValue result = JS_GetPropertyStr(ctx, data[1], name);
    const tic_cart_file* file = JS_IsUndefined(result) ? core->files.find((tic_mem*)core, name) : NULL;

    if(!JS_IsUndefined(result))
        ; // given before
    else if(!file)
        result = JS_ThrowReferenceError(ctx, "the cart has no file '%s'", name);
    else if(!file->script)
        result = JS_ThrowTypeError(ctx, "'%s' is a data file: it is read with readFile, not run", name);
    else if(file->script == core->currentScript)
    {
        // the wrapper sits on the file's first line, which is a blank one
        // kept for the line count, so the lines stay the cart's
        static const char Head[] = "(function(module, exports, require) {";
        static const char Tail[] = "\n})";

#if defined(TIC_TS)
        // a TypeScript module loses its types first, like the main file
        char* code = transpile(core, file->code);
#else
        char* code = strdup(file->code);
#endif

        const size_t size = code ? sizeof Head - 1 + strlen(code) + sizeof Tail - 1 : 0;
        char* source = code ? malloc(size + 1) : NULL;

        if(!code)
            result = JS_ThrowSyntaxError(ctx, "'%s' does not compile", name);
        else if(!source)
            result = JS_ThrowOutOfMemory(ctx);
        else
        {
            snprintf(source, size + 1, "%s%s%s", Head, code, Tail);

            JSValue func = JS_Eval(ctx, source, size, "index.js", JS_EVAL_TYPE_GLOBAL);
            free(source);

            if(JS_IsException(func))
                result = func;
            else
            {
                JSValue module = JS_NewObject(ctx);
                JS_SetPropertyStr(ctx, module, "exports", JS_NewObject(ctx));

                // cached before it runs: two files can require each other
                JS_SetPropertyStr(ctx, data[1], name, JS_DupValue(ctx, module));

                JSValue global = JS_GetGlobalObject(ctx);
                JSValue args[] = {module, JS_GetPropertyStr(ctx, module, "exports"), JS_GetPropertyStr(ctx, global, "require")};
                JS_FreeValue(ctx, global);

                JSValue value = JS_Call(ctx, func, JS_UNDEFINED, COUNT_OF(args), args);

                if(JS_IsException(value))
                    result = value;
                else
                {
                    JS_FreeValue(ctx, value);
                    result = JS_GetPropertyStr(ctx, module, "exports");
                    JS_SetPropertyStr(ctx, data[1], name, JS_DupValue(ctx, result));
                }

                for(s32 i = 0; i < COUNT_OF(args); i++)
                    JS_FreeValue(ctx, args[i]);

                JS_FreeValue(ctx, func);
            }
        }

        free(code);
    }
    else if(!file->script->call)
        result = JS_ThrowTypeError(ctx, "'%s' is %s, which can't be called from another language", name, file->script->name);
    else if(!core->files.require((tic_mem*)core, name))
        result = JS_ThrowInternalError(ctx, "can't start '%s'", name);
    else
    {
        JSValue fileName = JS_NewString(ctx, name);
        JSValue call = JS_NewCFunctionData(ctx, js_foreign_call, 1, 0, 1, &fileName);

        result = JS_Call(ctx, data[0], JS_UNDEFINED, 1, &call);

        if(!JS_IsException(result))
            JS_SetPropertyStr(ctx, data[1], name, JS_DupValue(ctx, result));

        JS_FreeValue(ctx, call);
        JS_FreeValue(ctx, fileName);
    }

    JS_FreeCString(ctx, name);
    return result;
}

// readFile(name): the text of a file of the cart, its name with the
// extension ("levels.txt"), or undefined. Nothing of the real machine: the
// cart's own files only, read-only, as Lua's io.
static JSValue js_readFile(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)this_val;

    tic_core* core = getCore(ctx);
    const char* name = argc ? JS_ToCString(ctx, argv[0]) : NULL;

    if(!name)
        return JS_ThrowTypeError(ctx, "readFile takes the name of a file of the cart");

    s32 size = 0;
    const char* text = core->files.read((tic_mem*)core, name, &size);
    JS_FreeCString(ctx, name);

    return text ? JS_NewStringLen(ctx, text, (size_t)size) : JS_UNDEFINED;
}

// The vVPU (core/vpu.h): new Vec(1, 2, 3), new Vec([[1, 2], [3, 4]]),
// Vec.batch(count, dim, ...fill). JS has no operators of its own for it, so
// a.add(b).mul(2); data is a Float32Array over the batch, in the vVPU RAM.
// A batch goes when QuickJS collects its Vec.

typedef struct
{
    tic_vpu_batch batch;
} JsVec;

static JSClassID VecClass;

static void vecFinalize(JSRuntime* rt, JSValueConst value)
{
    JsVec* vec = JS_GetOpaque(value, VecClass);
    tic_core* core = JS_GetRuntimeOpaque(rt);

    if(vec)
    {
        if(core)
            core->vpu.api.free(core, &vec->batch);

        js_free_rt(rt, vec);
    }
}

static JsVec* toJsVec(JSValueConst value)
{
    return JS_GetOpaque(value, VecClass);
}

static bool jsVecBatch(JSValueConst value, tic_vpu_batch* batch)
{
    JsVec* vec = JS_IsObject(value) ? toJsVec(value) : NULL;

    if(vec)
        *batch = vec->batch;

    return vec;
}

static JSValue newJsVec(JSContext* ctx, s32 count, s32 dim, JsVec** out)
{
    tic_core* core = getCore(ctx);
    JsVec* vec = js_mallocz(ctx, sizeof(JsVec));

    if(!vec)
        return JS_EXCEPTION;

    if(!core->vpu.api.alloc(core, count, dim, &vec->batch))
    {
        js_free(ctx, vec);
        return count < 1 || dim < 1 ? JS_ThrowRangeError(ctx, "a vector needs a size")
                                    : JS_ThrowRangeError(ctx, "the vVPU RAM is full (64 KB)");
    }

    JSValue obj = JS_NewObjectClass(ctx, VecClass);

    if(JS_IsException(obj))
    {
        core->vpu.api.free(core, &vec->batch);
        js_free(ctx, vec);
        return obj;
    }

    JS_SetOpaque(obj, vec);
    *out = vec;
    return obj;
}

static float* jsVecData(JSContext* ctx, JsVec* vec)
{
    tic_core* core = getCore(ctx);
    return core->vpu.api.data(core, &vec->batch);
}

// a Vec, or a number as a batch of one of dim 1 to free
static bool jsBatch(JSContext* ctx, JSValueConst value, tic_vpu_batch* batch, bool* temporary)
{
    JsVec* vec = toJsVec(value);
    *temporary = !vec;

    if(vec)
    {
        *batch = vec->batch;
        return true;
    }

    double number;

    if(JS_ToFloat64(ctx, &number, value))
        return false;

    tic_core* core = getCore(ctx);

    if(!core->vpu.api.alloc(core, 1, 1, batch))
    {
        JS_ThrowRangeError(ctx, "the vVPU RAM is full (64 KB)");
        return false;
    }

    *core->vpu.api.data(core, batch) = (float)number;
    return true;
}

static bool jsShape(JSContext* ctx, const tic_vpu_batch* a, const tic_vpu_batch* b, s32* count, s32* dim)
{
    if(!(a->count == b->count || a->count == 1 || b->count == 1) || !(a->dim == b->dim || a->dim == 1 || b->dim == 1))
    {
        JS_ThrowTypeError(ctx, "vectors of %dx%d and %dx%d don't go together", a->count, a->dim, b->count, b->dim);
        return false;
    }

    *count = a->count > b->count ? a->count : b->count;
    *dim = a->dim > b->dim ? a->dim : b->dim;
    return true;
}

static JSValue js_vec_arith(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic)
{
    tic_core* core = getCore(ctx);
    JsVec* a = toJsVec(this_val);

    if(!a)
        return JS_ThrowTypeError(ctx, "not a Vec");

    tic_vpu_batch b;
    bool temporary;

    if(!jsBatch(ctx, argc ? argv[0] : JS_UNDEFINED, &b, &temporary))
        return JS_EXCEPTION;

    s32 count, dim;
    JsVec* out = NULL;
    JSValue result = jsShape(ctx, &a->batch, &b, &count, &dim) ? newJsVec(ctx, count, dim, &out) : JS_EXCEPTION;

    if(out)
        core->vpu.api.op2(core, (tic_vpu_op)magic, &out->batch, &a->batch, &b);

    if(temporary)
        core->vpu.api.free(core, &b);

    return result;
}

enum
{
    VEC_NEG,
    VEC_FLOOR,
    VEC_COPY,
    VEC_NORM,
};

static JSValue js_vec_unary(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic)
{
    (void)argc;
    (void)argv;

    tic_core* core = getCore(ctx);
    JsVec* a = toJsVec(this_val);

    if(!a)
        return JS_ThrowTypeError(ctx, "not a Vec");

    JsVec* out = NULL;
    JSValue result = newJsVec(ctx, a->batch.count, a->batch.dim, &out);

    if(out)
        switch(magic)
        {
            case VEC_NEG: core->vpu.api.neg(core, &out->batch, &a->batch); break;
            case VEC_FLOOR: core->vpu.api.floor(core, &out->batch, &a->batch); break;
            case VEC_NORM: core->vpu.api.normalize(core, &out->batch, &a->batch); break;
            default:
                memcpy(jsVecData(ctx, out), jsVecData(ctx, a), sizeof(float) * a->batch.count * a->batch.dim);
                break;
        }

    return result;
}

// a RangeError unless src broadcasts into dst, which an in-place op can't grow
static JSValue jsFits(JSContext* ctx, JSValueConst this_val, const tic_vpu_batch* dst, const tic_vpu_batch* src)
{
    if(!tic_vpu_fits(dst, src))
        return JS_ThrowRangeError(ctx, "vectors of %dx%d don't go into %dx%d", src->count, src->dim, dst->count, dst->dim);

    return JS_DupValue(ctx, this_val);
}

static JSValue js_vec_madd(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic)
{
    tic_core* core = getCore(ctx);
    JsVec* a = toJsVec(this_val);
    JsVec* b = argc ? toJsVec(argv[0]) : NULL;

    if(!a || !b)
        return JS_ThrowTypeError(ctx, "it takes a Vec");

    double k = 1;

    if(argc > 1 && JS_ToFloat64(ctx, &k, argv[1]))
        return JS_EXCEPTION;

    // the core leaves a as it is when b doesn't fit
    if(magic)
        core->vpu.api.lerp(core, &a->batch, &b->batch, (float)k);
    else
        core->vpu.api.madd(core, &a->batch, &b->batch, (float)k);

    return jsFits(ctx, this_val, &a->batch, &b->batch);
}

// a Vec, or numbers from index on, as a batch to free
static bool jsArgs(JSContext* ctx, int argc, JSValueConst* argv, s32 index, s32 last, tic_vpu_batch* batch, bool* temporary)
{
    if(index < argc && toJsVec(argv[index]))
        return jsBatch(ctx, argv[index], batch, temporary);

    const s32 dim = MAX(MIN(last, argc - 1) - index + 1, 1);
    tic_core* core = getCore(ctx);
    *temporary = true;

    if(!core->vpu.api.alloc(core, 1, dim, batch))
    {
        JS_ThrowRangeError(ctx, "the vVPU RAM is full (64 KB)");
        return false;
    }

    float* data = core->vpu.api.data(core, batch);

    for(s32 j = 0; j < dim; j++)
    {
        double value = 0;

        if(index + j < argc && JS_ToFloat64(ctx, &value, argv[index + j]))
        {
            core->vpu.api.free(core, batch);
            return false;
        }

        data[j] = (float)value;
    }

    return true;
}

static JSValue js_vec_wrap(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    tic_core* core = getCore(ctx);
    JsVec* a = toJsVec(this_val);
    tic_vpu_batch size;
    bool temporary;

    if(!a)
        return JS_ThrowTypeError(ctx, "not a Vec");

    if(!jsArgs(ctx, argc, argv, 0, argc - 1, &size, &temporary))
        return JS_EXCEPTION;

    core->vpu.api.wrap(core, &a->batch, &size);
    const tic_vpu_batch shape = size;

    if(temporary)
        core->vpu.api.free(core, &size);

    return jsFits(ctx, this_val, &a->batch, &shape);
}

static JSValue js_vec_clamp(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    tic_core* core = getCore(ctx);
    JsVec* a = toJsVec(this_val);
    tic_vpu_batch lo, hi;
    bool tmpLo, tmpHi;

    if(!a)
        return JS_ThrowTypeError(ctx, "not a Vec");

    if(!jsArgs(ctx, argc, argv, 0, 0, &lo, &tmpLo))
        return JS_EXCEPTION;

    if(!jsArgs(ctx, argc, argv, 1, 1, &hi, &tmpHi))
    {
        if(tmpLo)
            core->vpu.api.free(core, &lo);
        return JS_EXCEPTION;
    }

    core->vpu.api.clamp(core, &a->batch, &lo, &hi);
    const tic_vpu_batch loShape = lo, hiShape = hi;

    if(tmpLo)
        core->vpu.api.free(core, &lo);
    if(tmpHi)
        core->vpu.api.free(core, &hi);

    return tic_vpu_fits(&a->batch, &loShape) ? jsFits(ctx, this_val, &a->batch, &hiShape) : jsFits(ctx, this_val, &a->batch, &loShape);
}

enum
{
    VEC_DOT,
    VEC_DIST,
    VEC_LEN,
    VEC_CROSS,
    VEC_MAT,
};

// one number for one vector, a Vec of dim 1 for a batch
static JSValue jsScalars(JSContext* ctx, JSValue result, JsVec* out)
{
    if(out && out->batch.count == 1)
    {
        const float value = jsVecData(ctx, out)[0];
        JS_FreeValue(ctx, result);
        return JS_NewFloat64(ctx, value);
    }

    return result;
}

static JSValue js_vec_geometry(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic)
{
    tic_core* core = getCore(ctx);
    JsVec* a = toJsVec(this_val);
    JsVec* b = argc ? toJsVec(argv[0]) : NULL;
    JsVec* out = NULL;
    s32 count = a ? a->batch.count : 0, dim = 0;

    if(!a || (magic != VEC_LEN && !b))
        return JS_ThrowTypeError(ctx, "it takes a Vec");

    if(b && magic != VEC_MAT && !jsShape(ctx, &a->batch, &b->batch, &count, &dim))
        return JS_EXCEPTION;

    switch(magic)
    {
        case VEC_DOT:
        {
            JSValue result = newJsVec(ctx, count, 1, &out);
            if(out) core->vpu.api.dot(core, &out->batch, &a->batch, &b->batch);
            return jsScalars(ctx, result, out);
        }
        case VEC_DIST:
        {
            JSValue result = newJsVec(ctx, count, 1, &out);
            if(out) core->vpu.api.distance(core, &out->batch, &a->batch, &b->batch);
            return jsScalars(ctx, result, out);
        }
        case VEC_LEN:
        {
            JSValue result = newJsVec(ctx, count, 1, &out);
            if(out) core->vpu.api.length(core, &out->batch, &a->batch);
            return jsScalars(ctx, result, out);
        }
        case VEC_CROSS:
        {
            if(dim < 2 || dim > 3)
                return JS_ThrowTypeError(ctx, "cross takes 2D or 3D vectors");

            JSValue result = newJsVec(ctx, count, dim == 2 ? 1 : 3, &out);
            if(out) core->vpu.api.cross(core, &out->batch, &a->batch, &b->batch);
            return dim == 2 ? jsScalars(ctx, result, out) : result;
        }
        default:
        {
            if(b->batch.count != a->batch.dim)
                return JS_ThrowTypeError(ctx, "a matrix for vectors of %d needs %d rows", a->batch.dim, a->batch.dim);

            JSValue result = newJsVec(ctx, a->batch.count, b->batch.dim, &out);
            if(out) core->vpu.api.matmul(core, &out->batch, &a->batch, &b->batch);
            return result;
        }
    }
}

// x, y, z, w
static JSValue js_vec_component(JSContext* ctx, JSValueConst this_val, int magic)
{
    JsVec* a = toJsVec(this_val);

    if(!a)
        return JS_ThrowTypeError(ctx, "not a Vec");

    if(a->batch.count != 1)
        return JS_ThrowTypeError(ctx, "a batch has no x: take one of its vectors, b.get(i)");

    return magic < a->batch.dim ? JS_NewFloat64(ctx, jsVecData(ctx, a)[magic]) : JS_UNDEFINED;
}

static JSValue js_vec_set_component(JSContext* ctx, JSValueConst this_val, JSValueConst value, int magic)
{
    JsVec* a = toJsVec(this_val);
    double number;

    if(!a || a->batch.count != 1 || magic >= a->batch.dim)
        return JS_ThrowTypeError(ctx, "the vector has no such component");

    if(JS_ToFloat64(ctx, &number, value))
        return JS_EXCEPTION;

    jsVecData(ctx, a)[magic] = (float)number;
    return JS_UNDEFINED;
}

enum
{
    VEC_COUNT,
    VEC_DIM,
    VEC_DATA,
};

static JSValue js_vec_info(JSContext* ctx, JSValueConst this_val, int magic)
{
    JsVec* a = toJsVec(this_val);

    if(!a)
        return JS_ThrowTypeError(ctx, "not a Vec");

    if(magic == VEC_COUNT)
        return JS_NewInt32(ctx, a->batch.count);

    if(magic == VEC_DIM)
        return JS_NewInt32(ctx, a->batch.dim);

    // a Float32Array over the batch, its memory the vVPU's
    const size_t size = sizeof(float) * (size_t)a->batch.count * (size_t)a->batch.dim;
    JSValue buffer = JS_NewArrayBuffer(ctx, (uint8_t*)jsVecData(ctx, a), size, 0, NULL, NULL, false);

    if(JS_IsException(buffer))
        return buffer;

    JSValue args[] = {buffer, JS_NewInt32(ctx, 0), JS_NewInt32(ctx, a->batch.count * a->batch.dim)};
    JSValue array = JS_NewTypedArray(ctx, COUNT_OF(args), args, JS_TYPED_ARRAY_FLOAT32);
    JS_FreeValue(ctx, buffer);
    return array;
}

// get(i): a component of a vector, or a vector of a batch
static JSValue js_vec_get(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    JsVec* a = toJsVec(this_val);
    int32_t i = 0;

    if(!a)
        return JS_ThrowTypeError(ctx, "not a Vec");

    if(argc && JS_ToInt32(ctx, &i, argv[0]))
        return JS_EXCEPTION;

    if(a->batch.count == 1)
        return i >= 0 && i < a->batch.dim ? JS_NewFloat64(ctx, jsVecData(ctx, a)[i]) : JS_UNDEFINED;

    if(i < 0 || i >= a->batch.count)
        return JS_UNDEFINED;

    JsVec* out = NULL;
    JSValue result = newJsVec(ctx, 1, a->batch.dim, &out);

    if(out)
        memcpy(jsVecData(ctx, out), jsVecData(ctx, a) + i * a->batch.dim, sizeof(float) * a->batch.dim);

    return result;
}

// set(i, value): a component, or a vector of a batch
static JSValue js_vec_set(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    JsVec* a = toJsVec(this_val);
    int32_t i = 0;

    if(!a || argc < 2 || JS_ToInt32(ctx, &i, argv[0]))
        return JS_ThrowTypeError(ctx, "set takes an index and a value");

    if(a->batch.count == 1)
    {
        double value;

        if(i < 0 || i >= a->batch.dim || JS_ToFloat64(ctx, &value, argv[1]))
            return JS_ThrowRangeError(ctx, "the vector has no component %d", i);

        jsVecData(ctx, a)[i] = (float)value;
    }
    else
    {
        JsVec* row = toJsVec(argv[1]);

        if(i < 0 || i >= a->batch.count || !row || row->batch.count != 1 || row->batch.dim != a->batch.dim)
            return JS_ThrowRangeError(ctx, "a batch's vector takes a vector of %d", a->batch.dim);

        memcpy(jsVecData(ctx, a) + i * a->batch.dim, jsVecData(ctx, row), sizeof(float) * a->batch.dim);
    }

    return JS_DupValue(ctx, this_val);
}

static JSValue js_vec_tostring(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)argc;
    (void)argv;

    JsVec* a = toJsVec(this_val);
    char text[256];

    if(!a)
        return JS_ThrowTypeError(ctx, "not a Vec");

    if(a->batch.count > 1)
        snprintf(text, sizeof text, "Vec batch %dx%d", a->batch.count, a->batch.dim);
    else
    {
        size_t used = (size_t)snprintf(text, sizeof text, "Vec(");
        const float* data = jsVecData(ctx, a);

        for(s32 j = 0; j < a->batch.dim && used < sizeof text - 16; j++)
            used += (size_t)snprintf(text + used, sizeof text - used, j ? ", %g" : "%g", data[j]);

        snprintf(text + used, sizeof text - used, ")");
    }

    return JS_NewString(ctx, text);
}

static bool fillFrom(JSContext* ctx, JSValueConst list, float* data, s32 count)
{
    for(s32 j = 0; j < count; j++)
    {
        JSValue item = JS_GetPropertyUint32(ctx, list, (uint32_t)j);
        double value = 0;
        const int failed = JS_ToFloat64(ctx, &value, item);
        JS_FreeValue(ctx, item);

        if(failed)
            return false;

        data[j] = (float)value;
    }

    return true;
}

static s32 lengthOf(JSContext* ctx, JSValueConst list)
{
    int64_t length = 0;
    JS_GetLength(ctx, list, &length);
    return (s32)length;
}

// new Vec(1, 2), new Vec([1, 2]), new Vec([[1, 2], [3, 4]])
static JSValue js_vec_ctor(JSContext* ctx, JSValueConst new_target, int argc, JSValueConst* argv)
{
    (void)new_target;

    JsVec* out = NULL;

    if(argc == 1 && JS_IsArray(argv[0]))
    {
        const s32 count = lengthOf(ctx, argv[0]);
        JSValue first = JS_GetPropertyUint32(ctx, argv[0], 0);
        const bool rows = JS_IsArray(first);
        const s32 dim = rows ? lengthOf(ctx, first) : count;
        JS_FreeValue(ctx, first);

        JSValue result = newJsVec(ctx, rows ? count : 1, dim, &out);

        if(!out)
            return result;

        float* data = jsVecData(ctx, out);

        for(s32 i = 0; i < (rows ? count : 1); i++)
        {
            JSValue row = rows ? JS_GetPropertyUint32(ctx, argv[0], (uint32_t)i) : JS_DupValue(ctx, argv[0]);
            const bool ok = fillFrom(ctx, row, data + i * dim, dim);
            JS_FreeValue(ctx, row);

            if(!ok)
            {
                JS_FreeValue(ctx, result);
                return JS_EXCEPTION;
            }
        }

        return result;
    }

    JSValue result = newJsVec(ctx, 1, argc, &out);

    if(!out)
        return result;

    float* data = jsVecData(ctx, out);

    for(s32 j = 0; j < argc; j++)
    {
        double value;

        if(JS_ToFloat64(ctx, &value, argv[j]))
        {
            JS_FreeValue(ctx, result);
            return JS_EXCEPTION;
        }

        data[j] = (float)value;
    }

    return result;
}

// Vec.batch(count, dim, ...fill)
static JSValue js_vec_batch(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)this_val;

    int32_t count = 0, dim = 0;

    if(argc < 2 || JS_ToInt32(ctx, &count, argv[0]) || JS_ToInt32(ctx, &dim, argv[1]))
        return JS_ThrowTypeError(ctx, "Vec.batch takes a count and a dim");

    JsVec* out = NULL;
    JSValue result = newJsVec(ctx, count, dim, &out);

    if(!out)
        return result;

    float* data = jsVecData(ctx, out);

    for(s32 j = 0; j < dim && j + 2 < argc; j++)
    {
        double value;

        if(JS_ToFloat64(ctx, &value, argv[j + 2]))
        {
            JS_FreeValue(ctx, result);
            return JS_EXCEPTION;
        }

        for(s32 i = 0; i < count; i++)
            data[i * dim + j] = (float)value;
    }

    return result;
}

static const JSCFunctionListEntry VecMethods[] =
    {
        JS_CFUNC_MAGIC_DEF("add", 1, js_vec_arith, TIC_VPU_ADD),
        JS_CFUNC_MAGIC_DEF("sub", 1, js_vec_arith, TIC_VPU_SUB),
        JS_CFUNC_MAGIC_DEF("mul", 1, js_vec_arith, TIC_VPU_MUL),
        JS_CFUNC_MAGIC_DEF("div", 1, js_vec_arith, TIC_VPU_DIV),
        JS_CFUNC_MAGIC_DEF("min", 1, js_vec_arith, TIC_VPU_MIN),
        JS_CFUNC_MAGIC_DEF("max", 1, js_vec_arith, TIC_VPU_MAX),
        JS_CFUNC_MAGIC_DEF("neg", 0, js_vec_unary, VEC_NEG),
        JS_CFUNC_MAGIC_DEF("floor", 0, js_vec_unary, VEC_FLOOR),
        JS_CFUNC_MAGIC_DEF("copy", 0, js_vec_unary, VEC_COPY),
        JS_CFUNC_MAGIC_DEF("norm", 0, js_vec_unary, VEC_NORM),
        JS_CFUNC_MAGIC_DEF("madd", 2, js_vec_madd, 0),
        JS_CFUNC_MAGIC_DEF("lerp", 2, js_vec_madd, 1),
        JS_CFUNC_DEF("wrap", 2, js_vec_wrap),
        JS_CFUNC_DEF("clamp", 2, js_vec_clamp),
        JS_CFUNC_MAGIC_DEF("dot", 1, js_vec_geometry, VEC_DOT),
        JS_CFUNC_MAGIC_DEF("dist", 1, js_vec_geometry, VEC_DIST),
        JS_CFUNC_MAGIC_DEF("len", 0, js_vec_geometry, VEC_LEN),
        JS_CFUNC_MAGIC_DEF("cross", 1, js_vec_geometry, VEC_CROSS),
        JS_CFUNC_MAGIC_DEF("mat", 1, js_vec_geometry, VEC_MAT),
        JS_CFUNC_DEF("get", 1, js_vec_get),
        JS_CFUNC_DEF("set", 2, js_vec_set),
        JS_CFUNC_DEF("toString", 0, js_vec_tostring),
        JS_CGETSET_MAGIC_DEF("x", js_vec_component, js_vec_set_component, 0),
        JS_CGETSET_MAGIC_DEF("y", js_vec_component, js_vec_set_component, 1),
        JS_CGETSET_MAGIC_DEF("z", js_vec_component, js_vec_set_component, 2),
        JS_CGETSET_MAGIC_DEF("w", js_vec_component, js_vec_set_component, 3),
        JS_CGETSET_MAGIC_DEF("count", js_vec_info, NULL, VEC_COUNT),
        JS_CGETSET_MAGIC_DEF("dim", js_vec_info, NULL, VEC_DIM),
        JS_CGETSET_MAGIC_DEF("data", js_vec_info, NULL, VEC_DATA),
};

static void initVec(JSContext* ctx, JSValueConst global)
{
    JSRuntime* rt = JS_GetRuntime(ctx);
    JS_SetRuntimeOpaque(rt, getCore(ctx));

    JS_NewClassID(rt, &VecClass);

    const JSClassDef def = {.class_name = "Vec", .finalizer = vecFinalize};
    JS_NewClass(rt, VecClass, &def);

    JSValue proto = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, proto, VecMethods, COUNT_OF(VecMethods));
    JS_SetClassProto(ctx, VecClass, proto);

    JSValue ctor = JS_NewCFunction2(ctx, js_vec_ctor, "Vec", 0, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, ctor, proto);
    JS_SetPropertyStr(ctx, ctor, "batch", JS_NewCFunction(ctx, js_vec_batch, "batch", 2));
    JS_SetPropertyStr(ctx, global, "Vec", ctor);
}

static void initRequire(JSContext* ctx, JSValueConst global)
{
    JS_SetPropertyStr(ctx, global, "readFile", JS_NewCFunction(ctx, js_readFile, "readFile", 1));

    JSValue data[] = {
        JS_Eval(ctx, ProxyMaker, sizeof ProxyMaker - 1, "<require>", JS_EVAL_TYPE_GLOBAL),
        JS_NewObject(ctx),
    };

    JS_SetPropertyStr(ctx, global, "require", JS_NewCFunctionData(ctx, js_require, 1, 0, COUNT_OF(data), data));

    for(s32 i = 0; i < COUNT_OF(data); i++)
        JS_FreeValue(ctx, data[i]);
}

// The clock of old consoles (core.h): QuickJS asks this every 10000 of its
// checks, at loop turns and calls. A turn of a counting loop is two checks
// and two Lua instructions, so a check is a cycle, measured in multi-test.
enum
{
    JS_CLOCK_STEP = 10000,
};

static int jsClockInterrupt(JSRuntime* rt, void* opaque)
{
    (void)rt;
    ((tic_core*)opaque)->clock.used += JS_CLOCK_STEP;

    // a clock slows the cart down, it never stops it
    return 0;
}

static bool initJavascript(tic_mem* tic, const char* code)
{
    closeJavascript(tic);

    JSRuntime* rt = JS_NewRuntime();
#ifndef NDEBUG
    JS_SetDumpFlags(rt, JS_DUMP_LEAKS);
#endif
    JSContext* ctx = JS_NewContext(rt);

    tic_core* core = (tic_core*)tic;

    if(core->clock.budget)
        JS_SetInterruptHandler(rt, jsClockInterrupt, core);
    core->currentVM = ctx;
    JS_SetContextOpaque(ctx, core);

    {
        JSValue global = JS_GetGlobalObject(ctx);

#define API_FUNC_DEF(name, _, __, paramsCount, ...) \
    JS_SetPropertyStr(ctx, global, #name, JS_NewCFunction(ctx, js_##name, #name, paramsCount));

        TIC_API_LIST(API_FUNC_DEF)

#if defined(BUILD_DEPRECATED)
        API_FUNC_DEF(textri, _, _, 14)
#endif

#undef API_FUNC_DEF

        initRequire(ctx, global);
        initVec(ctx, global);

        JS_FreeValue(ctx, global);
    }

    JSValue ret = JS_Eval(ctx, code, strlen(code), "index.js", JS_EVAL_TYPE_GLOBAL);
    if(JS_IsException(ret))
    {
        js_std_dump_error(ctx);
        closeJavascript(tic);
        return false;
    }
    else
        JS_FreeValue(ctx, ret);

    return true;
}

static bool callFunc1(JSContext* ctx, JSValue func, JSValue this_val, JSValue value)
{
    JSValue ret = JS_Call(ctx, func, this_val, 1, (JSValueConst[]){value});
    if(JS_IsException(ret))
    {
        js_std_dump_error(ctx);
        return false;
    }
    else
        JS_FreeValue(ctx, ret);

    return true;
}

static bool callFunc(JSContext* ctx, JSValue func, JSValue this_val)
{
    JSValue ret = JS_Call(ctx, func, this_val, 0, NULL);
    if(JS_IsException(ret))
    {
        js_std_dump_error(ctx);
        return false;
    }
    else
        JS_FreeValue(ctx, ret);

    return true;
}

static void callJavascriptTick(tic_mem* tic)
{
    tic_core* core = (tic_core*)tic;
    JSContext* ctx = core->currentVM;

    if(ctx)
    {
        JSValue global = JS_GetGlobalObject(ctx);
        JSValue func = JS_GetPropertyStr(ctx, global, TIC_FN);

        if(JS_IsFunction(ctx, func))
        {
            {
                JSContext* ctx1;

                for(;;)
                {
                    s32 err = JS_ExecutePendingJob(JS_GetRuntime(ctx), &ctx1);
                    if(err <= 0)
                    {
                        if(err < 0)
                        {
                            js_std_dump_error(ctx);
                        }
                        break;
                    }
                }
            }

            if(callFunc(ctx, func, global))
            {
#if defined(BUILD_DEPRECATED)
                // call OVR() callback for backward compatibility
                {
                    JSValue ovrfunc = JS_GetPropertyStr(ctx, global, OVR_FN);

                    if(JS_IsFunction(ctx, ovrfunc))
                    {
                        OVR(core)
                        {
                            callFunc(ctx, ovrfunc, global);
                        }
                    }

                    JS_FreeValue(ctx, ovrfunc);
                }
#endif
            }
        }
        else
            core->data->error(core->data->data, "'function TIC()...' isn't found :(");

        JS_FreeValue(ctx, func);
        JS_FreeValue(ctx, global);
    }
}

static void callJavascriptIntCallback(tic_mem* tic, s32 value, void* data, const char* name)
{
    (void)data;
    tic_core* core = (tic_core*)tic;
    JSContext* ctx = core->currentVM;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue func = JS_GetPropertyStr(ctx, global, name);

    if(JS_IsFunction(ctx, func))
    {
        callFunc1(ctx, func, global, JS_NewInt32(ctx, value));
    }

    JS_FreeValue(ctx, func);
    JS_FreeValue(ctx, global);
}

static void callJavascriptScanline(tic_mem* tic, s32 row, void* data)
{
    callJavascriptIntCallback(tic, row, data, SCN_FN);

    // try to call old scanline
    callJavascriptIntCallback(tic, row, data, "scanline");
}

static void callJavascriptBorder(tic_mem* tic, s32 row, void* data)
{
    callJavascriptIntCallback(tic, row, data, BDR_FN);
}

static void callJavascriptMenu(tic_mem* tic, s32 index, void* data)
{
    callJavascriptIntCallback(tic, index, data, MENU_FN);
}

static void callJavascriptBoot(tic_mem* tic)
{
    tic_core* core = (tic_core*)tic;
    JSContext* ctx = core->currentVM;

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue func = JS_GetPropertyStr(ctx, global, BOOT_FN);

    if(JS_IsFunction(ctx, func))
    {
        callFunc(ctx, func, global);
    }

    JS_FreeValue(ctx, func);

#if defined(BUILD_RENDER_CACHE)
    JSValue scn_func = JS_GetPropertyStr(ctx, global, SCN_FN);
    bool has_scn = JS_IsFunction(ctx, scn_func);
    JS_FreeValue(ctx, scn_func);

    if(!has_scn)
    {
        JSValue scanline_func = JS_GetPropertyStr(ctx, global, "scanline");
        has_scn = JS_IsFunction(ctx, scanline_func);
        JS_FreeValue(ctx, scanline_func);
    }

    JSValue bdr_func = JS_GetPropertyStr(ctx, global, BDR_FN);
    bool has_bdr = JS_IsFunction(ctx, bdr_func);
    JS_FreeValue(ctx, bdr_func);
#endif

    JS_FreeValue(ctx, global);

#if defined(BUILD_RENDER_CACHE)
    core->state.has_scn = has_scn;
    core->state.has_bdr = has_bdr;
#endif
}

static const char* const JsKeywords[] =
    {
        "await", "break", "case", "catch", "class", "const", "continue", "debugger",
        "default", "delete", "do", "else", "enum", "export", "extends", "false",
        "finally", "for", "function", "if", "implements", "import", "in", "instanceof",
        "interface", "let", "new", "null", "package", "private", "protected",
        "public", "return", "super", "switch", "static", "this", "throw", "try",
        "true", "typeof", "var", "void", "while", "with", "yield", "of"};

static inline bool isalnum_(char c)
{
    return isalnum((u8)c) || c == '_';
}

static const tic_outline_item* getJsOutline(const char* code, s32* size)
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

static void evalJs(tic_mem* tic, const char* code)
{
    tic_core* core = (tic_core*)tic;
    JSContext* ctx = core->currentVM;

    // Nothing has been run yet, so there is no context to evaluate against
    // and nowhere to report to either: core->data is assigned in
    // tic_core_tick, and the error report below reaches through it. Reporting
    // the absence of a context is what used to crash here.
    if(!ctx) return;

    JSValue ret = JS_Eval(ctx, code, strlen(code), "<eval>", JS_EVAL_TYPE_GLOBAL);

    if(JS_IsException(ret))
        js_std_dump_error(ctx);
    else
        JS_FreeValue(ctx, ret);
}

#if defined(TIC_TS)

// ts.c compiles this file a second time as the "ts" language: TypeScript is
// JavaScript once Sucrase takes the types out, so everything above runs it.

#include "ts2js.h"

// The transpiler runs in a QuickJS context of its own, made for one call and
// thrown away, so nothing of it reaches the cart's. Sucrase keeps every line
// where it was: an error in the output names the cart's line. A syntax error
// goes to the console and gives NULL. Free the result with free().
static char* transpile(tic_core* core, const char* code)
{
    JSRuntime* rt = JS_NewRuntime();
    JSContext* ctx = JS_NewContext(rt);
    JS_SetContextOpaque(ctx, core);
    char* out = NULL;

    JSValue lib = JS_Eval(ctx, TsCompiler, sizeof TsCompiler - 1, "ts2js", JS_EVAL_TYPE_GLOBAL);

    if(JS_IsException(lib))
        js_std_dump_error(ctx);
    else
    {
        JSValue global = JS_GetGlobalObject(ctx);
        JSValue func = JS_GetPropertyStr(ctx, global, "__ts2js");
        JSValue arg = JS_NewString(ctx, code);
        JSValue ret = JS_Call(ctx, func, global, 1, (JSValueConst*)&arg);

        if(JS_IsException(ret))
            js_std_dump_error(ctx);
        else
        {
            const char* text = JS_ToCString(ctx, ret);

            if(text)
                out = strdup(text);

            JS_FreeCString(ctx, text);
        }

        JS_FreeValue(ctx, ret);
        JS_FreeValue(ctx, arg);
        JS_FreeValue(ctx, func);
        JS_FreeValue(ctx, global);
    }

    JS_FreeValue(ctx, lib);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);

    return out;
}

static bool initTypescript(tic_mem* tic, const char* code)
{
    closeJavascript(tic);

    char* js = transpile((tic_core*)tic, code);
    const bool done = js && initJavascript(tic, js);

    free(js);
    return done;
}

static void evalTypescript(tic_mem* tic, const char* code)
{
    if(!((tic_core*)tic)->currentVM)
        return;

    char* js = transpile((tic_core*)tic, code);

    if(js)
        evalJs(tic, js);

    free(js);
}

// A runtime error has the JavaScript stack, on the cart's lines; a syntax
// error is Sucrase's, which ends its first line with "(line:column)".
static s32 tsErrorLine(tic_mem* memory, const char* text)
{
    const s32 line = jsErrorLine(memory, text);

    if(line)
        return line;

    const char* end = strchr(text, '\n');

    if(!end)
        end = text + strlen(text);

    const char* open = end;

    while(open > text && *open != '(')
        open--;

    s32 value = 0;
    const char* num = open + 1;

    if(*open != '(' || !isdigit((u8)*num))
        return 0;

    while(num < end && isdigit((u8)*num))
        value = value * 10 + (*num++ - '0');

    return num < end && *num == ':' ? value : 0;
}

#endif

#if defined(TIC_TS)

static const char* const TsKeywords[] =
    {
        "abstract", "any", "as", "asserts", "async", "await", "boolean", "break",
        "case", "catch", "class", "const", "continue", "debugger", "declare",
        "default", "delete", "do", "else", "enum", "export", "extends", "false",
        "finally", "for", "function", "if", "implements", "import", "in", "infer",
        "instanceof", "interface", "is", "keyof", "let", "never", "new", "null",
        "number", "of", "package", "private", "protected", "public", "readonly",
        "return", "satisfies", "static", "string", "super", "switch", "this",
        "throw", "true", "try", "type", "typeof", "undefined", "unknown", "var",
        "void", "while", "with", "yield"};

static const u8 DemoRom[] =
    {
#include "../build/assets/tsdemo.tic.dat"
};

static const u8 MarkRom[] =
    {
#include "../build/assets/tsmark.tic.dat"
};

#define JS_SCRIPT       Ts
#define JS_SCRIPT_ID    24
#define JS_SCRIPT_NAME  "ts"
#define JS_EXTENSION    ".ts"
#define JS_INIT         initTypescript
#define JS_EVAL         evalTypescript
#define JS_ERROR_LINE   tsErrorLine
#define JS_KEYWORDS     TsKeywords
#define JS_MARK_NAME    "tsmark.tic"
#define JS_RUNTIME_NAME TIC_RUNTIME_VERSION_TS

#else

static const u8 DemoRom[] =
    {
#include "../build/assets/jsdemo.tic.dat"
};

static const u8 MarkRom[] =
    {
#include "../build/assets/jsmark.tic.dat"
};

#define JS_SCRIPT       Js
#define JS_SCRIPT_ID    12
#define JS_SCRIPT_NAME  "js"
#define JS_EXTENSION    ".js"
#define JS_INIT         initJavascript
#define JS_EVAL         evalJs
#define JS_ERROR_LINE   jsErrorLine
#define JS_KEYWORDS     JsKeywords
#define JS_MARK_NAME    "jsmark.tic"
#define JS_RUNTIME_NAME TIC_RUNTIME_VERSION_JS

#endif

TIC_EXPORT const tic_script EXPORT_SCRIPT(JS_SCRIPT) =
    {
        .id = JS_SCRIPT_ID,
        .name = JS_SCRIPT_NAME,
        .fileExtension = JS_EXTENSION,
        .projectComment = "//",
        {
            .init = JS_INIT,
            .close = closeJavascript,
            .tick = callJavascriptTick,
            .boot = callJavascriptBoot,
            .callback =
                {
                    .scanline = callJavascriptScanline,
                    .border = callJavascriptBorder,
                    .menu = callJavascriptMenu,
                },
        },

        .call = callJavascript,
        .getOutline = getJsOutline,
        .eval = JS_EVAL,
        .errorLine = JS_ERROR_LINE,

        .blockCommentStart = "/*",
        .blockCommentEnd = "*/",
        .blockCommentStart2 = "<!--",
        .blockCommentEnd2 = "-->",
        .blockStringStart = NULL,
        .blockStringEnd = NULL,
        .singleComment = "//",
        .blockEnd = "}",

        .keywords = JS_KEYWORDS,
        .keywordsCount = COUNT_OF(JS_KEYWORDS),

        .demo = {DemoRom, sizeof DemoRom, NULL},
        .mark = {MarkRom, sizeof MarkRom, JS_MARK_NAME},
};

#if !defined(TIC_RUNTIME_STATIC)

#include "../../build/runtime_versions.h"
TIC_EXPORT const char* SCRIPT_RUNTIME_VERSION = JS_RUNTIME_NAME;

#endif