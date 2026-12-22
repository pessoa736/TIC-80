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

#include "api.h"
#include "tools.h"
#include "script.h"

#define CLOCKRATE             (255 << 13)
#define TIC_DEFAULT_COLOR     15
#define TIC_SOUND_RINGBUF_LEN 12 // in worst case, this induces ~ 12 tick delay i.e. 200 ms

typedef struct
{
    s32 time;  /* clock time of next delta */
    s32 phase; /* position within waveform */
    s32 amp;   /* current amplitude in delta buffer */
} tic_sound_register_data;

typedef struct
{
    s32 tick;
    tic_sfx_pos* pos;
    s32 index;
    s32 note;
    struct
    {
        u8 left : 4;
        u8 right : 4;
    } volume;
    s8 speed : SFX_SPEED_BITS;
    s32 duration;
} tic_channel_data;

typedef struct
{
    struct
    {
        s32 tick;
        u8 note1 : 4;
        u8 note2 : 4;
    } chord;

    struct
    {
        s32 tick;
        u8 period : 4;
        u8 depth : 4;
    } vibrato;

    struct
    {
        s32 tick;
        u8 note;
        s32 duration;
    } slide;

    struct
    {
        s32 value;
    } finepitch;

    struct
    {
        const tic_track_row* row;
        s32 ticks;
    } delay;

} tic_command_data;

typedef struct
{
    bool active;
    s32 frame;
    s32 beat;
} tic_jump_command;

typedef struct
{

    struct
    {
        tic80_gamepads previous;
        tic80_gamepads now;

        u32 holds[sizeof(tic80_gamepads) * BITS_IN_BYTE];
    } gamepads;

    struct
    {
        tic80_keyboard previous;
        tic80_keyboard now;

        u32 holds[tic_keys_count];
    } keyboard;

    struct
    {
        struct sound_register_data
        {
            tic_sound_register_data data[TIC_SOUND_CHANNELS];
            tic_sound_register_data pcm;
        } left, right;
    } registers;

    struct sound_ring_buf
    {
        tic_sound_register registers[TIC_SOUND_CHANNELS];
        tic_stereo_volume stereo;
        tic_pcm pcm;
    } sound_ringbuf[TIC_SOUND_RINGBUF_LEN];

    u32 sound_ringbuf_head;
    u32 sound_ringbuf_tail;

    struct
    {
        tic_channel_data channels[TIC_SOUND_CHANNELS];
    } sfx;

    struct
    {
        s32 ticks;
        tic_channel_data channels[TIC_SOUND_CHANNELS];
        tic_command_data commands[TIC_SOUND_CHANNELS];
        tic_sfx_pos sfxpos[TIC_SOUND_CHANNELS];
        tic_jump_command jump;
        s32 tempo;
        s32 speed;
    } music;

    tic_tick tick;
    tic_blit_callback callback;

    u32 synced;

    struct
    {
        s32 id;
        tic_vram mem;
    } vbank;

    struct ClipRect
    {
        s32 l, t, r, b;
    } clip;

#if defined(BUILD_RENDER_CACHE)
    bool has_scn;
    bool has_bdr;
#endif
    bool initialized;
    bool failed;
} tic_core_state_data;

#if defined(BUILD_RENDER_CACHE)
struct tic_draw_cache;
#endif

typedef struct
{
    s32 offset; // in the vVPU RAM, of its first float
    s32 count;
    s32 dim;
} tic_vpu_batch;

// Whether src broadcasts into dst: each of its sizes is dst's or 1.
static inline bool tic_vpu_fits(const tic_vpu_batch* dst, const tic_vpu_batch* src)
{
    return (src->count == dst->count || src->count == 1) && (src->dim == dst->dim || src->dim == 1);
}

typedef enum
{
    TIC_VPU_ADD,
    TIC_VPU_SUB,
    TIC_VPU_MUL,
    TIC_VPU_DIV,
    TIC_VPU_MIN,
    TIC_VPU_MAX,
} tic_vpu_op;

// What tic_vpu_run does: dst = a op b, dst = a op k, and the rest by name.
typedef enum
{
    TIC_VPU_DO_OP,
    TIC_VPU_DO_OPK,
    TIC_VPU_DO_MADD,
    TIC_VPU_DO_LERP,
    TIC_VPU_DO_WRAP,
    TIC_VPU_DO_CLAMP,
    TIC_VPU_DO_FLOOR,
    TIC_VPU_DO_NORMALIZE,
    TIC_VPU_DO_LENGTH,
    TIC_VPU_DO_DOT,
    TIC_VPU_DO_DISTANCE,
    TIC_VPU_DO_CROSS,
    TIC_VPU_DO_MATMUL,
} tic_vpu_do;

// How a vVPU command went: its STATUS register.
typedef enum
{
    TIC_VPU_OK,
    TIC_VPU_NO_BATCH,
    TIC_VPU_SHAPES,
    TIC_VPU_FULL,
    TIC_VPU_INDEX,
    TIC_VPU_UNKNOWN,
} tic_vpu_status;

struct tic_core;

// The vVPU's operations (vpu.h) for the bindings, which reach the core
// through this table, as through api and files, never by linking against it.
typedef struct tic_vpu_api
{
    bool (*alloc)(struct tic_core* core, s32 count, s32 dim, tic_vpu_batch* batch);
    bool (*at)(struct tic_core* core, s32 offset, tic_vpu_batch* batch);
    tic_vpu_status (*run)(struct tic_core* core, tic_vpu_do what, s32 op, s32 dst, s32 a, s32 b, float k);
    void (*free)(struct tic_core* core, const tic_vpu_batch* batch);
    float* (*data)(struct tic_core* core, const tic_vpu_batch* batch);
    void (*op2)(struct tic_core* core, tic_vpu_op op, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b);
    void (*opk)(struct tic_core* core, tic_vpu_op op, const tic_vpu_batch* dst, const tic_vpu_batch* a, float k);
    void (*neg)(struct tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a);
    void (*floor)(struct tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a);
    void (*madd)(struct tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* src, float k);
    void (*lerp)(struct tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* to, float t);
    void (*wrap)(struct tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* size);
    void (*clamp)(struct tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* lo, const tic_vpu_batch* hi);
    void (*dot)(struct tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b);
    void (*length)(struct tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a);
    void (*distance)(struct tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b);
    void (*normalize)(struct tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a);
    void (*cross)(struct tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b);
    void (*matmul)(struct tic_core* core, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* m);
} tic_vpu_api;

// A cart holds up to TIC_CART_FILES files (script.h, tic_script_file_line),
// as many as the cart screen makes (studio/cartfiles.h).
enum
{
    TIC_CART_FILES = 64,
    TIC_CART_FILE_NAME = 48,
    TIC_CALL_ARGS = 16,
};

typedef struct
{
    char name[TIC_CART_FILE_NAME];     // without the extension
    char fileName[TIC_CART_FILE_NAME]; // with it, as io.open names it
    const tic_script* script;          // NULL for a data file
    char* code;                        // behind as many line breaks as come before it in the cart
    s32 lines;                         // those line breaks
} tic_cart_file;

typedef struct tic_core
{
    tic_mem memory; // it should be first
#if defined(BUILD_RENDER_CACHE)
    struct tic_draw_cache* draw_cache;
#endif
    tic80_pixel_color_format screen_format;

    // Byte-pair caches for the screen composition.
    u64 blit_pairs[2][TIC_PALETTE_SIZE * TIC_PALETTE_SIZE];

    void* currentVM;
    const tic_script* currentScript;

    // The files of the running cart and one VM per language they use; the
    // main file's VM is currentVM between calls (vms.c).
    struct tic_vms* vms;

    // The old console's clock, for a cart with a "clock: 3.58" line: the
    // cycles a frame may use (0 runs free), what this one used, and what the
    // frames before used beyond theirs, which the next ones pay by skipping
    // their TIC (core.c, tic_core_clock_*).
    struct
    {
        u64 budget;
        u64 used;
        u64 owed;
        u64 skipped; // TICs skipped since the cart started

        // the vVPU's, at 10.7 MHz when the vCPU is at 3.58 (vpu.h)
        u64 vpuBudget;
        u64 vpuUsed;
    } clock;

    // The vVPU's own 64 KB (vpu.h), in words for the floats' alignment.
    struct
    {
        u32 ram[0x10000 / 4];
        tic_vpu_api api;
    } vpu;

    struct
    {
        struct blip_t* left;
        struct blip_t* right;
    } blip;

    s32 samplerate;
    tic_tick_data* data;
    // The host's full key state when it has one; NULL means the four keys in RAM.
    const bool* keyboard_state;
    tic_core_state_data state;
    u32 resets;

#if defined(BUILD_RENDER_CACHE)
    struct
    {
        tic_vram vbank0;
        tic_vram vbank1;
        tic80_pixel_color_format format;
        bool valid;
    } saved_vram;

    bool screen_dirty;
#endif

    struct
    {
        tic_core_state_data state;
        tic_ram ram;
        u8 input;

        struct
        {
            u64 start;
            u64 paused;
        } time;
    } pause;

    struct
    {
#define API_FUNC_DEF(name, _, __, ___, ____, _____, ret, ...) ret (*name)(__VA_ARGS__);
        TIC_API_LIST(API_FUNC_DEF)
#undef API_FUNC_DEF

#if defined BUILD_DEPRECATED
        void (*textri)(tic_mem* tic, float x1, float y1, float x2, float y2, float x3, float y3, float u1, float v1, float u2, float v2, float u3, float v3, bool use_map, u8* colors, s32 count);
#endif
    } api;

    // The cart's other files, for the bindings: they reach the core through
    // this table, as through api, never by linking against it (core/vms.c).
    struct
    {
        const tic_cart_file* (*find)(tic_mem* memory, const char* name);
        const tic_cart_file* (*require)(tic_mem* memory, const char* name);
        bool (*call)(tic_mem* memory, const tic_cart_file* file, const char* func, const tic_value* args, s32 argc, tic_value* ret);
        const char* (*keep)(tic_mem* memory, const char* string);
        // the text of a file, by its name with the extension: NULL for none
        const char* (*read)(tic_mem* memory, const char* fileName, s32* size);
        bool (*library)(tic_mem* memory);
    } files;

} tic_core;

// The files of a cart joined into one script an official TIC-80 can run:
// malloc'd, NULL when there is one file only or when they cannot be joined,
// and then reason says why (NULL for one file).
char* tic_core_flatten(const char* code, const tic_script* main, const char** reason);

bool tic_core_vms_init(tic_core* core, const char* code, const tic_script* script);
void tic_core_vms_close(tic_core* core);

// The file of the cart with that name, NULL for the main one or none.
const tic_cart_file* tic_core_find_file(tic_mem* memory, const char* name);

// The clock of old consoles: the vCPU of the Super Nintendo, 3.58 MHz.
#define TIC_CLOCK_DEFAULT "3.58"

// The cycles a frame has at a clock in MHz, 0 for no clock (none, not a
// number, or not from 0.01 to 1000).
u64 tic_core_clock_budget(const char* mhz);

// The language counts cycles for the clock: the Lua family, JS and
// TypeScript, for now.
bool tic_core_clock_counted(const tic_script* script);

// The text of any file of the running cart, the main one too ("main.lua"),
// by its name with the extension; NULL when there is none. It lives as long
// as the cart runs.
const char* tic_core_read_file(tic_mem* memory, const char* fileName, s32* size);

// Starts the VM of a file in another language than the caller's, once, and
// runs the file in it. NULL when it cannot.
const tic_cart_file* tic_core_require(tic_mem* memory, const char* name);

// Calls a global function of a required file, in its VM.
bool tic_core_call(tic_mem* memory, const tic_cart_file* file, const char* func, const tic_value* args, s32 argc, tic_value* ret);

// Keeps a copy of a string a call returns, until the next call returns: a
// binding gives its own string back right after.
const char* tic_core_keep_string(tic_mem* memory, const char* string);

// True while a VM starts for a file another one requires: a library, with no
// TIC of its own.
bool tic_core_starting_library(tic_mem* memory);

void tic_core_tick_io(tic_mem* memory);
void tic_core_set_keyboard_state(tic_mem* memory, const bool* keys);
void tic_core_sound_tick_start(tic_mem* memory);
void tic_core_sound_tick_end(tic_mem* memory);

#if defined(BUILD_DEPRECATED)
// mouse cursor is the same in both modes
// for backward compatibility
// clang-format off
#define OVR_COMPAT(CORE, BANK)                                              \
    core->api.vbank(&CORE->memory, BANK),                                     \
    CORE->memory.ram->vram.vars.cursor = CORE->state.vbank.mem.vars.cursor
// clang-format on

// clang-format off
#define OVR(CORE)                                   \
    s32 MACROVAR(_bank_) = CORE->state.vbank.id;    \
    OVR_COMPAT(CORE, 1);                            \
    core->api.cls(&CORE->memory, 0);                  \
    SCOPE(OVR_COMPAT(CORE, MACROVAR(_bank_)))
// clang-format on

#endif
