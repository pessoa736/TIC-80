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

#include "code.h"
#include "find.h"
#include "fontmap.h"
#include "minimap.h"
#include "picker.h"
#include "suggest.h"
#include "vi.h"
#include "studio/ui.h"
#include "studio/icons.h"
#include "studio/keyboard.h"
#include "studio/system.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ctype.h>
#include <math.h>

#define TEXT_CURSOR_DELAY        (TIC80_FRAMERATE / 2)
#define TEXT_CURSOR_BLINK_PERIOD TIC80_FRAMERATE
#define MIN_GUTTER_WIDTH         7

// The right outline panel keeps its height when the status bar is hidden.
#define OUTLINE_HEIGHT (TIC80_HEIGHT - STUDIO_BAR_HEIGHT - STUDIO_TEXT_HEIGHT)
#define OUTLINE_ROWS   (OUTLINE_HEIGHT / STUDIO_TEXT_HEIGHT)

static s32 getCodeHeight(const Code* code)
{
    return TIC80_HEIGHT - code->view->editorTop - code->anim.statusbar;
}

static s32 getCodeTextHeight(const Code* code)
{
    return getCodeHeight(code) / STUDIO_TEXT_HEIGHT;
}
#define SIDEBAR_WIDTH (12 * TIC_FONT_WIDTH)

static bool keyPressed(Code* code, tic_key key)
{
    if(key == tic_key_escape && code->view->frame.escaped)
        return false;

    return keyboard_pressed(code->tic, key);
}

static bool enterPressed(Code* code)
{
    return keyboard_enter(code->tic, KEYBOARD_HOLD, KEYBOARD_PERIOD);
}

static char keyboardText(Code* code)
{
    return code->view->frame.captured ? '\0' : keyboard_text(code->tic);
}

static bool mousePos(Code* code, const tic_rect* rect)
{
    return !code->view->frame.pointerOwned && mouse_over(code->tic, rect);
}

static bool mouseClicked(Code* code, const tic_rect* rect, tic_mouse_btn button)
{
    return mouse_click(&code->deps.mouse[button], rect);
}

static bool mouseDblClicked(Code* code, const tic_rect* rect, tic_mouse_btn button)
{
    return mouse_dblclick(&code->deps.mouse[button], rect);
}

static bool mouseDown(Code* code, const tic_rect* rect, tic_mouse_btn button)
{
    return mouse_down(&code->deps.mouse[button], rect);
}

// A click that began outside the panel: the open popup leaves on it.
static bool mouseClickedOutside(Code* code, const tic_rect* rect)
{
    const MouseState* state = &code->deps.mouse[tic_mouse_left];

    return state->click &&
           (state->start.x < rect->x || state->start.x >= rect->x + rect->w ||
            state->start.y < rect->y || state->start.y >= rect->y + rect->h);
}

static bool viModeIs(Code* code, ViMode mode)
{
    return code->view->options.vi && code->deps.getViMode(code->deps.host) == mode;
}

#if defined(TIC80_PRO)
// The terminator needs a byte of the same array.
#define MAX_CODE (sizeof(tic_code) - 1)
#else
#define MAX_CODE TIC_BANK_SIZE
#endif

#define noop (void)0

//if pos_undo is true, we set the position to the first character
//that is different between the current source and the state (wanted undo behavior)
//otherwise we set the position to the stored location (wanted redo behavior)
//in either case if no change was detected we do not change the position
//(this occurs when there are no undo's or redo's left to apply)
tic_color getCodeColor(Code* code)
{
    const CodeBattle* bb = code->view->battle;

    if(bb)
    {
        s32 size = (s32)(strlen(code->text.src) - bb->limit.lower);

        if(size <= 0) return tic_color_light_green;

        s32 delta = (bb->limit.current - bb->limit.lower) / 2;

        if(size <= delta) return tic_color_yellow;
        if(size <= delta * 2) return tic_color_orange;
        return tic_color_red;
    }

    return tic_color_white;
}

// The gutter's width when it is out: the digits the line count needs, or the
// bookmark strip when the numbers are off.
static s32 gutterFullWidth(const Code* code)
{
    if(!code->lineNumbers)
        return MIN_GUTTER_WIDTH;

    int charCount = (int)log10(code->status.lineCount + 1) + 1;
    return MAX(1 + charCount * TIC_ALTFONT_WIDTH, MIN_GUTTER_WIDTH);
}

static void getWidths(Code* code, s32* gutterWidthOut, s32* codeWidthOut)
{
    int gutterWidth = code->anim.gutter;
    int codeWidth = TIC80_WIDTH - gutterWidth - code->anim.minimap;

    if(gutterWidthOut) *gutterWidthOut = gutterWidth;
    if(codeWidthOut) *codeWidthOut = codeWidth;
}

static inline s32 getCodeEditorWidth(Code* code)
{
    s32 width;
    getWidths(code, NULL, &width);
    return width;
}

static inline s32 getGutterWidth(Code* code)
{
    s32 width;
    getWidths(code, &width, NULL);
    return width;
}

const TypeckProblem* codeCheckProblem(const Code* code, s32 line);

// Where a line's problem is underlined: from its column across the word that
// starts there, at least one cell. Returns the problem, or NULL with no span.
static const TypeckProblem* checkSpan(const Code* code, s32 line, const char* lineBegin, s32* from, s32* to)
{
    const TypeckProblem* problem = codeCheckProblem(code, line);

    if(!problem || problem->column < 1)
        return NULL;

    const char* at = lineBegin + problem->column - 1;

    // a column past the end of the line has nothing to underline
    for(const char* p = lineBegin; p < at; p++)
        if(!*p || *p == '\n')
            return NULL;

    s32 length = 0;

    while(at[length] && at[length] != '\n' && (isalnum((u8)at[length]) || at[length] == '_'))
        length++;

    *from = problem->column - 1;
    *to = *from + (length ? length : 1);
    return problem;
}

static void drawStatus(Code* code)
{
    const s32 height = code->anim.statusbar;

    if(height <= 0)
        return;

    // The bar slides down past the bottom edge; its text goes with it.
    const s32 y = TIC80_HEIGHT - height;
    const s32 statusY = y + (STUDIO_TEXT_HEIGHT - TIC_FONT_HEIGHT);

    const CodeBattle* bb = code->view->battle;

    if(bb)
    {
        tic_api_rect(code->tic, 0, y, TIC80_WIDTH, height, getCodeColor(code));
        if(!bb->battle.hidetime)
        {
            sprintf(code->status.size, "%i/%i", (u32)strlen(code->text.src), bb->limit.current);

            char buf[sizeof "00:00" + sizeof "-2147483648"];
            s32 sec = bb->battle.left / 1000;
            sprintf(buf, "%02i:%02i", sec / 60, sec % 60);

            tic_api_print(code->tic, buf, (TIC80_WIDTH - sizeof "00:00" * TIC_FONT_WIDTH) / 2,
                          statusY, code->view->theme.BG, true, 1, false);
        }
    }
    else
    {
        tic_api_rect(code->tic, 0, y, TIC80_WIDTH, height, code->status.color);
    }

    tic_api_print(code->tic, code->status.line, 0, statusY, code->view->theme.BG, true, 1, false);

    // the problem on the caret's line, in what the bar has left
    s32 caretX, caretY;
    codeGetPos(code, &caretX, &caretY);
    const TypeckProblem* problem = codeCheckProblem(code, caretY);

    if(problem)
    {
        const s32 left = ((s32)strlen(code->status.line) + 1) * TIC_FONT_WIDTH;
        const s32 room = (TIC80_WIDTH - (s32)strlen(code->status.size) * TIC_FONT_WIDTH - left) / TIC_FONT_WIDTH - 1;

        if(room > 3)
        {
            char text[TYPECK_MESSAGE];
            snprintf(text, sizeof text, "%.*s", room, problem->message);
            tic_api_print(code->tic, text, left, statusY, problem->error ? tic_color_red : tic_color_orange, true, 1, false);
        }
    }

    tic_api_print(code->tic, code->status.size, TIC80_WIDTH - (s32)strlen(code->status.size) * TIC_FONT_WIDTH,
                  statusY, code->view->theme.BG, true, 1, false);
}

static void updateEditor(Code* code);
static void fileSync(Code* code);
static void stepFile(Code* code, s32 delta);
static s32 getVisualCursorColumn(Code* code);
static void escape(Code* code);

static void drawGutter(Code* code)
{
    if(code->anim.gutter <= 0)
        return;

    tic_mem* tic = code->tic;
    const s32 gutterWidth = getGutterWidth(code);
    const s32 gutterHeight = getCodeHeight(code);
    tic_rect rect = {0, code->view->editorTop, gutterWidth, gutterHeight};
    s32 mouseOverLine = -1;

    // draw the background rectangle
    tic_api_rect(code->tic, rect.x, rect.y, rect.w, rect.h, tic_color_grey);

    // then if the mouse is hovering over the gutter...
    if(mousePos(code, &rect))
    {
        // draw a bookmark preview
        ui_cursor(code->tic, tic_cursor_hand);
        code->deps.tooltip(code->deps.host, "BOOKMARK LINE [ctrl+f1]");
        s32 line = mouseOverLine = (tic_api_mouse(tic).y - rect.y) / STUDIO_TEXT_HEIGHT;
        ui_icon(code->tic, code->deps.tiles, tic_icon_bookmark, rect.x + gutterWidth - TIC_SPRITESIZE + 1, rect.y + line * STUDIO_TEXT_HEIGHT - 1, tic_color_dark_grey);
        // and toggle the bookmark if we clicked it
        if(code->mode == TEXT_EDIT_MODE && mouseClicked(code, &rect, tic_mouse_left))
        {
            toggleBookmark(&code->text, getPosByLine(code->text.src, line + code->scroll.y));
            updateEditor(code);
        }
    }

    // find the first character on the screen
    const char* pointer = code->text.src;
    s32 y = -code->scroll.y;
    while(y < 0)
        if(*pointer++ == '\n')
            y++;

    char buf[16] = "";
    bool somethingDrawn = false;
    s32 cursorX, cursorY;
    codeGetPos(code, &cursorX, &cursorY);

    // render all the bookmarks and line numbers
    while(*pointer && y < STUDIO_TEXT_BUFFER_HEIGHT)
    {
        const bool lineStart = pointer == code->text.src || pointer[-1] == '\n';
        const bool marked = lineStart && text_bookmark_note(&code->text, pointer, NULL) != NULL;

        if(marked)
        {
            ui_icon(code->tic, code->deps.tiles, tic_icon_bookmark, rect.x + gutterWidth - TIC_SPRITESIZE + 1, rect.y + y * STUDIO_TEXT_HEIGHT, tic_color_black);
            ui_icon(code->tic, code->deps.tiles, tic_icon_bookmark, rect.x + gutterWidth - TIC_SPRITESIZE + 1, rect.y + y * STUDIO_TEXT_HEIGHT - 1, tic_color_yellow);
            somethingDrawn = true;
        }
        else if(!somethingDrawn && code->lineNumbers && y != mouseOverLine)
        {
            s32 lineNumber = y + 1 + code->scroll.y;
            snprintf(buf, sizeof(buf), "%d", lineNumber);
            somethingDrawn = true;
            s32 offset = (s32)strlen(buf) * TIC_ALTFONT_WIDTH;
            tic_api_print(tic, buf, rect.x + gutterWidth - offset, rect.y + y * STUDIO_TEXT_HEIGHT, y + code->scroll.y == cursorY ? tic_color_white : tic_color_dark_grey, true, 1, true);
        }

        // a line with a problem: a bar at the edge of the gutter
        if(lineStart)
        {
            const TypeckProblem* problem = codeCheckProblem(code, y + code->scroll.y);

            if(problem)
                tic_api_rect(tic, rect.x, rect.y + y * STUDIO_TEXT_HEIGHT, 2, STUDIO_TEXT_HEIGHT, problem->error ? tic_color_red : tic_color_orange);
        }

        if(*pointer++ == '\n')
        {
            somethingDrawn = false;
            y++;
        }
    }
}

static inline s32 getFontWidth(Code* code)
{
    return code->altFont ? TIC_ALTFONT_WIDTH : TIC_FONT_WIDTH;
}

static inline void drawChar(tic_mem* tic, char symbol, s32 x, s32 y, u8 color, bool alt)
{
    // The editor carries glyph cells; print takes the character the cell draws.
    char text[8] = {0};
    const u32 codepoint = tic_font_codepoint((u8)symbol);

    if(codepoint)
        tic_font_utf8_encode(codepoint, text);
    else
        text[0] = '?';

    tic_api_print(tic, text, x, y, color, true, 1, alt);
}

// The font cell of the character at pos: ASCII as itself, a mapped code point
// as its slot, an unknown one as '?'. Returns the character's byte length.
static char codeCell(const char* pos, s32* length)
{
    u32 codepoint = 0;
    *length = tic_font_utf8_next(pos, 4, &codepoint);

    // The control cells now hold collection glyphs; a control character draws
    // a blank, and the tab's blanks come from drawTab.
    if(codepoint < 0x20 || codepoint == 0x7F)
        return ' ';

    if(codepoint < 0x80)
        return (char)codepoint;

    const u8 slot = tic_font_slot(codepoint);

    return slot == TIC_FONT_SLOT_NONE ? '?' : (char)slot;
}

static void drawTab(Code* code, s32 x, s32 y, s32 width, u8 color)
{
    tic_mem* tic = code->tic;

    for(s32 offset = 0; offset < width; offset += getFontWidth(code))
    {
        drawChar(tic, ' ', x, y, color, code->altFont);
        x += getFontWidth(code);
    }
}

static bool isCursorVisible(Code* code)
{
    if(viModeIs(code, VI_NORMAL))
        return true;

    return code->cursor.delay || code->tickCounter % TEXT_CURSOR_BLINK_PERIOD < TEXT_CURSOR_BLINK_PERIOD / 2;
}

static void drawCursor(Code* code, s32 x, s32 y, char symbol, bool hasSymbol)
{
    bool inverse = isCursorVisible(code);

    if(inverse)
    {
        bool alt = code->view->theme.altCaret;
        s32 width = alt ? (code->altFont ? 1 : 2) : getFontWidth(code) + 1;

        if(code->shadowText)
            tic_api_rect(code->tic, x, y, width, TIC_FONT_HEIGHT + 1, 0);

        tic_api_rect(code->tic, x - 1, y - 1, width, TIC_FONT_HEIGHT + 1, code->view->theme.cursor);

        if(hasSymbol && !alt)
            drawChar(code->tic, symbol, x, y, code->view->theme.BG, code->altFont);
    }
}

static void drawMatchedDelim(Code* code, s32 x, s32 y, char symbol, u8 color)
{
    tic_api_rectb(code->tic, x - 1, y - 1, (getFontWidth(code)) + 1, TIC_FONT_HEIGHT + 1,
                  code->view->theme.cursor);
    drawChar(code->tic, symbol, x, y, color, code->altFont);
}

static void drawErrorLine(Code* code)
{
    if(code->errorLine < 0)
        return;

    s32 gutterWidth, codeWidth;
    getWidths(code, &gutterWidth, &codeWidth);

    s32 y = code->view->editorTop + (code->errorLine - code->scroll.y) * STUDIO_TEXT_HEIGHT + STUDIO_TEXT_HEIGHT - 1;
    s32 bottom = code->view->editorTop + getCodeHeight(code);

    if(y < code->view->editorTop || y >= bottom)
        return;

    enum
    {
        Dash = 2,
        Gap = 2,
    };

    for(s32 x = gutterWidth; x < gutterWidth + codeWidth; x += Dash + Gap)
        tic_api_rect(code->tic, x, y, MIN(Dash, gutterWidth + codeWidth - x), 1, tic_color_red);
}

static void drawSuggest(Code* code);
static char* cartCode(Code* code);
static s32 listFiles(Code* code, CartFile* files);

static void drawCode(Code* code, bool withCursor)
{
    s32 gutterWidth, codeWidth;
    getWidths(code, &gutterWidth, &codeWidth);
    tic_rect rect = {gutterWidth, code->view->editorTop, codeWidth, getCodeHeight(code)};

    s32 xStart = rect.x - code->scroll.x * getFontWidth(code);
    s32 x = xStart;
    s32 y = rect.y;
    const char* pointer = code->text.src;

    u8 selectColor = code->view->theme.select;

    const u8* colors = (const u8*)&code->view->theme;
    const CodeState* syntaxPointer = code->text.state;

    // Skip lines above the viewport
    s32 skippedLines = 0;
    while(*pointer && skippedLines < code->scroll.y)
    {
        if(*pointer == '\n')
        {
            skippedLines++;
        }
        pointer++;
        syntaxPointer++;
    }

    struct
    {
        char* start;
        char* end;
    } selection =
        {
            MIN(code->text.cursor.selection, code->text.cursor.position),
            MAX(code->text.cursor.selection, code->text.cursor.position)};

    struct
    {
        s32 x;
        s32 y;
        char symbol;
        bool hasSymbol;
    } cursor = {-1, -1, 0, false};
    struct
    {
        s32 x;
        s32 y;
        char symbol;
        u8 color;
    } matchedDelim = {-1, -1, 0, 0};

    // the open file's problems, underlined where they start
    s32 lineNo = code->scroll.y;
    const char* lineBegin = pointer;
    s32 underFrom = -1, underTo = -1;
    const TypeckProblem* under = checkSpan(code, lineNo, lineBegin, &underFrom, &underTo);

    while(*pointer)
    {
        s32 length = 1;
        char symbol = codeCell(pointer, &length);
        const bool tab = *pointer == '\t';
        const bool newline = *pointer == '\n';
        s32 x_offset = getFontWidth(code);
        s32 column = (x - xStart) / getFontWidth(code);

        if(tab)
            x_offset *= getTabColumnWidth(&code->text, column);

        if(x >= -getFontWidth(code) && x < rect.x + rect.w && y >= -TIC_FONT_HEIGHT && y < TIC80_HEIGHT)
        {
            if(code->text.cursor.selection && pointer >= selection.start && pointer < selection.end)
            {
                if(code->shadowText)
                    tic_api_rect(code->tic, x, y, getFontWidth(code) + 1, TIC_FONT_HEIGHT + 1, tic_color_black);

                if(tab)
                {
                    drawTab(code, x, y, x_offset, tic_color_dark_grey);
                    tic_api_rect(code->tic, x - 1, y - 1, x_offset, TIC_FONT_HEIGHT + 1, selectColor);
                }
                else
                {
                    tic_api_rect(code->tic, x - 1, y - 1, getFontWidth(code) + 1, TIC_FONT_HEIGHT + 1, selectColor);
                    drawChar(code->tic, symbol, x, y, tic_color_dark_grey, code->altFont);
                }
            }
            else
            {
                if(code->shadowText)
                    drawChar(code->tic, tab || newline ? ' ' : symbol, x + 1, y + 1, 0, code->altFont);

                if(tab)
                    drawTab(code, x, y, x_offset, colors[syntaxPointer->syntax]);
                else
                    drawChar(code->tic, symbol, x, y, colors[syntaxPointer->syntax], code->altFont);
            }
        }

        if(under && !newline && pointer - lineBegin >= underFrom && pointer - lineBegin < underTo)
            tic_api_rect(code->tic, x, y + TIC_FONT_HEIGHT, x_offset, 1, under->error ? tic_color_red : tic_color_orange);

        if(code->text.cursor.position == pointer)
            cursor.x = x, cursor.y = y, cursor.symbol = (tab || newline) ? ' ' : symbol, cursor.hasSymbol = true;

        if(code->matchedDelim == pointer)
        {
            matchedDelim.x = x, matchedDelim.y = y, matchedDelim.symbol = symbol,
            matchedDelim.color = colors[syntaxPointer->syntax];
        }

        if(newline)
        {
            lineNo++;
            lineBegin = pointer + 1;
            under = checkSpan(code, lineNo, lineBegin, &underFrom, &underTo);

            x = xStart;
            y += STUDIO_TEXT_HEIGHT;
            if(y >= TIC80_HEIGHT)
            {
                // break early if we are below the visible screen viewport
                break;
            }
        }
        else
            x += x_offset;

        pointer += length;
        syntaxPointer += length;
    }

    drawGutter(code);
    drawErrorLine(code);

    if(code->text.cursor.position == pointer)
        cursor.x = x, cursor.y = y;

    if(withCursor && cursor.x >= gutterWidth && cursor.x < rect.x + rect.w && cursor.y >= 0)
        drawCursor(code, cursor.x, cursor.y, cursor.symbol, cursor.hasSymbol);

    if(matchedDelim.symbol)
    {
        drawMatchedDelim(code, matchedDelim.x, matchedDelim.y,
                         matchedDelim.symbol, matchedDelim.color);
    }

    code->suggest.caret = (tic_point){cursor.x, cursor.y};
    if(withCursor && code->suggest.open)
        drawSuggest(code);

    if(code->anim.minimap > 0)
    {
        MinimapView view =
            {
                .tic = code->tic,
                .text = &code->text,
                .x = TIC80_WIDTH - code->anim.minimap,
                .y = code->view->editorTop,
                .height = getCodeHeight(code),
                .scroll = code->scroll.y,
                .visible = getCodeTextHeight(code),
                .cursorColumn = getVisualCursorColumn(code),
                .cursorVisible = isCursorVisible(code),
            };

#define CODE_COLOR_DEF(VAR) view.theme.VAR = code->view->theme.VAR;
        CODE_COLORS_LIST(CODE_COLOR_DEF)
#undef CODE_COLOR_DEF

        view.theme.select = code->view->theme.select;
        view.theme.cursor = code->view->theme.cursor;

        minimap_draw(&view);
    }
}

static void getCursorPosition(Code* code, s32* x, s32* y)
{
    s32 column = 0;
    s32 line = 0;

    const char* pointer = code->text.src;

    while(*pointer && code->text.cursor.position != pointer)
    {
        if(*pointer == '\n')
        {
            column = 0;
            line++;
        }
        else
            column++;

        pointer = text_next(pointer);
    }

    if(x) *x = column;
    if(y) *y = line;
}

// The column the caret is drawn in: a tab covers the cells up to its stop, so
// the screen math counts it as the width it takes.
static s32 getVisualCursorColumn(Code* code)
{
    const char* pointer = code->text.src;
    s32 column = 0;

    while(*pointer && code->text.cursor.position != pointer)
    {
        if(*pointer == '\n')
            column = 0;
        else if(*pointer == '\t')
            column += getTabColumnWidth(&code->text, column);
        else
            column++;

        pointer = text_next(pointer);
    }

    return column;
}

// Keep the caret's column inside the text area when its width changes.
static void clampHorizontalScroll(Code* code)
{
    const s32 width = getCodeEditorWidth(code) / getFontWidth(code);
    const s32 column = getVisualCursorColumn(code);

    if(column < code->scroll.x)
        code->scroll.x = column;
    else if(column >= code->scroll.x + width)
        code->scroll.x = column - width + 1;
}

void codeGetPos(Code* code, s32* x, s32* y)
{
    getCursorPosition(code, x, y);
}

static void setCursorPosition(Code* code, s32 x, s32 y);

void codeSetPos(Code* code, s32 x, s32 y)
{
    setCursorPosition(code, x, y);
    parseSyntaxColor(&code->text);
    code->cursor.delay = 0;
}

static void removeInvalidChars(char* code)
{
    // remove \r symbol
    char* s;
    char* d;
    for(s = d = code; (*d = *s); d += (*s++ != '\r'))
        ;
}

static void updateEditor(Code* code)
{
    s32 column = 0;
    s32 line = 0;
    getCursorPosition(code, &column, &line);
    if(code->view->options.matchDelimiters)
        code->matchedDelim = findMatchedDelim(&code->text, code->text.cursor.position);

    clampHorizontalScroll(code);

    if(line < code->scroll.y)
        code->scroll.y = line;
    else if(line >= code->scroll.y + getCodeTextHeight(code))
        code->scroll.y = line - getCodeTextHeight(code) + 1;

    code->cursor.delay = TEXT_CURSOR_DELAY;

    code->status.lineCount = getLinesCount(&code->text);
    if(code->file.on)
        snprintf(code->status.line, sizeof code->status.line, "%.20s %i/%i:%i", code->file.name, line + 1, code->status.lineCount + 1, column + 1);
    else
        sprintf(code->status.line, "line %i/%i col %i", line + 1, code->status.lineCount + 1, column + 1);
    {
        // one file counts with the others: they share the code chunk
        s32 codeLen = (s32)strlen(code->text.src) + (code->file.on ? (s32)(MAX_CODE - code->text.limit) : 0);
        sprintf(code->status.size, "size %i/%i", codeLen, (s32)MAX_CODE);
        code->status.color = codeLen > (s32)MAX_CODE ? tic_color_red : tic_color_white;
    }
}

static inline bool islineend(char c)
{
    return c == '\n' || c == '\0';
}
static inline bool isdoublequote(char c)
{
    return c == '"';
}
static inline bool isopenparen_(Code* code, char c)
{
    (void)code;
    return c == '(' || c == '{' || c == '[';
}

static void updateCursorPosition(Code* code, char* position)
{
    code->text.cursor.position = position;
    updateColumn(&code->text);
    updateEditor(code);
}

static void setCursorPositionVisual(Code* code, s32 cx, s32 cy)
{
    char* line = getPosByLine(code->text.src, cy);
    updateCursorPosition(code, getVisualPosByLine(&code->text, line, cx));
}

static void setCursorPosition(Code* code, s32 cx, s32 cy)
{
    s32 x = 0;
    s32 y = 0;
    char* pointer = code->text.src;

    while(*pointer)
    {
        if(y == cy && x == cx)
        {
            updateCursorPosition(code, pointer);
            return;
        }

        if(*pointer == '\n')
        {
            if(y == cy && cx > x)
            {
                updateCursorPosition(code, pointer);
                return;
            }

            x = 0;
            y++;
        }
        else
            x++;

        pointer = text_next(pointer);
    }

    updateCursorPosition(code, pointer);
}

static void pageUp(Code* code)
{
    s32 line = 0;
    getCursorPosition(code, NULL, &line);
    setCursorPositionVisual(code, getVisualCursorColumn(code), line > getCodeTextHeight(code) ? line - getCodeTextHeight(code) : 0);
}

static void pageDown(Code* code)
{
    s32 line = 0;
    getCursorPosition(code, NULL, &line);
    s32 lines = getLinesCount(&code->text);
    setCursorPositionVisual(code, getVisualCursorColumn(code), line < lines - getCodeTextHeight(code) ? line + getCodeTextHeight(code) : lines);
}

static void halfPageUp(Code* code)
{
    s32 half = getCodeTextHeight(code) / 2;
    s32 line = 0;
    getCursorPosition(code, NULL, &line);
    setCursorPositionVisual(code, getVisualCursorColumn(code), line > half ? line - half : 0);
}
static void halfPageDown(Code* code)
{
    s32 half = getCodeTextHeight(code) / 2;
    s32 line = 0;
    getCursorPosition(code, NULL, &line);
    s32 lines = getLinesCount(&code->text);
    setCursorPositionVisual(code, getVisualCursorColumn(code), line < lines - half ? line + half : lines);
}

static void deleteChar(Code* code)
{
    text_delete_char(&code->text);
    updateEditor(code);
}
static void backspaceChar(Code* code)
{
    text_backspace_char(&code->text);
    updateEditor(code);
}
static void deleteLine(Code* code)
{
    char* linestart = code->text.cursor.position;
    char* lineend = linestart + 1;

    if(text_structured(&code->text))
    {
        if(islineend(*linestart) || islineend(*lineend))
            noop;
        else if(isopenparen_(code, *linestart))
            lineend = rightSexp(&code->text, linestart + 1) + 1;
        else if(isdoublequote(*linestart))
        {
            char* nextQuote = rightQuote(&code->text, linestart + 1);
            lineend = findLineEnd(&code->text, linestart);
            if(nextQuote < lineend)
                lineend = nextQuote + 1;
            else
                return; // skip deletion if on last " of a string
        }
        else
        {
            const char* start = code->text.src;
            const char* sexpStart = leftSexp(&code->text, linestart);
            const char* strStart = leftQuote(&code->text, linestart);
            char* sexpEnd = rightSexp(&code->text, linestart);
            char* strEnd = rightQuote(&code->text, linestart);
            const bool isInsideStr = strStart > sexpStart && strEnd < sexpEnd;
            if(isInsideStr)
                lineend = strEnd;
            else if(sexpStart != start)
                lineend = sexpEnd;
            else
                lineend = findLineEnd(&code->text, linestart);
        }
    }
    else
    {
        lineend = findLineEnd(&code->text, linestart);
    }

    const size_t linesize = lineend - linestart;
    char* clipboard = (char*)malloc(linesize + 1);
    if(clipboard)
    {
        memcpy(clipboard, linestart, linesize);
        clipboard[linesize] = '\0';
        tic_sys_clipboard_set(clipboard);
        free(clipboard);
    }

    deleteCode(&code->text, linestart, lineend);
    code->text.cursor.position = linestart;
    history(&code->text);
    parseSyntaxColor(&code->text);
    updateEditor(code);
}

static void newLine(Code* code)
{
    if(text_new_line(&code->text))
        updateEditor(code);
}
static void copyToClipboard(Code* code, bool killSelection)
{
    char* pos = code->text.cursor.position;
    char* sel = code->text.cursor.selection;

    char* start = NULL;
    size_t size = 0;

    if(sel && sel != pos)
    {
        start = MIN(sel, pos);
        size = MAX(sel, pos) - start;
    }
    else
    {
        start = getLine(&code->text);
        size = getNextLine(&code->text) - start;
    }

    char* clipboard = (char*)malloc(size + 1);

    if(clipboard)
    {
        memcpy(clipboard, start, size);
        clipboard[size] = '\0';
        tic_sys_clipboard_set(clipboard);
        free(clipboard);
    }

    if(killSelection)
        code->text.cursor.selection = NULL;
}

static void cutToClipboard(Code* code, bool killSelection)
{
    if(code->text.cursor.selection == NULL || code->text.cursor.position == code->text.cursor.selection)
    {
        code->text.cursor.position = getLine(&code->text);
        code->text.cursor.selection = getNextLine(&code->text);
    }

    copyToClipboard(code, false);
    replaceSelection(&code->text);

    if(killSelection)
        code->text.cursor.selection = NULL;

    //no call to history because it gets called in replaceSelection
}

static void copyFromClipboard(Code* code, bool killSelection)
{
    if(tic_sys_clipboard_has())
    {
        char* clipboard = tic_sys_clipboard_get();

        if(clipboard)
        {
            removeInvalidChars(clipboard);
            size_t size = strlen(clipboard);

            if(size)
            {
                replaceSelection(&code->text);

                // cut clipboard code if overall code > max code size
                {
                    size_t codeSize = strlen(code->text.src);

                    if(codeSize >= code->text.limit)
                        return;

                    if(codeSize + size > code->text.limit)
                    {
                        size = code->text.limit - codeSize;

                        // The cut keeps a whole character, not half its bytes.
                        size = (size_t)(text_snap(clipboard, clipboard + size) - clipboard);
                        clipboard[size] = '\0';
                    }
                }

                insertCode(&code->text, code->text.cursor.position, clipboard);
                code->text.cursor.position += size;

                if(killSelection)
                    code->text.cursor.selection = NULL;

                history(&code->text);
                parseSyntaxColor(&code->text);
            }

            tic_sys_clipboard_free(clipboard);
        }
    }
}

static void updateTextOptions(Code* code)
{
    const CodeOptions* options = &code->view->options;
    const struct tic_script* script = options->script;
    const bool scriptChanged = code->text.options.script != script;
    const bool tabSizeChanged = code->text.options.tabSize != options->tabSize;

    code->text.options = (TextOptions){
        .script = script,
        .tabSize = options->tabSize,
        .spacesForTab = options->spacesForTab,
        .structuredEdit = options->structuredEdit,
        .autoDelimiters = options->autoDelimiters,
    };

    // The stored column is in cells, and a cell depends on the tab size.
    if(tabSizeChanged)
        updateColumn(&code->text);

    // The language changed, or the first real view replaced the placeholder:
    // re-colour the text; the edits parse on their own.
    if(scriptChanged)
        parseSyntaxColor(&code->text);
}

// A vi insert session keeps its edits out of the history until it ends.
static bool textHistoryEnabled(void* host)
{
    Code* code = host;

    return !viModeIs(code, VI_INSERT);
}

static void update(Code* code)
{
    code->suggest.open = false;
    updateTextOptions(code);
    updateColumn(&code->text);
    updateEditor(code);
    parseSyntaxColor(&code->text);
}

static void undo(Code* code)
{
    text_undo(&code->text);

    update(code);
}

static void redo(Code* code)
{
    text_redo(&code->text);

    update(code);
}

//has no effect if pos is not a valid tab character
static void doTab(Code* code, bool shift, bool ctrl)
{
    if(text_do_tab(&code->text, shift, ctrl))
        updateEditor(code);
}
// Add a block-ending keyword or symbol, and put the cursor in the line between.
static void newLineAutoClose(Code* code)
{
    text_new_line_auto_close(&code->text);
    updateEditor(code);
}
static void setFindOrReplaceMode(Code* code)
{
    if(code->text.cursor.selection)
    {
        const char* end = MAX(code->text.cursor.position, code->text.cursor.selection);
        const char* start = MIN(code->text.cursor.position, code->text.cursor.selection);
        size_t len = end - start;

        if(len > 0 && len < sizeof code->popup.text - 1)
        {
            memset(code->popup.text, 0, sizeof code->popup.text);
            memcpy(code->popup.text, start, len);
        }
    }
}

static void setGotoMode(Code* code)
{
    code->jump.line = -1;
}

static void normalizeScroll(Code* code)
{
    if(code->scroll.x < 0) code->scroll.x = 0;
    if(code->scroll.y < 0)
        code->scroll.y = 0;
    else
    {
        s32 lines = getLinesCount(&code->text);
        if(code->scroll.y > lines) code->scroll.y = lines;
    }
}

static void recenterScroll(Code* code, bool emacsMode)
{
    s32 line = 0;
    getCursorPosition(code, NULL, &line);

    s32 desiredCol = getVisualCursorColumn(code) - getCodeEditorWidth(code) / getFontWidth(code) / 2;
    s32 desiredLine = MAX(0, line - getCodeTextHeight(code) / 2);

    if(emacsMode && code->scroll.y == desiredLine)
    {
        desiredLine = line;
    }
    else if(emacsMode && code->scroll.y == line)
    {
        desiredLine = line - getCodeTextHeight(code);
    }

    code->scroll.x = desiredCol;
    code->scroll.y = desiredLine;

    normalizeScroll(code);
}

static void centerScroll(Code* code)
{
    static const bool emacsMode = false;
    recenterScroll(code, emacsMode);
}

static void updateSidebarCode(Code* code)
{

    const tic_outline_item* item = code->sidebar.items + code->sidebar.index;

    if(code->sidebar.size && item && item->pos)
    {
        code->text.cursor.position = (char*)item->pos;
        code->text.cursor.selection = (char*)item->pos + item->size;
    }
    else
    {
        code->text.cursor.position = code->text.src;
        code->text.cursor.selection = NULL;
    }

    centerScroll(code);
    updateEditor(code);
}

static void drawFilterMatch(Code* code, s32 x, s32 y, const char* orig, s32 size, const char* filter)
{
    const char* end = orig + size;

    while(orig < end && *orig)
    {
        s32 length = 1;
        char symbol = codeCell(orig, &length);

        if(*orig == '\t' || *orig == '\n')
            symbol = ' ';

        bool match = tolower((u8)symbol) == tolower((u8)(*filter));
        u8 color = match ? tic_color_orange : tic_color_white;

        if(code->shadowText)
            drawChar(code->tic, symbol, x + 1, y + 1, tic_color_black, code->altFont);

        drawChar(code->tic, symbol, x, y, color, code->altFont);
        x += getFontWidth(code);

        if(match)
            filter++;

        orig += length;
    }
}

static void initSidebarMode(Code* code)
{
    CodeItems items;
    code_outline(&code->text, code->popup.text, &items);

    free(code->sidebar.items);
    code->sidebar.items = items.items;
    code->sidebar.size = items.size;
}

static void setBookmarkMode(Code* code)
{
    code->sidebar.index = 0;
    code->sidebar.scroll = 0;

    CodeItems items;
    code_bookmarks(&code->text, &items);

    free(code->sidebar.items);
    code->sidebar.items = items.items;
    code->sidebar.size = items.size;

    updateSidebarCode(code);
}

static void setOutlineMode(Code* code)
{
    code->sidebar.index = 0;
    code->sidebar.scroll = 0;

    initSidebarMode(code);

    updateSidebarCode(code);
}

static bool isIdle(Code* code)
{
    return code->anim.movie == &code->anim.idle;
}

static void setCodeMode(Code* code, s32 mode)
{
    if(isIdle(code) && (s32)code->mode != mode)
    {
        // The map is an edit-mode overlay; the popup and the sidebar replace it.
        picker_hide(&code->picker);

        code->anim.movie = resetMovie(&code->anim.show);

        //so that in edit mode we can refer back to the most recently
        //searched thing if we want
        if(mode != TEXT_EDIT_MODE)
            strcpy(code->popup.text, "");

        code->popup.offset = NULL;
        code->popup.prevPos = code->text.cursor.position;
        code->popup.prevSel = code->text.cursor.selection;

        switch(mode)
        {
            case TEXT_FIND_MODE: setFindOrReplaceMode(code); break;
            case TEXT_REPLACE_MODE: setFindOrReplaceMode(code); break;
            case TEXT_GOTO_MODE: setGotoMode(code); break;
            case TEXT_BOOKMARK_MODE: setBookmarkMode(code); break;
            case TEXT_OUTLINE_MODE: setOutlineMode(code); break;
            default: break;
        }

        code->mode = mode;
    }
}

void codeFind(Code* code)
{
    setCodeMode(code, TEXT_FIND_MODE);
}

void codeGoto(Code* code)
{
    setCodeMode(code, TEXT_GOTO_MODE);
}

void codeBookmarks(Code* code)
{
    setCodeMode(code, TEXT_BOOKMARK_MODE);
}

void codeOutline(Code* code)
{
    setCodeMode(code, TEXT_OUTLINE_MODE);
}

void codePicker(Code* code)
{
    if(!isIdle(code) || code->mode != TEXT_EDIT_MODE)
        return;

    picker_open(&code->picker);
    // The map opens on the face the editor is drawing with.
    code->picker.view.face = code->view->options.altFont;
    keyboard_flush_text();
}

// The studio is leaving the editor: the map goes with it.
void codePickerHide(Code* code)
{
    picker_hide(&code->picker);
}

// ESC closes the picker before the studio's own escape sends the key on.
bool codePickerEscape(Code* code)
{
    if(!picker_active(&code->picker))
        return false;

    if(code->picker.view.open)
    {
        picker_close(&code->picker);
        keyboard_flush_text();
    }

    return true;
}

// moves a cursor end past an edit of delta chars at at, so that it stays with
// its text: an insert pushes later ends on, a delete pulls the ends inside it
// back to its start
static void sexpify(Code* code)
{
    if(text_sexpify(&code->text))
        updateEditor(code);
}
static void extirpSExp(Code* code)
{
    if(text_extirp_sexp(&code->text))
        updateEditor(code);
}
static void toggleMark(Code* code)
{
    text_toggle_mark(&code->text);
    updateEditor(code);
}
static void dupLine(Code* code)
{
    if(text_duplicate_line(&code->text))
        updateEditor(code);
}
static bool goPrevBookmark(Code* code, char* ptr)
{
    const char* pos = code_bookmark_prev(&code->text, ptr);

    if(pos)
    {
        updateCursorPosition(code, (char*)pos);
        centerScroll(code);
        return true;
    }

    return false;
}

static bool goNextBookmark(Code* code, char* ptr)
{
    const char* pos = code_bookmark_next(&code->text, ptr);

    if(pos)
    {
        updateCursorPosition(code, (char*)pos);
        centerScroll(code);
        return true;
    }

    return false;
}

static bool clipboardHasNewline()
{
    bool found = false;
    if(tic_sys_clipboard_has())
    {

        //from what I can see in other usage, this should be a
        //null terminated string with the clipboard contents
        char* clipboard = tic_sys_clipboard_get();

        char* c = clipboard;
        while(*c != 0)
        {
            if(*c == '\n')
            {
                found = true;
                break;
            }

            c++;
        }

        tic_sys_clipboard_free(clipboard);
    }
    return found;
}

// The picker's insertion: the text replaces the selection, and one undo brings
// the text before it back.
static void pickerInsert(void* host, const char* text)
{
    Code* code = host;
    char* pos = code->text.cursor.position;
    char* sel = code->text.cursor.selection;
    const bool selected = sel && sel != pos;
    const s32 size = (s32)strlen(text);
    const size_t base = strlen(code->text.src) -
                        (selected ? (size_t)(MAX(sel, pos) - MIN(sel, pos)) : 0);

    if(size <= 0 || base + (size_t)size > code->text.limit)
        return;

    if(selected)
    {
        char* start = MIN(sel, pos);

        deleteCode(&code->text, start, MAX(sel, pos));
        code->text.cursor.selection = NULL;
        pos = start;
    }

    insertCodeSize(&code->text, pos, text, size);
    code->text.cursor.position = pos + size;

    history(&code->text);
    parseSyntaxColor(&code->text);
    updateColumn(&code->text);
    updateEditor(code);
}

static PickerDeps pickerDeps(Code* code)
{
    return (PickerDeps){
        .host = code,
        .insert = pickerInsert,
    };
}

// While the picker is open it owns the keys and the pointer; the editor's own
// editing stays closed.
static void processPicker(Code* code)
{
    PickerDeps deps = pickerDeps(code);
    // clang-format off
    static const tic_key Keys[] =
        {
            tic_key_left,
            tic_key_right,
            tic_key_up,
            tic_key_down,
            tic_key_tab,
            tic_key_return,
            tic_key_numpadenter,
            tic_key_escape,
        };
    // clang-format on

    for(s32 i = 0; i < COUNT_OF(Keys); i++)
        if(keyPressed(code, Keys[i]) && picker_key(&code->picker, &deps, Keys[i]))
            break;

    // A character inserted behind the map can be taken back right away.
    if(keyPressed(code, tic_key_backspace))
        backspaceChar(code);

    if(!code->picker.view.open)
    {
        keyboard_flush_text();
        return;
    }

    if(!code->view->frame.pointerOwned)
    {
        const tic_point mouse = tic_api_mouse(code->tic);

        picker_hover(&code->picker, mouse.x, mouse.y);

        if(code->deps.mouse[tic_mouse_left].click)
        {
            picker_click(&code->picker, &deps, mouse.x, mouse.y);
            // The picker owns the pointer while open: a click that closes the
            // map must not also toggle a bookmark under it.
            code->deps.mouse[tic_mouse_left].click = false;
        }

        if(!code->picker.view.open)
            keyboard_flush_text();
    }
}

// --- The suggestion box --------------------------------------------------------
//
// Names for the word before the caret: the cart's own, the language's keywords
// and the API with its parameters (suggest.c). It opens while typing a word of
// two letters or after a dot, or by hand with CTRL+SPACE; UP and DOWN choose,
// TAB or ENTER takes the choice, ESC closes it. The index is read again at most
// every few frames, so typing costs nothing.

enum
{
    SuggestRebuildTicks = 10, // a frame is 1/60 s
    SuggestMaxCols = 30,
};

static bool suggestAllowed(Code* code)
{
    return code->view->options.suggest && !code->view->options.vi && code->mode == TEXT_EDIT_MODE &&
           !picker_active(&code->picker) && code->text.options.script;
}

static void suggestClose(Code* code)
{
    code->suggest.open = false;
    code->suggest.rect = (tic_rect){0};
}

// ESC: the box goes, and stays away while the same word is typed.
bool codeSuggestEscape(Code* code)
{
    if(!code->suggest.open)
        return false;

    code->suggest.dismissed = code->suggest.wordStart;
    suggestClose(code);

    return true;
}

static bool suggestMember(Code* code, const char* start)
{
    const char* src = code->text.src;
    const char* name = code->text.options.script ? code->text.options.script->name : NULL;
    const bool lua = name && strncmp(name, "lua", 3) == 0;

    if(start <= src)
        return false;

    // what comes before the dot: a name or a closing bracket, not another dot (`..`) or a sign
    const char* op = start - 1;
    const char before = op > src ? op[-1] : '\0';
    const bool operand = isalnum_(&code->text, before) || before == ')' || before == ']' || before == '"' || before == '\'';

    if(*op == '.')
        return operand;

    if(*op == ':')
        return lua && operand;

    return *op == '>' && before == '-' && op - 1 > src && (isalnum_(&code->text, op[-2]) || op[-2] == ')' || op[-2] == ']');
}

// Looks at the word before the caret and opens, updates or closes the box.
static void suggestRefresh(Code* code, bool force)
{
    Text* text = &code->text;

    if(!suggestAllowed(code) || (text->cursor.selection && text->cursor.selection != text->cursor.position))
    {
        suggestClose(code);
        return;
    }

    const char* pos = text->cursor.position;
    const char* start = pos;

    while(start > text->src && isalnum_(text, start[-1]))
        start--;

    const s32 size = (s32)(pos - start);
    const bool member = suggestMember(code, start);
    const s32 offset = (s32)(start - text->src);

    // no names in a comment or a string, or for a number
    if((pos > text->src && (getState(text, pos - 1)->syntax == SyntaxType_COMMENT || getState(text, pos - 1)->syntax == SyntaxType_STRING)) ||
       (size > 0 && !(isalpha((u8)*start) || *start == '_')) || (!force && !member && size < SUGGEST_MIN_WORD))
    {
        suggestClose(code);
        return;
    }

    if(code->suggest.dismissed != offset)
        code->suggest.dismissed = -1;
    else if(!force)
    {
        suggestClose(code);
        return;
    }

    // the files: the open one in full, the others as they are in the cart
    SuggestSource sources[1 + CARTFILES_MAX];
    s32 count = 0;

    sources[count++] = (SuggestSource){
        .text = text->src,
        .size = (s32)strlen(text->src),
        .skipStart = offset,
        .skipEnd = offset + size,
    };

    if(code->file.on)
    {
        CartFile files[CARTFILES_MAX];
        const s32 total = listFiles(code, files);
        const char* cart = cartCode(code);

        for(s32 i = 0; i < total && count < (s32)COUNT_OF(sources); i++)
            if(i != code->file.index && files[i].script)
                sources[count++] = (SuggestSource){
                    .name = files[i].name,
                    .script = files[i].script,
                    .text = cart + files[i].start,
                    .size = files[i].end - files[i].start,
                };
    }

    // the index is read again when the text changed and a moment has passed
    if(!code->suggest.built || code->tickCounter - code->suggest.builtTick >= SuggestRebuildTicks)
    {
        suggest_index(&code->suggest.model, text->options.script, sources, count);
        code->suggest.built = true;
        code->suggest.builtTick = code->tickCounter;
    }

    suggest_query(&code->suggest.model, text->options.script, start, size, member);

    if(code->suggest.model.size == 0)
    {
        suggestClose(code);
        return;
    }

    // the same word keeps the choice; a new list starts at the top
    if(!code->suggest.open || code->suggest.wordStart != offset || code->suggest.selected >= code->suggest.model.size)
        code->suggest.selected = code->suggest.scroll = 0;

    code->suggest.open = true;
    code->suggest.member = member;
    code->suggest.force = force;
    code->suggest.wordStart = offset;
}

static void suggestMove(Code* code, s32 delta)
{
    const s32 size = code->suggest.model.size;

    if(size <= 0)
        return;

    code->suggest.selected = (code->suggest.selected + delta + size) % size;

    if(code->suggest.selected < code->suggest.scroll)
        code->suggest.scroll = code->suggest.selected;
    else if(code->suggest.selected >= code->suggest.scroll + SUGGEST_ROWS)
        code->suggest.scroll = code->suggest.selected - SUGGEST_ROWS + 1;
}

// The chosen name replaces the word, as one undo.
static void suggestAccept(Code* code)
{
    Text* text = &code->text;
    const Suggest* model = &code->suggest.model;

    if(!code->suggest.open || code->suggest.selected >= model->size)
        return;

    char* pos = text->cursor.position;
    char* start = text->src + code->suggest.wordStart;
    const char* name = model->list[code->suggest.selected].name;
    const s32 size = (s32)strlen(name);

    suggestClose(code);

    if(start > pos || start < text->src || strlen(text->src) - (size_t)(pos - start) + (size_t)size > text->limit)
        return;

    deleteCode(text, start, pos);
    insertCodeSize(text, start, name, size);
    text->cursor.position = start + size;
    text->cursor.selection = NULL;

    history(text);
    parseSyntaxColor(text);
    updateColumn(text);
    updateEditor(code);

    // the word is whole now: the box waits for the next one
    code->suggest.dismissed = code->suggest.wordStart;
}

// The keys the box owns while it is open. True when one was used.
static bool suggestKeys(Code* code)
{
    if(!suggestAllowed(code))
    {
        code->suggest.open = false;
        return false;
    }

    const bool shift = tic_api_key(code->tic, tic_key_shift);
    const bool ctrl = tic_api_key(code->tic, tic_key_ctrl);
    const bool alt = tic_api_key(code->tic, tic_key_alt);

    // by hand: CTRL+SPACE (EMACS keeps it for the mark)
    if(ctrl && !alt && !shift && !code->view->options.emacs && keyPressed(code, tic_key_space))
    {
        suggestRefresh(code, true);
        return true;
    }

    if(!code->suggest.open || ctrl || alt)
        return false;

    if(!shift && keyPressed(code, tic_key_up))
    {
        suggestMove(code, -1);
        return true;
    }

    if(!shift && keyPressed(code, tic_key_down))
    {
        suggestMove(code, 1);
        return true;
    }

    if(!shift && keyPressed(code, tic_key_tab))
    {
        suggestAccept(code);
        return true;
    }

    // ENTER takes the choice unless the word is a name already: then it is a line break
    if(!shift && !code->suggest.model.exact && enterPressed(code))
    {
        suggestAccept(code);
        return true;
    }

    return false;
}

// The pointer: a click on a row takes it, any other click closes the box.
static bool suggestMouse(Code* code)
{
    if(!code->suggest.open)
        return false;

    const tic_rect* rect = &code->suggest.rect;
    const MouseState* left = &code->deps.mouse[tic_mouse_left];

    if(mouse_over(code->tic, rect))
    {
        ui_cursor(code->tic, tic_cursor_hand);

        if(mouseClicked(code, rect, tic_mouse_left))
        {
            const tic_point mouse = tic_api_mouse(code->tic);
            const s32 row = (mouse.y - rect->y - 1) / STUDIO_TEXT_HEIGHT;
            const s32 index = code->suggest.scroll + row;

            if(row >= 0 && index < code->suggest.model.size && row < SUGGEST_ROWS)
            {
                code->suggest.selected = index;
                suggestAccept(code);
            }

            return true;
        }

        return left->down || left->click;
    }

    if(left->click || left->down)
        suggestClose(code);

    return false;
}

static void suggestText(Code* code, const char* text, s32 x, s32 y, s32 maxCols, u8 color)
{
    const s32 width = getFontWidth(code);
    const s32 length = (s32)strlen(text);

    for(s32 i = 0; i < length && i < maxCols; i++)
    {
        // a cut name ends in two dots
        const bool cut = length > maxCols && i >= maxCols - 2;

        drawChar(code->tic, cut ? '.' : text[i], x + i * width, y, color, code->altFont);
    }
}

static const char* suggestTag(SuggestKind kind)
{
    switch(kind)
    {
        case SuggestApi: return "api";
        case SuggestKeyword: return "kw";
        case SuggestType: return "type";
        case SuggestFunc: return "fn";
        default: return "var";
    }
}

static void drawSuggest(Code* code)
{
    const Suggest* model = &code->suggest.model;
    const CodeTheme* theme = &code->view->theme;
    const s32 width = getFontWidth(code);

    if(model->size <= 0)
        return;

    const s32 rows = MIN(model->size, SUGGEST_ROWS);
    const SuggestItem* chosen = &model->list[code->suggest.selected];
    const char* footer = chosen->detail ? chosen->detail : chosen->file[0] ? chosen->file
                                                                            : NULL;
    char from[SUGGEST_FILE_NAME + 8];

    if(!chosen->detail && footer)
    {
        snprintf(from, sizeof from, "in %s", footer);
        footer = from;
    }

    // the width: the longest name shown, a gap and the tag, or the footer if it is longer
    s32 cols = 0;

    for(s32 i = 0; i < rows; i++)
        cols = MAX(cols, (s32)strlen(model->list[code->suggest.scroll + i].name));

    cols = MIN(cols + 6, SuggestMaxCols);

    // the footer takes two lines at most, broken at a blank
    char lines[2][SuggestMaxCols + 1] = {{0}, {0}};
    s32 lineCount = 0;

    if(footer)
    {
        cols = MAX(cols, MIN((s32)strlen(footer), SuggestMaxCols));

        const char* rest = footer;

        while(*rest && lineCount < 2)
        {
            s32 size = (s32)strlen(rest);

            if(size > cols)
            {
                size = cols;

                for(s32 i = cols; i > cols / 2; i--)
                    if(rest[i] == ' ')
                    {
                        size = i;
                        break;
                    }
            }

            memcpy(lines[lineCount], rest, (size_t)size);
            lines[lineCount++][size] = '\0';
            rest += size;

            while(*rest == ' ')
                rest++;
        }

        // more text than two lines hold ends in two dots
        if(*rest)
            snprintf(lines[1] + MAX(0, (s32)strlen(lines[1]) - 2), 3, "..");
    }

    const s32 w = cols * width + 2;
    const s32 h = (rows + lineCount) * STUDIO_TEXT_HEIGHT + 2;

    // under the word, or above the line when there is no room below
    s32 x = code->suggest.caret.x - (s32)(code->text.cursor.position - (code->text.src + code->suggest.wordStart)) * width - 1;
    s32 y = code->suggest.caret.y + STUDIO_TEXT_HEIGHT;

    if(y + h > TIC80_HEIGHT - code->anim.statusbar)
        y = code->suggest.caret.y - h - 1;

    x = MAX(0, MIN(x, TIC80_WIDTH - w));
    y = MAX(code->view->editorTop, y);

    tic_api_rect(code->tic, x, y, w, h, theme->BG);
    tic_api_rectb(code->tic, x, y, w, h, theme->COMMENT);

    code->suggest.rect = (tic_rect){x, y, w, h};

    for(s32 i = 0; i < rows; i++)
    {
        const s32 index = code->suggest.scroll + i;
        const SuggestItem* item = &model->list[index];
        const s32 rowY = y + 1 + i * STUDIO_TEXT_HEIGHT;
        const bool selected = index == code->suggest.selected;

        if(selected)
            tic_api_rect(code->tic, x + 1, rowY - 1, w - 2, STUDIO_TEXT_HEIGHT, theme->select);

        u8 color = theme->FG;

        switch(item->kind)
        {
            case SuggestApi: color = theme->API; break;
            case SuggestKeyword: color = theme->KEYWORD; break;
            case SuggestType: color = theme->TYPE; break;
            default: break;
        }

        suggestText(code, item->name, x + 1, rowY, cols - 5, color);

        const char* tag = suggestTag(item->kind);

        suggestText(code, tag, x + 1 + (cols - (s32)strlen(tag)) * width, rowY, 5, selected ? theme->FG : theme->COMMENT);
    }

    for(s32 i = 0; i < lineCount; i++)
        suggestText(code, lines[i], x + 1, y + 1 + (rows + i) * STUDIO_TEXT_HEIGHT, cols, theme->COMMENT);
}

static void updateGotoCode(Code* code);
//pass in pointer to beginnign of word and its length
//so you can just use the word in src
// The host the vi machine runs on: the editor's own state and screen.
static ViMode viGetViMode(void* host)
{
    Code* code = host;

    return code->deps.getViMode(code->deps.host);
}

static void viSetViMode(void* host, ViMode mode)
{
    Code* code = host;

    code->deps.setViMode(code->deps.host, mode);
}

static void viSetEditorMode(void* host, CodeViEdit mode)
{
    static const s32 Modes[] =
        {
            TEXT_FIND_MODE,
            TEXT_REPLACE_MODE,
            TEXT_GOTO_MODE,
            TEXT_BOOKMARK_MODE,
            TEXT_OUTLINE_MODE,
        };

    setCodeMode(host, Modes[mode]);
}

static void viUpdateView(void* host)
{
    updateEditor(host);
}

static void viRecenter(void* host, bool emacs)
{
    recenterScroll(host, emacs);
}

static void viPage(void* host, s32 dir, bool half)
{
    Code* code = host;

    if(half)
    {
        if(dir < 0)
            halfPageUp(code);
        else
            halfPageDown(code);
    }
    else
    {
        if(dir < 0)
            pageUp(code);
        else
            pageDown(code);
    }
}

static void viGotoUpdate(void* host)
{
    updateGotoCode(host);
}

static void viRunGame(void* host)
{
    Code* code = host;

    codeFlush(code);
    code->deps.runGame(code->deps.host);
}

static void viSaveProject(void* host)
{
    Code* code = host;

    codeFlush(code);
    code->deps.saveProject(code->deps.host);
}

static void viViewToggle(void* host, bool font)
{
    Code* code = host;

    code->deps.viewToggle(code->deps.host, font ? CODE_VIEW_FONT : CODE_VIEW_SHADOW);
}

static void viClipboard(void* host, CodeViClipboard op)
{
    Code* code = host;

    switch(op)
    {
        case CODE_VI_COPY: copyToClipboard(code, false); break;
        case CODE_VI_CUT: cutToClipboard(code, false); break;
        case CODE_VI_PASTE: copyFromClipboard(code, false); break;
    }
}

static bool viClipboardNewline(void* host)
{
    (void)host;

    return clipboardHasNewline();
}

static void processKeyboard(Code* code)
{
    tic_mem* tic = code->tic;

    const bool emacsMode = code->view->options.emacs;

    // The picker's door is the same in every keybinding: ALT+C.
    if(!code->view->frame.captured && keyPressed(code, tic_key_c) && tic_api_key(tic, tic_key_alt) &&
       !keyboard_text_typed(tic))
    {
        codePicker(code);
        return;
    }

    if(suggestKeys(code))
    {
        updateEditor(code);
        return;
    }

    if(code->view->options.vi)
    {
        CodeViHost vi =
            {
                .host = code,
                .tic = code->tic,
                .captured = code->view->frame.captured,
                .escaped = code->view->frame.escaped,
                .clipboardEvent = code->view->frame.clipboard,
                .search = code->popup.text,
                .searchSize = sizeof code->popup.text,

                .getViMode = viGetViMode,
                .setViMode = viSetViMode,
                .setEditorMode = viSetEditorMode,
                .updateView = viUpdateView,
                .recenter = viRecenter,
                .page = viPage,
                .gotoUpdate = viGotoUpdate,
                .runGame = viRunGame,
                .saveProject = viSaveProject,
                .viewToggle = viViewToggle,
                .clipboard = viClipboard,
                .clipboardNewline = viClipboardNewline,
            };

        code_vi_tick(&code->text, &vi);
        return;
    }

    if(!emacsMode)
    {
        bool usedClipboard = true;
        switch(code->view->frame.clipboard)
        {
            case TIC_CLIPBOARD_CUT: cutToClipboard(code, false); break;
            case TIC_CLIPBOARD_COPY: copyToClipboard(code, false); break;
            case TIC_CLIPBOARD_PASTE: copyFromClipboard(code, false); break;
            default: usedClipboard = false; break;
        }

        if(usedClipboard)
        {
            suggestClose(code);
            updateEditor(code);
            return;
        }
    }

    bool shift = tic_api_key(tic, tic_key_shift);
    bool ctrl = tic_api_key(tic, tic_key_ctrl);
    bool alt = tic_api_key(tic, tic_key_alt);

    bool changedSelection = false;
    // clang-format off
    if(keyPressed(code, tic_key_up)
        || keyPressed(code, tic_key_down)
        || keyPressed(code, tic_key_left)
        || keyPressed(code, tic_key_right)
        || keyPressed(code, tic_key_home)
        || keyPressed(code, tic_key_end)
        || keyPressed(code, tic_key_pageup)
        || keyPressed(code, tic_key_pagedown))
    // clang-format on
    {
        changedSelection = true;
        if(!shift)
            code->text.cursor.selection = NULL;
        else if(code->text.cursor.selection == NULL)
            code->text.cursor.selection = code->text.cursor.position;
        else
            changedSelection = false;
    }

    bool usedKeybinding = true;
    bool backspaced = false;
    // The Alt branch reads the text even when no binding uses it.
    char text = '\0';

    if(code->justSwitched)
    {
        code->justSwitched = false;
        return; // Skip processing other inputs for this frame
    }

    // handle bookmarks
    if(keyPressed(code, tic_key_f1))
    {
        if(ctrl && !shift)
        {
            toggleBookmark(&code->text, getLineByPos(&code->text, code->text.cursor.position));
            updateEditor(code);
        }
        else if(shift && !ctrl)
        {
            if(!goPrevBookmark(code, getPrevLineByPos(&code->text, code->text.cursor.position)))
                goPrevBookmark(code, code->text.src + strlen(code->text.src));
        }
        else if(!ctrl && !shift)
        {
            if(!goNextBookmark(code, getNextLineByPos(&code->text, code->text.cursor.position)))
                goNextBookmark(code, code->text.src);
        }
    }
    else if(ctrl || alt)
    {
        bool ctrlHandled = false;
        if(ctrl)
        {
            ctrlHandled = true;
            if(keyPressed(code, tic_key_tab))
                doTab(code, shift, ctrl);
            else if(keyPressed(code, tic_key_a))
                emacsMode ? startLine(&code->text) : selectAll(&code->text);
            else if(keyPressed(code, tic_key_z))
                undo(code);
            else if(keyPressed(code, tic_key_y))
                emacsMode ? copyFromClipboard(code, true) : redo(code);
            else if(keyPressed(code, tic_key_w))
                emacsMode ? cutToClipboard(code, true) : noop;
            else if(keyPressed(code, tic_key_f))
                emacsMode ? rightColumn(&code->text) : setCodeMode(code, TEXT_FIND_MODE);
            else if(keyPressed(code, tic_key_g))
                emacsMode ? killSelection(&code->text) : setCodeMode(code, TEXT_GOTO_MODE);
            else if(keyPressed(code, tic_key_b))
                emacsMode ? leftColumn(&code->text) : setCodeMode(code, TEXT_BOOKMARK_MODE);
            else if(keyPressed(code, tic_key_o))
                setCodeMode(code, TEXT_OUTLINE_MODE);
            else if(keyPressed(code, tic_key_n))
                downLine(&code->text);
            else if(keyPressed(code, tic_key_p))
                upLine(&code->text);
            else if(keyPressed(code, tic_key_e))
                endLine(&code->text);
            else if(keyPressed(code, tic_key_d))
                emacsMode ? deleteChar(code) : dupLine(code);
            else if(keyPressed(code, tic_key_j))
                newLine(code);
            else if(keyPressed(code, tic_key_slash))
                emacsMode ? undo(code) : commentLine(&code->text);
            else if(keyPressed(code, tic_key_home))
                goCodeHome(&code->text);
            else if(keyPressed(code, tic_key_end))
                goCodeEnd(&code->text);
            else if(keyPressed(code, tic_key_up))
                extirpSExp(code);
            else if(keyPressed(code, tic_key_down))
                sexpify(code);
            else if(keyPressed(code, tic_key_k))
                deleteLine(code);
            else if(keyPressed(code, tic_key_pageup))
                stepFile(code, -1);
            else if(keyPressed(code, tic_key_pagedown))
                stepFile(code, 1);
            else if(keyPressed(code, tic_key_space))
                emacsMode ? toggleMark(code) : noop;
            else if(keyPressed(code, tic_key_l))
                recenterScroll(code, emacsMode);
            else if(keyPressed(code, tic_key_v))
                emacsMode ? pageDown(code) : noop;
            else if(shift && keyPressed(code, tic_key_minus))
                emacsMode ? undo(code) : noop;
            else
                ctrlHandled = false;
        }

        bool altHandled = false;
        if(alt)
        {
            text = keyboardText(code);
            char sym = text;
            altHandled = true;
            if(keyPressed(code, tic_key_p))
                pageUp(code);
            else if(keyPressed(code, tic_key_n))
                pageDown(code);
            else if(keyPressed(code, tic_key_v))
                emacsMode ? pageUp(code) : noop;
            else if(keyPressed(code, tic_key_b))
                leftWord(&code->text);
            else if(keyPressed(code, tic_key_f))
                rightWord(&code->text);
            else if(keyPressed(code, tic_key_k))
                emacsMode ? dupLine(code) : noop;
            else if(keyPressed(code, tic_key_d))
                emacsMode ? text_delete_word(&code->text) : noop;
            else if(keyPressed(code, tic_key_r))
                emacsMode ? extirpSExp(code) : noop;
            else if(keyPressed(code, tic_key_w))
                emacsMode ? copyToClipboard(code, true) : noop;
            else if(keyPressed(code, tic_key_g))
                emacsMode ? setCodeMode(code, TEXT_GOTO_MODE) : noop;
            else if(keyPressed(code, tic_key_s))
                emacsMode ? setCodeMode(code, TEXT_FIND_MODE) : noop;
            else if(shift && sym && sym == '<')
                emacsMode ? goCodeHome(&code->text) : noop;
            else if(shift && sym && sym == '>')
                emacsMode ? goCodeEnd(&code->text) : noop;
            else if(shift && sym && sym == '(')
                emacsMode ? sexpify(code) : noop;
            else if(keyPressed(code, tic_key_slash))
                emacsMode ? redo(code) : noop;
            else if(keyPressed(code, tic_key_semicolon))
                emacsMode ? commentLine(&code->text) : noop;
            else if(keyPressed(code, tic_key_l) && !ctrl)
                code->deps.viewToggle(code->deps.host, CODE_VIEW_LINE_NUMBERS);
            else
                altHandled = false;
        }

        bool ctrlAltHandled = true;
        if(keyPressed(code, tic_key_left))
            leftWord(&code->text);
        else if(keyPressed(code, tic_key_right))
            rightWord(&code->text);
        else if(keyPressed(code, tic_key_delete))
            text_delete_word(&code->text);
        else if(keyPressed(code, tic_key_backspace))
            text_backspace_word(&code->text);
        else
            ctrlAltHandled = false;

        usedKeybinding = (ctrlHandled || altHandled || ctrlAltHandled);
    }
    else
    {
        if(keyPressed(code, tic_key_up))
            upLine(&code->text);
        else if(keyPressed(code, tic_key_down))
            downLine(&code->text);
        else if(keyPressed(code, tic_key_left))
            leftColumn(&code->text);
        else if(keyPressed(code, tic_key_right))
            rightColumn(&code->text);
        else if(keyPressed(code, tic_key_home))
            goHome(&code->text);
        else if(keyPressed(code, tic_key_end))
            goEnd(&code->text);
        else if(keyPressed(code, tic_key_pageup))
            pageUp(code);
        else if(keyPressed(code, tic_key_pagedown))
            pageDown(code);
        else if(keyPressed(code, tic_key_delete))
            deleteChar(code);
        else if(keyPressed(code, tic_key_backspace))
        {
            backspaceChar(code);
            backspaced = true;
        }
        else if(enterPressed(code))
            newLine(code);
        else if(keyPressed(code, tic_key_tab))
            doTab(code, shift, ctrl);
        else
            usedKeybinding = false;
    }

    if(!usedKeybinding)
    {
        if(shift && enterPressed(code))
        {
            newLineAutoClose(code);
            usedKeybinding = true;
        }
    }

    if(changedSelection || usedKeybinding)
    {
        updateEditor(code);

        // erasing a letter updates the box; any other key puts it away
        if(backspaced)
            suggestRefresh(code, false);
        else
            suggestClose(code);
    }
    else
    {
        char sym = text ? text : keyboardText(code);
        if(sym)
        {
            inputSymbol(&code->text, sym);
            updateEditor(code);

            // a letter, a digit, `_` or a dot goes on with the word; anything else ends it
            if(isalnum_(&code->text, sym) || sym == '.' || sym == ':' || sym == '>')
                suggestRefresh(code, false);
            else
                suggestClose(code);
        }
    }
}

static void processMinimap(Code* code)
{
    if(code->anim.minimap != MINIMAP_WIDTH)
        return;

    tic_rect rect = {TIC80_WIDTH - MINIMAP_WIDTH, code->view->editorTop, MINIMAP_WIDTH, getCodeHeight(code)};
    MouseState* mouse = &code->deps.mouse[tic_mouse_left];

    if(!mouse->down)
        code->minimap.dragging = false;

    if(mousePos(code, &rect))
        ui_cursor(code->tic, tic_cursor_hand);

    if(!mouseDown(code, &rect, tic_mouse_left))
        return;

    const s32 lines = getLinesCount(&code->text) + 1;
    const s32 visible = getCodeTextHeight(code);
    const s32 y = tic_api_mouse(code->tic).y - rect.y;

    if(!code->minimap.dragging)
    {
        MinimapFrame frame = minimap_viewport(lines, rect.h, code->scroll.y, visible);
        const s32 pressY = mouse->start.y - rect.y;

        // A press inside the frame grabs it; a press outside jumps the view.
        code->minimap.dragging = pressY >= frame.y && pressY < frame.y + frame.height;
        code->minimap.pressScroll = code->scroll.y;
    }

    if(code->minimap.dragging)
        code->scroll.y = minimap_drag_scroll(code->minimap.pressScroll,
                                             tic_api_mouse(code->tic).y - mouse->start.y,
                                             lines, rect.h, visible);
    else
    {
        s32 line = minimap_line_at(y, lines, rect.h, code->scroll.y, visible);
        code->scroll.y = MAX(0, line - visible / 2);
    }

    normalizeScroll(code);
}

static void processMouse(Code* code)
{
    tic_mem* tic = code->tic;

    // a click on the suggestion box is the box's, and one anywhere else closes it
    if(suggestMouse(code))
        return;

    s32 gutterWidth, codeWidth;
    getWidths(code, &gutterWidth, &codeWidth);
    tic_rect rect = {gutterWidth, code->view->editorTop, codeWidth, getCodeHeight(code)};

    // A selection drag that started here keeps going once the pointer leaves
    // the panel — the menubar's band included — so the view can scroll past
    // its top and bottom edges.
    const bool over = mousePos(code, &rect);
    const bool selecting = mouseDown(code, &rect, tic_mouse_left);

    if(over || selecting)
    {
        bool useDrag = mouseDown(code, &rect, tic_mouse_right);
        ui_cursor(code->tic, useDrag ? tic_cursor_hand : tic_cursor_ibeam);

        if(code->scroll.active)
        {
            if(useDrag)
            {
                code->scroll.x = (code->scroll.start.x - tic_api_mouse(tic).x) / getFontWidth(code);
                code->scroll.y = (code->scroll.start.y - tic_api_mouse(tic).y) / STUDIO_TEXT_HEIGHT;

                normalizeScroll(code);
            }
            else
                code->scroll.active = false;
        }
        else
        {
            if(useDrag)
            {
                code->scroll.active = true;

                code->scroll.start.x = tic_api_mouse(tic).x + code->scroll.x * getFontWidth(code);
                code->scroll.start.y = tic_api_mouse(tic).y + code->scroll.y * STUDIO_TEXT_HEIGHT;
            }
            else
            {
                if(mouseDblClicked(code, &rect, tic_mouse_left))
                {
                    code->text.cursor.selection = leftWordPos(&code->text);
                    code->text.cursor.position = rightWordPos(&code->text);
                }
                else if(mouseDown(code, &rect, tic_mouse_left))
                {
                    s32 mx = tic_api_mouse(tic).x;
                    s32 my = tic_api_mouse(tic).y;

                    s32 x = (mx - rect.x) / getFontWidth(code);
                    s32 y = (my - rect.y) / STUDIO_TEXT_HEIGHT + code->scroll.y;

                    // Past an edge, aim one line outside the visible band so
                    // updateEditor scrolls the view toward the pointer.
                    if(my < rect.y)
                        y = code->scroll.y - 1;
                    else if(my >= rect.y + rect.h)
                        y = code->scroll.y + getCodeTextHeight(code);

                    char* position = code->text.cursor.position;
                    setCursorPositionVisual(code, x + code->scroll.x, MAX(y, 0));

                    if(tic_api_key(tic, tic_key_shift))
                    {
                        code->text.cursor.selection = code->text.cursor.position;
                        code->text.cursor.position = position;
                    }
                    else if(!code->cursor.mouseDownPosition)
                    {
                        code->text.cursor.selection = code->text.cursor.position;
                        code->cursor.mouseDownPosition = code->text.cursor.position;
                    }
                }
                else
                {
                    if(code->cursor.mouseDownPosition == code->text.cursor.position)
                        code->text.cursor.selection = NULL;

                    code->cursor.mouseDownPosition = NULL;
                }
            }
        }
    }
}

static void textEditTick(Code* code)
{
    if(picker_active(&code->picker))
    {
        picker_tick(&code->picker);

        const tic_point mouse = tic_api_mouse(code->tic);
        ui_cursor(code->tic, picker_contains(&code->picker, mouse.x, mouse.y)
                                 ? tic_cursor_hand
                                 : tic_cursor_arrow);

        if(code->picker.view.open)
            processPicker(code);
        else
            keyboard_flush_text();

        tic_api_cls(code->tic, code->view->theme.BG);

        drawCode(code, false);
        drawStatus(code);

        if(picker_active(&code->picker))
            picker_draw(&code->picker, code->tic, code->view->theme.FG,
                        code->view->theme.select);

        return;
    }

    tic_mem* tic = code->tic;

    // process scroll
    {
        tic80_input* input = &code->tic->ram->input;

        tic_point scroll = {input->mouse.scrollx, input->mouse.scrolly};

        if(tic_api_key(tic, tic_key_shift))
            scroll.x = scroll.y;

        s32* val = scroll.x ? &code->scroll.x : scroll.y ? &code->scroll.y
                                                         : NULL;

        if(val)
        {
            enum
            {
                Scroll = 3
            };
            s32 delta = scroll.x ? scroll.x : scroll.y;
            *val += delta > 0 ? -Scroll : Scroll;
            normalizeScroll(code);
        }
    }

    processKeyboard(code);
    processMouse(code);
    processMinimap(code);

    tic_api_cls(code->tic, code->view->theme.BG);

    drawCode(code, true);
    drawStatus(code);
}

// The popup's bar counts glyphs: one code point, one cell.
static s32 glyphCount(const char* text)
{
    s32 width = 0;

    for(const char* ptr = text; *ptr;)
    {
        ptr += tic_font_utf8_length(ptr);
        width++;
    }

    return width;
}

static void drawPopupBar(Code* code, const char* title)
{
    s32 pos = code->anim.pos;
    const s32 TextX = getGutterWidth(code);

    const s32 bar = code->view->editorTop;
    tic_api_rect(code->tic, 0, bar + pos, TIC80_WIDTH, TIC_FONT_HEIGHT + 1, tic_color_grey);

    s32 textY = (bar + 1) + pos;

    if(code->shadowText)
        tic_api_print(code->tic, title, TextX + 1, textY + 1, tic_color_black, true, 1, code->altFont);

    tic_api_print(code->tic, title, TextX, textY, tic_color_white, true, 1, code->altFont);

    if(code->shadowText)
        tic_api_print(code->tic, code->popup.text, TextX + (s32)strlen(title) * getFontWidth(code) + 1, textY + 1, tic_color_black, true, 1, code->altFont);

    tic_api_print(code->tic, code->popup.text, TextX + (s32)strlen(title) * getFontWidth(code), textY, tic_color_white, true, 1, code->altFont);

    drawCursor(code, TextX + (glyphCount(title) + glyphCount(code->popup.text)) * getFontWidth(code), textY, ' ', true);
}

static void updateFindCode(Code* code, const char* pos)
{
    if(pos)
    {
        code->text.cursor.position = (char*)pos;
        code->text.cursor.selection = (char*)pos + strlen(code->popup.text);

        centerScroll(code);
        updateColumn(&code->text);
        updateEditor(code);
    }
}

static void textFindTick(Code* code)
{
    if(enterPressed(code))
        setCodeMode(code, TEXT_EDIT_MODE);
    else if(keyPressed(code, tic_key_up) || keyPressed(code, tic_key_down) || keyPressed(code, tic_key_left) || keyPressed(code, tic_key_right))
    {
        if(*code->popup.text)
        {
            bool reverse = keyPressed(code, tic_key_up) || keyPressed(code, tic_key_left);
            const char* (*func)(const char*, const char*, const char*) = reverse ? code_search_up : code_search_down;
            char* from = reverse ? MIN(code->text.cursor.position, code->text.cursor.selection) : MAX(code->text.cursor.position, code->text.cursor.selection);
            const char* pos = func(code->text.src, from, code->popup.text);
            if(!pos && !reverse)
            {
                // If not found in forward search, try from the beginning
                pos = func(code->text.src, code->text.src, code->popup.text);
            }
            else if(!pos && reverse)
            {
                // If not found in reverse search, try from the end
                pos = func(code->text.src, code->text.src + strlen(code->text.src), code->popup.text);
            }
            updateFindCode(code, pos);
        }
    }
    else if(keyPressed(code, tic_key_backspace))
    {
        if(*code->popup.text)
        {
            // The text may have come from a selection: delete a whole character.
            char* end = code->popup.text + strlen(code->popup.text);
            char* start = text_prev(code->popup.text, end);

            *start = '\0';
            updateFindCode(code, strstr(code->text.src, code->popup.text));
        }
    }

    char sym = keyboardText(code);
    if(sym)
    {
        if(strlen(code->popup.text) + 1 < sizeof code->popup.text)
        {
            char str[] = {sym, 0};
            strcat(code->popup.text, str);

            // Start searching after the current cursor position
            char* pos = strstr(code->text.cursor.position, code->popup.text);
            if(!pos)
            {
                // If no match, search from the beginning
                pos = strstr(code->text.src, code->popup.text);
            }

            updateFindCode(code, pos);
        }
    }

    tic_api_cls(code->tic, code->view->theme.BG);

    drawCode(code, false);
    drawPopupBar(code, "FIND:");
    drawStatus(code);
}

static void textReplaceTick(Code* code)
{

    if(enterPressed(code))
    {
        if(*code->popup.text && code->popup.offset == NULL) //still in "find" mode
        {
            // The suffix has to fit the field: the bar's buffer is 34 bytes.
            if(strlen(code->popup.text) + strlen(" WITH:") < sizeof code->popup.text)
            {
                code->popup.offset = code->popup.text + strlen(code->popup.text);
                strcat(code->popup.text, " WITH:");
            }
        }
        else if(*code->popup.text)
        {
            *code->popup.offset = 0;
            code->popup.offset += strlen(" WITH:");
            //execute the replace

            //if we have a selection only replace within the selection
            char* start = code->text.src;
            if(code->text.cursor.selection != NULL)
                start = code->text.cursor.selection;

            char* pos = (char*)code_search_down(start, start, code->popup.text);
            size_t src_length = strlen(code->text.src);
            while(pos != NULL)
            {
                if(strlen(code->text.src) + strlen(code->popup.offset) - strlen(code->popup.text) > code->text.limit)
                    break;

                deleteCode(&code->text, pos, pos + strlen(code->popup.text));
                insertCode(&code->text, pos, code->popup.offset);
                pos += strlen(code->popup.offset);
                if(pos - code->text.src > (ptrdiff_t)src_length) pos = code->text.src + src_length;

                pos = (char*)code_search_down(code->text.src, pos, code->popup.text);
                if(code->text.cursor.selection != NULL && pos > code->text.cursor.position)
                    break;
            }
            history(&code->text);
            updateEditor(code);
            parseSyntaxColor(&code->text);
            setCodeMode(code, TEXT_EDIT_MODE);
        }
    }

    else if(keyPressed(code, tic_key_backspace))
    {
        if(*code->popup.text && code->popup.offset == NULL)
        {
            char* end = code->popup.text + strlen(code->popup.text);
            *text_prev(code->popup.text, end) = '\0';
        }
        else if(*code->popup.text)
        {
            char* end = code->popup.text + strlen(code->popup.text);

            if(end > code->popup.offset + strlen(" WITH:"))
                *text_prev(code->popup.offset, end) = '\0';
        }
    }

    char sym = keyboardText(code);
    if(sym)
    {
        if(strlen(code->popup.text) + 1 < sizeof code->popup.text)
        {
            char str[] = {sym, 0};
            strcat(code->popup.text, str);
        }
    }

    tic_api_cls(code->tic, code->view->theme.BG);

    drawCode(code, false);
    drawPopupBar(code, "REPL:");
    drawStatus(code);
}

static void updateGotoCode(Code* code)
{
    s32 line = 0;
    const char* pos = code_goto_line(&code->text, code->popup.text, &line);

    code->text.cursor.selection = NULL;
    code->text.cursor.position = (char*)pos;
    code->jump.line = line;

    updateColumn(&code->text);
    updateEditor(code);

    centerScroll(code);
    updateEditor(code);
}

static void textGoToTick(Code* code)
{
    tic_mem* tic = code->tic;

    if(enterPressed(code))
    {
        if(*code->popup.text)
            updateGotoCode(code);

        setCodeMode(code, TEXT_EDIT_MODE);
    }
    else if(keyPressed(code, tic_key_backspace))
    {
        if(*code->popup.text)
        {
            code->popup.text[strlen(code->popup.text) - 1] = '\0';
            updateGotoCode(code);
        }
    }

    char sym = keyboardText(code);

    if(sym)
    {
        if(strlen(code->popup.text) + 1 < sizeof code->popup.text && sym >= '0' && sym <= '9')
        {
            char str[] = {sym, 0};
            strcat(code->popup.text, str);
            updateGotoCode(code);
        }
    }

    tic_api_cls(tic, code->view->theme.BG);

    if(code->jump.line >= 0)
        tic_api_rect(tic, 0, (code->jump.line - code->scroll.y) * (TIC_FONT_HEIGHT + 1) + code->view->editorTop,
                     TIC80_WIDTH, TIC_FONT_HEIGHT + 2, code->view->theme.select);

    drawCode(code, false);
    drawPopupBar(code, "GOTO:");
    drawStatus(code);
}

// The right panel's rect at the row band its mode starts at.
static tic_rect sidebarPanelRect(const Code* code, s32 y)
{
    s32 x = (TIC80_WIDTH - SIDEBAR_WIDTH) + code->anim.sidebar;
    return (tic_rect){x, y, TIC80_WIDTH - x, TIC80_HEIGHT - y};
}

static void drawSidebarBar(Code* code, s32 y)
{
    tic_mem* tic = code->tic;
    tic_rect rect = sidebarPanelRect(code, y);
    const s32 x = rect.x;

    if(mousePos(code, &rect))
    {
        s32 mx = tic_api_mouse(tic).y - rect.y;
        mx /= STUDIO_TEXT_HEIGHT;
        mx += code->sidebar.scroll;

        if(mx >= 0 && mx < code->sidebar.size && code->sidebar.items[mx].pos)
        {
            ui_cursor(code->tic, tic_cursor_hand);

            if(mouseDown(code, &rect, tic_mouse_left))
            {
                code->sidebar.index = mx;
                updateSidebarCode(code);
            }

            if(mouseClicked(code, &rect, tic_mouse_left))
                setCodeMode(code, TEXT_EDIT_MODE);
        }
    }

    tic_api_rect(code->tic, rect.x - 1, rect.y, rect.w + 1, rect.h, tic_color_grey);

    y -= code->sidebar.scroll * STUDIO_TEXT_HEIGHT - 1;

    char filter[STUDIO_TEXT_BUFFER_WIDTH];
    strncpy(filter, code->popup.text, sizeof(filter));

    if(code->sidebar.size)
    {
        tic_api_rect(code->tic, rect.x - 1, rect.y + (code->sidebar.index - code->sidebar.scroll) * STUDIO_TEXT_HEIGHT,
                     rect.w + 1, TIC_FONT_HEIGHT + 2, tic_color_red);

        for(const tic_outline_item *ptr = code->sidebar.items, *end = ptr + code->sidebar.size;
            ptr != end; ptr++, y += STUDIO_TEXT_HEIGHT)
        {
            // find the first non-space character
            const char* trimmed = ptr->pos;
            while(*trimmed && *trimmed != '\n' && *trimmed != '\r' && isspace((u8)(*trimmed)))
                trimmed++;

            // calculate the new size after trimming
            size_t trimmed_size = ptr->size - (trimmed - ptr->pos);

            drawFilterMatch(code, x, y, trimmed, (s32)trimmed_size, filter);
        }
    }
    else
    {
        if(code->shadowText)
            tic_api_print(code->tic, "(empty)", x + 1, y + 1, tic_color_black, true, 1, code->altFont);

        tic_api_print(code->tic, "(empty)", x, y, tic_color_white, true, 1, code->altFont);
    }
}

static void normSidebarScroll(Code* code)
{
    code->sidebar.scroll = code->sidebar.size > OUTLINE_ROWS
                               ? CLAMP(code->sidebar.scroll, 0, code->sidebar.size - OUTLINE_ROWS)
                               : 0;
}

static void updateSidebarIndex(Code* code, s32 value)
{
    if(code->sidebar.size == 0)
        return;

    code->sidebar.index = CLAMP(value, 0, code->sidebar.size - 1);

    if(code->sidebar.index - code->sidebar.scroll < 0)
        code->sidebar.scroll -= OUTLINE_ROWS;
    else if(code->sidebar.index - code->sidebar.scroll >= OUTLINE_ROWS)
        code->sidebar.scroll += OUTLINE_ROWS;

    updateSidebarCode(code);
    normSidebarScroll(code);
}

static void processSidebar(Code* code)
{
    // process scroll
    {
        tic80_input* input = &code->tic->ram->input;

        if(input->mouse.scrolly)
        {
            enum
            {
                Scroll = 3
            };
            s32 delta = input->mouse.scrolly > 0 ? -Scroll : Scroll;
            code->sidebar.scroll += delta;
            normSidebarScroll(code);
        }
    }

    if(keyPressed(code, tic_key_up))
        updateSidebarIndex(code, code->sidebar.index - 1);

    else if(keyPressed(code, tic_key_down))
        updateSidebarIndex(code, code->sidebar.index + 1);

    else if(keyPressed(code, tic_key_left) || keyPressed(code, tic_key_pageup))
        updateSidebarIndex(code, code->sidebar.index - OUTLINE_ROWS);

    else if(keyPressed(code, tic_key_right) || keyPressed(code, tic_key_pagedown))
        updateSidebarIndex(code, code->sidebar.index + OUTLINE_ROWS);

    else if(keyPressed(code, tic_key_home))
        updateSidebarIndex(code, 0);

    else if(keyPressed(code, tic_key_end))
        updateSidebarIndex(code, code->sidebar.size - 1);

    else if(enterPressed(code))
    {
        updateSidebarCode(code);
        setCodeMode(code, TEXT_EDIT_MODE);
    }
}

static void textBookmarkTick(Code* code)
{
    processSidebar(code);

    tic_api_cls(code->tic, code->view->theme.BG);

    drawCode(code, false);
    drawStatus(code);
    drawSidebarBar(code, TIC_FONT_HEIGHT + 1);
}

static void textOutlineTick(Code* code)
{
    processSidebar(code);

    if(keyPressed(code, tic_key_backspace))
    {
        if(*code->popup.text)
        {
            code->popup.text[strlen(code->popup.text) - 1] = '\0';
            setOutlineMode(code);
        }
    }

    char sym = keyboardText(code);

    if(sym)
    {
        if(strlen(code->popup.text) + 1 < sizeof code->popup.text)
        {
            char str[] = {sym, 0};
            strcat(code->popup.text, str);
            setOutlineMode(code);
        }
    }

    tic_api_cls(code->tic, code->view->theme.BG);

    drawCode(code, false);
    drawStatus(code);
    drawSidebarBar(code, 2 * (TIC_FONT_HEIGHT + 1));
    drawPopupBar(code, "FUNC:");
}

// A hidden view peeks out while the pointer is over the strip it covers. The
// strips stop at the code area: the status bar's row is not theirs. A pointer
// off the screen is the host's 255 sentinel, and the black margin around the
// screen is not the editor either.
static bool peekGutter(const Code* code)
{
    tic_point pos = tic_api_mouse(code->tic);
    return pos.x >= 0 && pos.x < gutterFullWidth(code) && pos.y >= code->view->editorTop &&
           pos.y < TIC80_HEIGHT - code->anim.statusbar;
}

static bool peekStatusbar(const Code* code)
{
    tic_point pos = tic_api_mouse(code->tic);
    return pos.x >= 0 && pos.x < TIC80_WIDTH && pos.y >= TIC80_HEIGHT - STUDIO_TEXT_HEIGHT && pos.y < TIC80_HEIGHT;
}

static bool peekMinimap(const Code* code)
{
    tic_point pos = tic_api_mouse(code->tic);
    return pos.x >= TIC80_WIDTH - MINIMAP_WIDTH && pos.x < TIC80_WIDTH &&
           pos.y >= code->view->editorTop && pos.y < TIC80_HEIGHT - code->anim.statusbar;
}

// Slides a view value to its target; a new target mid-slide restarts from
// where the value is now.
static void startSlide(Code* code, Movie** current, Movie* slide, s32* value, s32 target)
{
    s32 heading = *current == &code->anim.idle ? *value : slide->items[0].end;

    if(heading == target)
        return;

    slide->items[0].start = *value;
    slide->items[0].end = target;

    *current = resetMovie(slide);
}

static void applyView(Code* code)
{
    const CodeOptions* options = &code->view->options;

    code->altFont = options->altFont;
    code->shadowText = options->shadowText;
    code->lineNumbers = options->lineNumbers;
    code->showGutter = options->sidebar;
    code->showStatusbar = options->statusbar;
    code->showMinimap = options->minimap;

    // The saved state opens without a slide; later changes animate.
    if(!code->viewSynced && options->script)
    {
        code->anim.gutter = code->showGutter ? gutterFullWidth(code) : 0;
        code->anim.statusbar = code->showStatusbar ? STUDIO_TEXT_HEIGHT : 0;
        code->anim.minimap = code->showMinimap ? MINIMAP_WIDTH : 0;
        code->viewSynced = true;

        if(code->showMinimap)
            clampHorizontalScroll(code);
    }
    else if(code->viewSynced)
    {
        // The bar owns the pointer while a menu is open or the pointer is on
        // the bar: no peeking under it.
        bool pointerFree = !code->view->frame.pointerOwned;

        s32 gutter = code->showGutter || (pointerFree && peekGutter(code)) ? gutterFullWidth(code) : 0;
        s32 statusbar = code->showStatusbar || (pointerFree && peekStatusbar(code)) ? STUDIO_TEXT_HEIGHT : 0;
        s32 minimap = code->showMinimap || (pointerFree && peekMinimap(code)) ? MINIMAP_WIDTH : 0;

        if(!minimap)
            code->minimap.dragging = false;

        startSlide(code, &code->anim.gutterMovie, &code->anim.gutterSlide, &code->anim.gutter, gutter);
        startSlide(code, &code->anim.statusbarMovie, &code->anim.statusbarSlide, &code->anim.statusbar, statusbar);
        startSlide(code, &code->anim.minimapMovie, &code->anim.minimapSlide, &code->anim.minimap, minimap);
    }
}

void code_set_view(Code* code, const CodeView* view)
{
    code->view = view;
}

// One file at a time. The editor's buffer holds the open file; the cart's
// code holds every file. fileSync runs before and after each tick: the side
// that changed since the last sync wins, and the cart wins when both did (a
// cart screen action, the console, a git pull).

static const tic_script* mainScript(Code* code)
{
    return code->view->options.script ? code->view->options.script : tic_get_script(code->tic);
}

static char* cartCode(Code* code)
{
    return code->tic->cart.code.data;
}

static s32 listFiles(Code* code, CartFile* files)
{
    return cartfiles_list(cartCode(code), mainScript(code), files, CARTFILES_MAX);
}

static s32 findFile(const CartFile* files, s32 count, const char* name)
{
    for(s32 i = 0; i < count; i++)
        if(strcmp(files[i].name, name) == 0)
            return i;

    return -1;
}

// The file holding a line of the whole code: a file line belongs to the file
// before it.
static s32 fileAtLine(const CartFile* files, s32 count, s32 line)
{
    s32 index = 0;

    for(s32 i = 1; i < count; i++)
        if(files[i].firstLine <= line)
            index = i;

    return index;
}

// The editor shows a file without the line break a file line after it needs.
static s32 viewSize(const char* src, const CartFile* files, s32 count, s32 index)
{
    s32 size = files[index].end - files[index].start;

    if(index + 1 < count && size && src[files[index].end - 1] == '\n')
        size--;

    return size;
}

static u64 viewHash(const char* data, s32 size)
{
    u64 hash = 14695981039346656037ull;

    for(s32 i = 0; i < size; i++)
        hash = (hash ^ (u8)data[i]) * 1099511628211ull;

    return hash;
}

// Where the open file is in the cart, and how much it may grow.
static void noteFile(Code* code, const CartFile* files, s32 count, s32 index)
{
    const char* src = cartCode(code);
    const s32 total = (s32)strlen(src);
    const s32 others = total - (files[index].end - files[index].start);
    const s32 room = (s32)MAX_CODE - others - (index + 1 < count ? 1 : 0);

    snprintf(code->file.name, sizeof code->file.name, "%s", files[index].name);
    code->file.index = index;
    code->file.count = count;
    code->file.firstLine = files[index].firstLine;
    code->file.total = total;
    code->file.hash = viewHash(src + files[index].start, viewSize(src, files, count, index));
    code->text.limit = room > 0 ? (size_t)room : 0;
}

static void textReset(Code* code, char* buffer, s32 caret)
{
    TextOptions options = code->text.options;

    text_free(&code->text);
    text_init(&code->text, buffer, options, textHistoryEnabled, code);

    const s32 size = (s32)strlen(buffer);
    caret = caret < 0 ? 0 : caret > size ? size
                                         : caret;
    code->text.cursor.position = text_snap(buffer, buffer + caret);

    // Every pointer into the old buffer goes.
    code->mode = TEXT_EDIT_MODE;
    code->anim.movie = resetMovie(&code->anim.idle);
    code->popup.prevPos = code->popup.prevSel = code->popup.offset = NULL;
    code->matchedDelim = NULL;
    code->sidebar.size = 0;
    code->errorLine = -1;
    picker_hide(&code->picker);
}

static void loadFile(Code* code, const CartFile* files, s32 count, s32 index, s32 caret)
{
    const char* src = cartCode(code);
    const s32 size = viewSize(src, files, count, index);
    const bool other = strcmp(code->file.name, files[index].name) != 0;

    memcpy(code->file.buf, src + files[index].start, size);
    code->file.buf[size] = '\0';

    textReset(code, code->file.buf, caret);
    noteFile(code, files, count, index);

    if(other)
        code->scroll.x = code->scroll.y = 0;

    update(code);
}

// The caret on a file line: the line is being typed, and the file it would
// make waits until the caret leaves it.
static bool caretOnFileLine(Code* code)
{
    s32 size = 0;
    return tic_script_file_line(getLineByPos(&code->text, code->text.cursor.position), &size) != NULL;
}

static void fileWrite(Code* code, bool force)
{
    if(!code->file.on)
        return;

    CartFile files[CARTFILES_MAX];
    const s32 count = listFiles(code, files);
    const s32 index = findFile(files, count, code->file.name);
    const s32 caret = (s32)(code->text.cursor.position - code->file.buf);

    // gone, or the main file took another language's name
    if(index < 0)
    {
        loadFile(code, files, count, 0, 0);
        return;
    }

    char* src = cartCode(code);
    const s32 size = viewSize(src, files, count, index);

    if(viewHash(src + files[index].start, size) != code->file.hash)
    {
        loadFile(code, files, count, index, caret);
        return;
    }

    const size_t length = strlen(code->file.buf);

    if(length != (size_t)size || memcmp(code->file.buf, src + files[index].start, length) != 0)
    {
        if(!force && caretOnFileLine(code))
            return;

        // a file line after it keeps its own line break
        const bool last = index + 1 == count;
        const s32 start = files[index].start;

        if(!last)
            code->file.buf[length] = '\n', code->file.buf[length + 1] = '\0';

        cartfiles_replace(src, MAX_CODE, mainScript(code), index, code->file.buf);
        code->file.buf[length] = '\0';

        const s32 again = listFiles(code, files);
        const s32 now = findFile(files, again, code->file.name);

        if(now >= 0 && viewSize(src, files, again, now) == (s32)length)
            noteFile(code, files, again, now);
        else
        {
            // A file line typed into the file made a new file: the editor
            // follows the caret into the file that holds it now.
            const s32 offset = start + caret;
            s32 holder = 0;

            for(s32 i = 1; i < again; i++)
                if(files[i].start <= offset)
                    holder = i;

            loadFile(code, files, again, holder, offset - files[holder].start);
            return;
        }

        updateEditor(code);
    }
    else
        noteFile(code, files, count, index);
}

static void fileSync(Code* code)
{
    fileWrite(code, false);
}

void codeFlush(Code* code)
{
    fileWrite(code, true);
}

static void setSingleFile(Code* code, bool on)
{
    if(code->file.on == on)
        return;

    CartFile files[CARTFILES_MAX];
    s32 count = listFiles(code, files);

    if(on)
    {
        // the text model reads and writes a whole code chunk
        if(!code->file.buf && !(code->file.buf = calloc(1, sizeof(tic_code))))
            return;

        const s32 offset = (s32)(code->text.cursor.position - code->text.src);
        s32 line = 0;
        getCursorPosition(code, NULL, &line);

        const s32 index = fileAtLine(files, count, line);

        code->file.on = true;
        code->file.name[0] = '\0';
        loadFile(code, files, count, index, offset - files[index].start);
        centerScroll(code);
        updateEditor(code);
    }
    else
    {
        codeFlush(code);
        count = listFiles(code, files);

        const s32 index = MAX(findFile(files, count, code->file.name), 0);
        const s32 offset = files[index].start + (s32)(code->text.cursor.position - code->file.buf);

        code->file.on = false;
        code->text.limit = MAX_CODE;
        textReset(code, cartCode(code), offset);
        update(code);
        centerScroll(code);
        updateEditor(code);
    }
}

// A line of the whole code, as the runner and the console name it, in the
// editor: in one-file mode its file opens.
static s32 editorLine(Code* code, s32 line)
{
    if(!code->file.on || line < 0)
        return line;

    codeFlush(code);

    CartFile files[CARTFILES_MAX];
    const s32 count = listFiles(code, files);
    const s32 index = fileAtLine(files, count, line);

    if(strcmp(files[index].name, code->file.name) != 0)
        loadFile(code, files, count, index, 0);

    return MAX(line - files[index].firstLine, 0);
}

bool codeOpenFile(Code* code, const char* name)
{
    codeFlush(code);

    CartFile files[CARTFILES_MAX];
    const s32 count = listFiles(code, files);
    const s32 index = findFile(files, count, name);

    if(index < 0)
        return false;

    if(code->file.on)
    {
        if(strcmp(files[index].name, code->file.name) != 0)
            loadFile(code, files, count, index, 0);
    }
    else
    {
        code->text.cursor.position = code->text.src + files[index].start;
        code->text.cursor.selection = NULL;
        updateColumn(&code->text);
        updateEditor(code);
        centerScroll(code);
        updateEditor(code);
    }

    return true;
}

void codeCartChanged(Code* code)
{
    if(code->file.on)
        return;

    const s32 offset = (s32)(code->text.cursor.position - code->text.src);

    textReset(code, cartCode(code), offset);
    update(code);
}

const char* codeOpenFileName(Code* code)
{
    return code->file.on ? code->file.name : NULL;
}

static void stepFile(Code* code, s32 delta)
{
    if(!code->file.on)
        return;

    codeFlush(code);

    CartFile files[CARTFILES_MAX];
    const s32 count = listFiles(code, files);
    const s32 index = (code->file.index + delta + count) % count;

    if(index != code->file.index)
        loadFile(code, files, count, index, 0);
}

void codeSetErrorLine(Code* code, s32 line)
{
    code->errorLine = editorLine(code, line);
}

void codeGotoLine(Code* code, s32 line)
{
    line = editorLine(code, line);

    s32 lines = getLinesCount(&code->text);

    if(line < 0)
        line = 0;
    else if(line > lines)
        line = lines;

    code->text.cursor.selection = NULL;
    code->text.cursor.position = getPosByLine(code->text.src, line);
    code->errorLine = line;

    updateColumn(&code->text);
    updateEditor(code);
    centerScroll(code);
    updateEditor(code);

    code->cursor.delay = 0;
}

void code_just_switched(Code* code)
{
    code->justSwitched = true;
}

// --- The type checker --------------------------------------------------------

enum
{
    // The text is looked at this often, and handed to the checker when it has
    // not changed for CheckPauseTicks: a pause in the typing.
    CheckLookTicks = 10,
    CheckPauseTicks = 45,

    // The answer is looked for this often.
    CheckTakeTicks = 6,
};

static u32 hashText(u32 hash, const char* text, size_t size)
{
    for(size_t i = 0; i < size; i++)
        hash = (hash ^ (u8)text[i]) * 16777619u;

    return hash;
}

// The problem of the open file on this line, 0 based; errors before warnings.
const TypeckProblem* codeCheckProblem(const Code* code, s32 line)
{
    if(!code->check.shown)
        return NULL;

    const TypeckProblem* found = NULL;

    for(s32 i = 0; i < code->check.result.count; i++)
    {
        const TypeckProblem* problem = &code->check.result.problems[i];

        if(problem->line - 1 == line && !strcmp(problem->file, code->check.name) && (!found || problem->error))
            found = problem;
    }

    return found;
}

static void checkClose(Code* code)
{
    typeck_free(code->check.tc);
    lsp_free(code->check.ls);
    code->check.tc = NULL;
    code->check.ls = NULL;
    code->check.path[0] = 0;
    code->check.shown = false;
    code->check.sent = 0;
    code->check.generation = 0;
    code->check.minGeneration = 0;
}

// A file's name for the checker: its own, with the extension when it has none.
static void checkName(const char* name, const char* extension, char* out, size_t size)
{
    snprintf(out, size, "%.*s%s", (int)size - 8, name, strstr(name, extension) ? "" : extension);
}

static void checkSubmit(Code* code)
{
    TypeckFile files[TYPECK_FILES];
    char names[TYPECK_FILES][TYPECK_FILE];
    char* texts[TYPECK_FILES] = {0};
    s32 count = 0;
    const char* extension = code->check.ls ? ".lua" : ".ts";

    if(code->file.on)
    {
        CartFile list[CARTFILES_MAX];
        const s32 total = listFiles(code, list);
        const char* cart = cartCode(code);

        for(s32 i = 0; i < total && count < TYPECK_FILES; i++)
        {
            if(list[i].script != code->view->options.script)
                continue;

            checkName(list[i].name, extension, names[count], sizeof names[count]);

            if(i == code->file.index)
            {
                texts[count] = strdup(code->text.src);
                snprintf(code->check.name, sizeof code->check.name, "%s", names[count]);
            }
            else
            {
                const s32 size = list[i].end - list[i].start;
                texts[count] = malloc((size_t)size + 1);

                if(texts[count])
                {
                    memcpy(texts[count], cart + list[i].start, (size_t)size);
                    texts[count][size] = 0;
                }
            }

            count++;
        }
    }
    else
    {
        checkName("main", extension, names[0], sizeof names[0]);
        snprintf(code->check.name, sizeof code->check.name, "%s", names[0]);
        texts[0] = strdup(code->text.src);
        count = 1;
    }

    for(s32 i = 0; i < count; i++)
    {
        files[i].name = names[i];
        files[i].text = texts[i] ? texts[i] : "";
    }

    // the levels the cart asks for are in the header of its main file
    char levels[TYPECK_MESSAGE];
    typeck_levels(count ? texts[0] : NULL, levels, sizeof levels);

    if(code->check.ls)
        lsp_request(code->check.ls, files, count, levels);
    else
        typeck_request(code->check.tc, files, count, levels);

    for(s32 i = 0; i < count; i++)
        free(texts[i]);
}

static void checkTick(Code* code)
{
    const CodeOptions* options = &code->view->options;
    const bool typescript = options->script && !strcmp(options->script->name, "ts");
    const bool lua = options->script && (!strcmp(options->script->name, "lua") || !strcmp(options->script->name, "lua55"));

    // what is checked: a TypeScript cart by the compiler, a Lua one by the
    // language server, in its files one at a time or in a single one; the
    // whole code with its "@@@ file:" lines is not a program
    const char* program = typescript ? options->compiler : lua ? options->luals : NULL;
    const bool supported = typescript ? typeck_supported() : lua && lsp_supported();
    bool wanted = options->check && program && *program && supported && code->mode == TEXT_EDIT_MODE;

    if(wanted && !code->file.on)
    {
        CartFile list[CARTFILES_MAX];
        wanted = listFiles(code, list) <= 1;
    }

    if(!wanted)
    {
        // the checker stays while the editor is in a mode that does not draw
        // marks; it goes when the option, the language or the program is gone
        if((code->check.tc || code->check.ls) && !(options->check && program && *program && supported))
            checkClose(code);

        code->check.shown = false;
        return;
    }

    // the other language's checker, or another program, is not this cart's
    if((code->check.tc && !typescript) || (code->check.ls && !lua) || ((code->check.tc || code->check.ls) && strcmp(code->check.path, program)))
        checkClose(code);

    if(!code->check.tc && !code->check.ls)
    {
        if(typescript)
            code->check.tc = typeck_new(program);
        else
            code->check.ls = lsp_new(program, NULL, "lua");

        snprintf(code->check.path, sizeof code->check.path, "%s", program);

        if(!code->check.tc && !code->check.ls)
            return;
    }

    if(code->tickCounter % CheckLookTicks == 0)
    {
        u32 hash = hashText(2166136261u, code->text.src, strlen(code->text.src));
        hash = hashText(hash, (const char*)&code->file.index, sizeof code->file.index);

        if(hash != code->check.hash)
        {
            code->check.hash = hash;
            code->check.changedTick = code->tickCounter;
        }
        else if(hash != code->check.sent && code->tickCounter - code->check.changedTick >= CheckPauseTicks)
        {
            code->check.sent = hash;
            checkSubmit(code);
        }
    }

    if(code->tickCounter % CheckTakeTicks == 0)
    {
        TypeckResult* result = &code->check.result;

        if(code->check.ls)
            lsp_take(code->check.ls, result);
        else
            typeck_take(code->check.tc, result);

        // an answer for the text that was handed over, once there is one
        code->check.shown = result->generation > code->check.minGeneration && result->state != TypeckMissing && result->state != TypeckFailed;
        code->check.generation = result->generation;
    }
}

void code_tick(Code* code)
{
    // The host's view carries the config values the menubar may change without
    // re-initialising the editor; apply them before anything reads them.
    applyView(code);
    updateTextOptions(code);

    // A byte battle reloads the whole code from its file.
    setSingleFile(code, code->view->options.singleFile && !code->view->battle);
    fileSync(code);

    // A click that misses the open popup leaves it, as ESC does.
    {
        tic_rect bar = {0, code->view->editorTop + code->anim.pos, TIC80_WIDTH, TIC_FONT_HEIGHT + 1};

        switch(code->mode)
        {
            case TEXT_FIND_MODE:
            case TEXT_GOTO_MODE:
                if(mouseClickedOutside(code, &bar))
                    escape(code);
                break;

            case TEXT_BOOKMARK_MODE:
            {
                tic_rect panel = sidebarPanelRect(code, TIC_FONT_HEIGHT + 1);

                if(mouseClickedOutside(code, &panel))
                    escape(code);
                break;
            }

            case TEXT_OUTLINE_MODE:
            {
                tic_rect panel = sidebarPanelRect(code, 2 * (TIC_FONT_HEIGHT + 1));

                if(mouseClickedOutside(code, &bar) && mouseClickedOutside(code, &panel))
                    escape(code);
                break;
            }

            default: break;
        }
    }

    processAnim(code->anim.movie, code);
    processAnim(code->anim.minimapMovie, code);
    processAnim(code->anim.gutterMovie, code);
    processAnim(code->anim.statusbarMovie, code);

    if(code->cursor.delay)
        code->cursor.delay--;

    switch(code->mode)
    {
        case TEXT_EDIT_MODE: textEditTick(code); break;
        case TEXT_FIND_MODE: textFindTick(code); break;
        case TEXT_REPLACE_MODE: textReplaceTick(code); break;
        case TEXT_GOTO_MODE: textGoToTick(code); break;
        case TEXT_BOOKMARK_MODE: textBookmarkTick(code); break;
        case TEXT_OUTLINE_MODE: textOutlineTick(code); break;
    }

    fileSync(code);
    checkTick(code);

    code->tickCounter++;
}

static void escape(Code* code)
{
    switch(code->mode)
    {
        case TEXT_EDIT_MODE:
            break;
        default:
            if(code->popup.prevPos == NULL)
                return;

            code->anim.movie = resetMovie(&code->anim.hide);

            code->text.cursor.position = code->popup.prevPos;
            code->text.cursor.selection = code->popup.prevSel;
            code->popup.prevSel = code->popup.prevPos = NULL;

            updateEditor(code);
    }
}

static void emptyDone(void* data)
{
    (void)data;
}

static void setIdle(void* data)
{
    Code* code = data;
    code->anim.movie = resetMovie(&code->anim.idle);
}

static void setEditMode(void* data)
{
    Code* code = data;
    code->anim.movie = resetMovie(&code->anim.idle);
    setCodeMode(code, TEXT_EDIT_MODE);
}

// A slide the option asked for settles the layout: the caret is kept in view.
// A peek only narrows it for a moment, so it must not move the scroll.
static void minimapDone(void* data)
{
    Code* code = data;
    code->anim.minimapMovie = &code->anim.idle;

    if(code->showMinimap)
        clampHorizontalScroll(code);
}

static void gutterDone(void* data)
{
    Code* code = data;
    code->anim.gutterMovie = &code->anim.idle;

    if(code->showGutter)
        updateEditor(code);
}

static void statusbarDone(void* data)
{
    Code* code = data;
    code->anim.statusbarMovie = &code->anim.idle;

    if(code->showStatusbar)
        updateEditor(code);
}

static void freeAnim(Code* code)
{
    FREE(code->anim.show.items);
    FREE(code->anim.hide.items);
    FREE(code->anim.minimapSlide.items);
    FREE(code->anim.gutterSlide.items);
    FREE(code->anim.statusbarSlide.items);
}

// The clipboard buttons take no arguments, so each editor's own operation gets
// a uniform entry point here. The argument the old dispatch passed is folded in.
static void clipboardCut(void* app)
{
    Code* code = app;
    cutToClipboard(code, false);
}
static void clipboardCopy(void* app)
{
    Code* code = app;
    copyToClipboard(code, false);
}
static void clipboardPaste(void* app)
{
    Code* code = app;
    copyFromClipboard(code, false);
}
static void clipboardUndo(void* app)
{
    Code* code = app;
    undo(code);
}
static void clipboardRedo(void* app)
{
    Code* code = app;
    redo(code);
}

const ClipboardOps CodeClipboard = {clipboardCut, clipboardCopy, clipboardPaste, clipboardUndo, clipboardRedo};

void initCode(Code* code, const CodeDeps* deps)
{
    text_free(&code->text);
    freeAnim(code);
    free(code->file.buf);
    suggest_free(&code->suggest.model);

    // the checker keeps its compiler loaded from one cart to the next
    Typeck* checker = code->check.tc;
    Lsp* server = code->check.ls;
    char checkerPath[TYPECK_PATH];
    snprintf(checkerPath, sizeof checkerPath, "%s", code->check.path);

    tic_code* src = &deps->tic->cart.code;

    *code = (Code){
        .deps = *deps,
        .tic = deps->tic,
        .escape = escape,
        .scroll = {0, 0, {0, 0}, false},
        .tickCounter = 0,
        .mode = TEXT_EDIT_MODE,
        .jump = {.line = -1},
        .popup =
            {
                .prevPos = NULL,
                .prevSel = NULL,
            },
        .sidebar =
            {
                .items = NULL,
                .size = 0,
                .index = 0,
                .scroll = 0,
            },
        .matchedDelim = NULL,
        .errorLine = -1,
        .suggest = {.dismissed = -1},
        .anim =
            {
                .idle = {
                    .done = emptyDone,
                },

                .show = MOVIE_DEF(STUDIO_ANIM_TIME, setIdle, {
                                                                 {-STUDIO_BAR_HEIGHT, 0, STUDIO_ANIM_TIME, &code->anim.pos, AnimEaseIn},
                                                                 {SIDEBAR_WIDTH, 0, STUDIO_ANIM_TIME, &code->anim.sidebar, AnimEaseIn},
                                                             }),

                .hide = MOVIE_DEF(STUDIO_ANIM_TIME, setEditMode, {
                                                                     {0, -STUDIO_BAR_HEIGHT, STUDIO_ANIM_TIME, &code->anim.pos, AnimEaseIn},
                                                                     {0, SIDEBAR_WIDTH, STUDIO_ANIM_TIME, &code->anim.sidebar, AnimEaseIn},
                                                                 }),

                .minimapSlide = MOVIE_DEF(STUDIO_ANIM_TIME, minimapDone, {
                                                                             {0, 0, STUDIO_ANIM_TIME, &code->anim.minimap, AnimEaseIn},
                                                                         }),

                .gutterSlide = MOVIE_DEF(STUDIO_ANIM_TIME, gutterDone, {
                                                                           {0, 0, STUDIO_ANIM_TIME, &code->anim.gutter, AnimEaseIn},
                                                                       }),

                .statusbarSlide = MOVIE_DEF(STUDIO_ANIM_TIME, statusbarDone, {
                                                                                 {0, 0, STUDIO_ANIM_TIME, &code->anim.statusbar, AnimEaseIn},
                                                                             }),
            },
        .update = update,
    };

    code->anim.movie = resetMovie(&code->anim.idle);
    code->anim.minimapMovie = &code->anim.idle;
    code->anim.gutterMovie = &code->anim.idle;
    code->anim.statusbarMovie = &code->anim.idle;

    picker_init(&code->picker);

    if(checker || server)
    {
        // answers made for the last cart are not this cart's
        TypeckResult last;

        if(server)
            lsp_take(server, &last);
        else
            typeck_take(checker, &last);

        code->check.tc = checker;
        code->check.ls = server;
        snprintf(code->check.path, sizeof code->check.path, "%s", checkerPath);
        code->check.minGeneration = last.generation;
    }

    text_init(&code->text, src->data, (TextOptions){0}, textHistoryEnabled, code);

    // The host sets the real view at the first tick; this one keeps the initial
    // update from reading a null view.
    static const CodeView empty = {0};
    code_set_view(code, &empty);

    update(code);
}

void freeCode(Code* code)
{
    freeAnim(code);
    free(code->sidebar.items);

    text_free(&code->text);
    free(code->file.buf);
    suggest_free(&code->suggest.model);
    typeck_free(code->check.tc);
    lsp_free(code->check.ls);

    free(code);
}

void trimWhitespace(Code* code)
{
    text_trim(&code->text);
    update(code);
}