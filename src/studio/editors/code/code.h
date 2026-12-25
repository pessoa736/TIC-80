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
#include "studio/anim.h"
#include "studio/cartfiles.h"
#include "studio/clipboard.h"
#include "studio/keyboard.h"
#include "studio/layout.h"
#include "studio/mouse.h"
#include "studio/vimode.h"
#include "picker.h"
#include "suggest.h"
#include "../../typecheck.h"
#include "../../lsp.h"
#include "text.h"

typedef struct Code Code;
struct tic_script;

// The editor's own view toggles: what the bar's items and the Alt+F/S keys
// switch, kept in the config by the host.
typedef enum
{
    CODE_VIEW_FONT,
    CODE_VIEW_SHADOW,
    CODE_VIEW_LINE_NUMBERS,
    CODE_VIEW_SIDEBAR,
    CODE_VIEW_STATUSBAR,

} CodeViewToggle;

// The colours the editor draws with, in the theme's order.
typedef struct
{
#define CODE_COLOR_DEF(VAR) u8 VAR;
    CODE_COLORS_LIST(CODE_COLOR_DEF)
#undef CODE_COLOR_DEF

    u8 select;
    u8 cursor;
    bool altCaret;

} CodeTheme;

// The language and the editing options the editor is reading this frame.
typedef struct
{
    const struct tic_script* script;
    s32 tabSize;
    bool spacesForTab;
    bool structuredEdit;
    bool autoDelimiters;
    bool matchDelimiters;
    bool vi;
    bool emacs;

    // The view toggles the menubar's EDITOR menu and the editor's shortcuts
    // share; the host persists them in the config.
    bool altFont;
    bool shadowText;
    bool lineNumbers;
    bool sidebar;
    bool statusbar;
    bool minimap;

    // The box of names under the caret while typing.
    bool suggest;

    // The type checker: on, and the typescript.js it runs, NULL where there is none.
    bool check;
    const char* compiler;

    // The language server that checks Lua, NULL where there is none.
    const char* luals;

    // One file of the cart at a time (the cart screen picks it), or the whole
    // code with its "@@@ file:" lines.
    bool singleFile;

} CodeOptions;

// PRO's bytebattle, as the status bar and the caret colour see it.
typedef struct
{
    struct
    {
        s32 lower;
        s32 current;

    } limit;

    struct
    {
        bool hidetime;
        s32 left;

    } battle;

} CodeBattle;

// What the host gives the editor once: the machine, the pointer states, the
// tiles the icons come from, the shared vi mode and the actions only the
// studio can do.
typedef struct
{
    void* host;
    tic_mem* tic;
    MouseState* mouse;
    const tic_tiles* tiles;

    ViMode (*getViMode)(void* host);
    void (*setViMode)(void* host, ViMode mode);
    void (*runGame)(void* host);
    void (*saveProject)(void* host);
    void (*viewToggle)(void* host, CodeViewToggle option);
    void (*tooltip)(void* host, const char* text);

} CodeDeps;

// The frame: the bar's flags, the clipboard gesture, and the values the menubar
// may change while the editor is open. The host refreshes it every tick.
typedef struct
{
    struct
    {
        bool captured;
        bool escaped;
        bool pointerOwned;
        ClipboardEvent clipboard;

    } frame;

    CodeOptions options;
    CodeTheme theme;
    s32 editorTop;
    const CodeBattle* battle;

} CodeView;

struct Code
{
    CodeDeps deps;
    tic_mem* tic;
    const CodeView* view;

    Text text;

    bool justSwitched;

    struct
    {
        char* mouseDownPosition;
        s32 delay;
    } cursor;

    struct
    {
        s32 x;
        s32 y;

        tic_point start;

        bool active;

    } scroll;

    struct
    {
        char line[STUDIO_TEXT_BUFFER_WIDTH + 3 * sizeof "-2147483648"];
        char size[STUDIO_TEXT_BUFFER_WIDTH];
        tic_color color;
        int lineCount;
    } status;

    u32 tickCounter;

    enum
    {
        TEXT_FIND_MODE,
        TEXT_GOTO_MODE,
        TEXT_BOOKMARK_MODE,
        TEXT_OUTLINE_MODE,
        TEXT_REPLACE_MODE,
        TEXT_EDIT_MODE,
    } mode;

    struct
    {
        char text[STUDIO_TEXT_BUFFER_WIDTH - sizeof "FIND:"];
        char* offset;

        char* prevPos;
        char* prevSel;
    } popup;

    struct
    {
        s32 line;
    } jump;

    struct
    {
        tic_outline_item* items;

        s32 size;
        s32 index;
        s32 scroll;
    } sidebar;

    // The file the editor holds while CodeOptions.singleFile is on: its text
    // lives in buf and goes back into the cart's code after every tick.
    struct
    {
        bool on;
        char* buf;                 // a tic_code, as the text model needs
        char name[CARTFILES_NAME]; // the cart's name for it
        s32 firstLine;             // the cart's line its text starts on
        s32 index;                 // its place in the cart, main is 0
        s32 count;                 // the cart's files
        s32 total;                 // the bytes of the whole code
        u64 hash;                  // the open file's text in the cart at the last sync
    } file;

    const char* matchedDelim;
    s32 errorLine; // the last positioned error line, -1 for none
    bool altFont;
    bool shadowText;
    bool lineNumbers;
    bool showGutter;
    bool showStatusbar;
    bool showMinimap;
    bool viewSynced;

    Picker picker;

    // The suggestion box: names for the word before the caret.
    struct
    {
        Suggest model;
        bool open;
        bool built;      // the index has been read once
        bool member;     // the word follows a dot
        bool force;      // opened by hand, with no letters typed yet
        s32 selected;
        s32 scroll;
        s32 wordStart;   // where the word begins, from the start of the text
        s32 dismissed;   // the word ESC closed the box on, or -1
        u32 builtTick;   // the tick the index was last read on
        tic_point caret; // where the caret was drawn
        tic_rect rect;   // where the box was drawn

    } suggest;

    // The checker: the TypeScript compiler for a TypeScript cart, a language
    // server for a Lua one, over the cart's files, on a thread of its own. The
    // editor hands the files over after a pause in the typing and looks now
    // and then for the answer. Only one of the two is there at a time.
    struct
    {
        Typeck* tc;
        Lsp* ls;
        char path[TYPECK_PATH]; // the compiler or server the checker was made for
        u32 hash;               // of the text last looked at
        u32 sent;               // of the text last handed over
        u32 changedTick;        // when the text last changed
        u32 generation;         // of the answer held
        u32 minGeneration;      // the answers from this one on are this cart's
        bool shown;             // there is an answer for the open file
        char name[TYPECK_FILE]; // the open file's name in the request
        TypeckResult result;

    } check;

    struct
    {
        s32 pressScroll;
        bool dragging;

    } minimap;

    struct
    {
        s32 pos;
        s32 sidebar;
        s32 minimap;
        s32 gutter;
        s32 statusbar;

        Movie* movie;
        Movie* minimapMovie;
        Movie* gutterMovie;
        Movie* statusbarMovie;

        Movie idle;
        Movie show;
        Movie hide;
        Movie minimapSlide;
        Movie gutterSlide;
        Movie statusbarSlide;

    } anim;

    void (*escape)(Code*);
    void (*update)(Code*);
};

extern const ClipboardOps CodeClipboard;

void initCode(Code*, const CodeDeps* deps);
void code_set_view(Code*, const CodeView* view);
void code_tick(Code* code);
void code_just_switched(Code* code);
void freeCode(Code*);
void codeGetPos(Code*, s32* x, s32* y);
void codeSetPos(Code*, s32 x, s32 y);
void codeGotoLine(Code*, s32 line);
void codeSetErrorLine(Code*, s32 line);

// The cart's file the editor shows: in one-file mode it opens it, with the
// whole code it moves the caret to its first line. False when the cart has no
// file by that name.
bool codeOpenFile(Code*, const char* name);
// The open file's name, or NULL with the whole code shown.
const char* codeOpenFileName(Code*);
// The open file into the cart's code now, a file line under the caret too.
void codeFlush(Code*);
// Someone else changed the cart's code: the whole code shown starts over on
// it (one file follows on its own).
void codeCartChanged(Code*);

void codeFind(Code*);
void codeGoto(Code*);
void codeBookmarks(Code*);
void codeOutline(Code*);
void codePicker(Code*);
void codePickerHide(Code*);
bool codePickerEscape(Code*);

// ESC closes the suggestion box before the studio's own escape sends the key on.
bool codeSuggestEscape(Code*);

// The type checker's problem on this line (0 based) of the open file, or NULL.
const TypeckProblem* codeCheckProblem(const Code* code, s32 line);

void trimWhitespace(Code*);
