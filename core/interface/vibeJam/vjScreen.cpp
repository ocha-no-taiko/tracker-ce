// Drawn only while the screen is open; built small to save flash.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

#include "vibeJam/vjScreen.h"

#include <stdio.h>
#include <string.h>

#include "FT812.h"
#include "displayStructs.h"

// Layout of the 800 x 480 screen, measured on the design (Tracker UI
// mockup, 1418 x 798 frame: x * 0.564, y * 0.601). y values are the
// vertical middle of a line of text. The text helpers are the same as the
// Q.T.R.L. screen's (qtrlScreen.cpp).
namespace
{
// Font slots of VibeJam.ptfont (tools/fonts/make_ptfont.py --layout vj)
enum FontRole : uint8_t
{
    fontMain = 0,  // 8 px per character
    fontSmall = 1, // 6 px
    fontTiny = 2,  // 5 px
    fontBold = 3,
};
// The UI font slots used when the screen font could not be loaded.
constexpr uint8_t kFallbackFont[4] = { 0, 4, 4, 2 };
constexpr uint8_t kDaggerCell = 127; // "†" in VibeJam.ptfont

constexpr int16_t kScreenW = 800;
constexpr int16_t kScreenH = 480;

// title bar
constexpr int16_t kTitleX = 19;
constexpr int16_t kTitleY = 13;
constexpr int16_t kHeadingX = 102;
constexpr int16_t kNoticeRight = 790;
constexpr int16_t kTitleLineY = 27;

// divider and chat pane
constexpr int16_t kDividerX = 399;
constexpr int16_t kDividerTop = 42;
constexpr int16_t kDividerBottom = 452;
constexpr int16_t kDashOn = 6;
constexpr int16_t kDashOff = 4;
constexpr int16_t kPaneTitleX = 414;
constexpr int16_t kPaneTitleY = 70;
constexpr int16_t kChatX = 414;
constexpr int16_t kChatFirstY = 117;
constexpr int16_t kChatStep = 20;
constexpr int16_t kChatRight = 765;

// scroll bar; the thumb is measured against at least kScrollMinLines, so a
// short conversation shows a short thumb at the top (as in the design)
constexpr uint16_t kScrollMinLines = 6 * 16;
constexpr int16_t kScrollX = 773;
constexpr int16_t kScrollW = 13;
constexpr int16_t kScrollTop = 53;
constexpr int16_t kScrollBottom = 452;

// bottom labels (only QUIT in the design)
constexpr int16_t kLabelsY = 466;
constexpr int16_t kLabelStep = kScreenW / 8;

// input box, return mark and keyboard
constexpr int16_t kInputX0 = 50;
constexpr int16_t kInputX1 = 350;
constexpr int16_t kInputY0 = 306;
constexpr int16_t kInputY1 = 333;
constexpr int16_t kKeysX = 50;
constexpr int16_t kKeysY = 346;
constexpr int16_t kKeyW = 25;
constexpr int16_t kKeyH = 26;

// Art: four petals per member, each petal 9 rows (1, 2, 3, 4 glyphs, the
// name, 4, 3, 2, 1). Centres measured on the design.
constexpr int16_t kArtRowTenths = 72; // 7.2 px per row
constexpr uint8_t kArtFont = fontTiny;
struct ArtMember
{
    char glyph; // kDaggerCell for "†"
    const char* name;
    int16_t stepTenths; // glyph spacing in 1/10 px
};
constexpr ArtMember kMembers[3] = {
    { (char)kDaggerCell, "Tusq", 63 },
    { 'z', "Scott", 67 },
    { 'm', "nt", 84 },
};
struct ArtPetal
{
    uint8_t member;
    int16_t x; // centre of the name row
    int16_t y;
};
constexpr ArtPetal kPetals[12] = {
    { 0, 199, 75 },  { 0, 174, 112 }, { 0, 224, 112 }, { 0, 199, 149 },
    { 1, 150, 167 }, { 1, 124, 207 }, { 1, 175, 207 }, { 1, 150, 247 },
    { 2, 249, 167 }, { 2, 224, 207 }, { 2, 274, 207 }, { 2, 249, 247 },
};
// the creature by the input box (right-aligned to the box)
constexpr const char* kCreature[3] = {
    "     ______",
    " __/  ____  \\__",
    "(o__/      \\_))_)",
};
constexpr int16_t kCreatureY[3] = { 280, 290, 299 };

const VjScreenData* s_data = nullptr;

const strFont& fontFor(uint8_t role)
{
    bool own = (s_data != nullptr && s_data->ownFont);
    return fonts[own ? role : kFallbackFont[role]];
}

// Next character cell of a UTF-8 string: ASCII as is, "†" as cell 127 (or
// '+' with the UI font), anything else as '?'. Advances *text.
uint8_t nextCell(const char*& text)
{
    uint8_t c = (uint8_t)*text++;
    if (c < 0x80)
        return c;
    if (c == 0xE2 && (uint8_t)text[0] == 0x80 && (uint8_t)text[1] == 0xA0)
    {
        text += 2;
        return (s_data != nullptr && s_data->ownFont) ? kDaggerCell : '+';
    }
    while (((uint8_t)*text & 0xC0) == 0x80)
        text++;
    return '?';
}

uint8_t cellWidth(const strFont& font, uint8_t& cell)
{
    if (cell >= 128 || font.data[cell] == 0)
        cell = '?';
    return font.data[cell];
}

int16_t textWidth(uint8_t role, const char* text, uint16_t length = 0xFFFF)
{
    const strFont& font = fontFor(role);
    const char* end = text + length;
    int16_t w = 0;
    while (*text && text < end)
    {
        uint8_t cell = nextCell(text);
        w += cellWidth(font, cell);
    }
    return w;
}

void vertex(const strFont& font, int16_t x, int16_t top, uint8_t cell)
{
    if (x < 0 || top < 0)
        return;
    if (x <= 511 && top <= 511)
    {
        API_VERTEX2II(x, top, font.handle, cell);
    }
    else
    {
        API_CELL(cell);
        API_VERTEX2F(x, top);
    }
}

// Draws one line (up to length bytes) with its middle on y; stops before
// maxX. Returns the x after the last character drawn.
int16_t drawText(int16_t x, int16_t y, uint8_t role, const char* text, int16_t maxX,
                 uint16_t length = 0xFFFF)
{
    const strFont& font = fontFor(role);
    const int16_t top = y - font.height / 2;
    const char* end = text + length;

    API_BEGIN(BITMAPS);
    API_BITMAP_HANDLE(font.handle);
    while (*text && text < end)
    {
        uint8_t cell = nextCell(text);
        uint8_t w = cellWidth(font, cell);
        if (x + w > maxX)
            break;
        if (cell != ' ')
            vertex(font, x, top, cell);
        x += w;
    }
    API_END();
    return x;
}

void drawCentered(int16_t centerX, int16_t y, uint8_t role, const char* text)
{
    drawText(centerX - textWidth(role, text) / 2, y, role, text, kScreenW);
}

// Like drawText, but a text too long for the room ends in "...".
void drawFitted(int16_t x, int16_t y, uint8_t role, const char* text, int16_t maxX)
{
    if (x + textWidth(role, text) <= maxX)
    {
        drawText(x, y, role, text, maxX);
        return;
    }
    const int16_t room = maxX - x - textWidth(role, "...");
    const char* end = text;
    const char* p = text;
    while (*p)
    {
        nextCell(p);
        if (textWidth(role, text, (uint16_t)(p - text)) > room)
            break;
        end = p;
    }
    x = drawText(x, y, role, text, maxX, (uint16_t)(end - text));
    drawText(x, y, role, "...", maxX);
}

// Length (bytes) of the longest run of whole words of text that fits in
// room pixels; a single word longer than the room is cut.
uint16_t fitWords(uint8_t role, const char* text, int16_t room)
{
    const char* lineEnd = text;
    const char* p = text;
    while (*p && *p != '\n')
    {
        const char* wordEnd = p;
        while (*wordEnd == ' ')
            wordEnd++;
        while (*wordEnd && *wordEnd != ' ' && *wordEnd != '\n')
            wordEnd++;
        if (textWidth(role, text, (uint16_t)(wordEnd - text)) > room)
            break;
        lineEnd = wordEnd;
        p = wordEnd;
    }
    if (lineEnd == text && *text && *text != '\n')
    {
        const char* q = text;
        while (*q && *q != '\n')
        {
            const char* next = q;
            nextCell(next);
            if (textWidth(role, text, (uint16_t)(next - text)) > room)
                break;
            q = next;
        }
        lineEnd = (q == text) ? text + 1 : q;
    }
    return (uint16_t)(lineEnd - text);
}

void line(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
    API_VERTEX2F(x0, y0);
    API_VERTEX2F(x1, y1);
}

void outline(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
    line(x0, y0, x1, y0);
    line(x1, y0, x1, y1);
    line(x1, y1, x0, y1);
    line(x0, y1, x0, y0);
}

void beginLines()
{
    API_LINE_WIDTH(8); // 1 px
    API_BEGIN(LINES);
}

void endLines()
{
    API_END();
    API_LINE_WIDTH(16);
}

void fillRect(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
    API_BEGIN(RECTS);
    API_VERTEX2F(x0, y0);
    API_VERTEX2F(x1, y1);
    API_END();
}

bool isSpecialKey(const char* key)
{
    return strcmp(key, "BS") == 0 || strcmp(key, "CAPS") == 0 || strcmp(key, "SP") == 0;
}

const char* specialLabel(const char* key)
{
    if (strcmp(key, "BS") == 0)
        return "Backspace";
    if (strcmp(key, "CAPS") == 0)
        return "Caps Lock";
    return "Space";
}

bool isMarked(const VjConfig& cfg, uint8_t pad)
{
    for (uint8_t i = 0; i < cfg.markedCount; i++)
    {
        if (cfg.markedKeys[i] == pad)
            return true;
    }
    return false;
}

void chatPush(VjScreenData& data, const char* text, uint16_t length)
{
    if (length >= VjScreenData::kChatLineLength)
        length = VjScreenData::kChatLineLength - 1;
    uint16_t slot;
    if (data.chatCount < VjScreenData::kMaxChatLines)
    {
        slot = (data.chatStart + data.chatCount) % VjScreenData::kMaxChatLines;
        data.chatCount++;
    }
    else
    {
        slot = data.chatStart;
        data.chatStart = (data.chatStart + 1) % VjScreenData::kMaxChatLines;
    }
    memcpy(data.chat[slot], text, length);
    data.chat[slot][length] = '\0';
}
} // namespace

//------------------------------------------------------------------------------
void vjScreenReset(VjScreenData& data)
{
    data.connected = false;
    data.quitAsk = false;
    data.notice[0] = '\0';
    vjScreenChatClear(data);
    data.chatBusy = false;
}

void vjScreenChatClear(VjScreenData& data)
{
    data.chatStart = 0;
    data.chatCount = 0;
    data.chatScroll = 0;
}

const char* vjScreenChatLine(const VjScreenData& data, uint16_t index)
{
    return data.chat[(data.chatStart + index) % VjScreenData::kMaxChatLines];
}

void vjScreenChatAdd(VjScreenData& data, const char* speaker, const char* text)
{
    s_data = &data;
    char head[VjScreenData::kChatLineLength];
    snprintf(head, sizeof(head), "%s:", speaker);
    chatPush(data, head, (uint16_t)strlen(head));

    const int16_t room = kChatRight - kChatX;
    while (*text)
    {
        if (*text == '\n')
        {
            text++;
            continue;
        }
        uint16_t n = fitWords(fontMain, text, room);
        chatPush(data, text, n);
        text += n;
        while (*text == ' ')
            text++;
    }
    chatPush(data, "", 0);
    data.chatScroll = 0;
}

bool vjScreenSecondSet(const VjScreenData& data)
{
    const bool capsSet = data.caps && data.cfg->capsShowsShift;
    return data.shift != capsSet;
}

const char* vjScreenKey(const VjScreenData& data, uint8_t pad)
{
    const VjConfig& cfg = *data.cfg;
    uint8_t row = pad / VjConfig::kKeyColumns;
    uint8_t col = pad % VjConfig::kKeyColumns;
    if (row >= VjConfig::kKeyRows)
        return "";
    return vjScreenSecondSet(data) ? cfg.shiftKeys[row][col] : cfg.keys[row][col];
}

//------------------------------------------------------------------------------
cVjScreen::cVjScreen(strControlProperties* properties)
  : cDisplayControl(controlIdVjScreen, 1)
{
    colorsCount = 0;
    if (properties == nullptr)
        return;
    style = properties->style;
    value = properties->value;
    data = (const VjScreenData*)properties->data;
}

void cVjScreen::update()
{
    if (data == nullptr || data->cfg == nullptr)
        return;
    s_data = data;

    switch (value)
    {
        case vjScreenBackground: drawBackground(); break;
        case vjScreenHeader: drawHeader(); break;
        case vjScreenLeft: drawLeft(); break;
        case vjScreenRight: drawRight(); break;
        case vjScreenLabels: drawLabels(); break;
        default: break;
    }
}

void cVjScreen::drawBackground()
{
    const VjConfig& cfg = *data->cfg;

    API_COLOR(cfg.backgroundColor);
    fillRect(0, 0, kScreenW - 1, kScreenH - 1);

    API_COLOR(cfg.lineColor);
    beginLines();
    outline(1, 1, kScreenW - 2, kScreenH - 2);
    line(1, kTitleLineY, kScreenW - 2, kTitleLineY);
    for (int16_t y = kDividerTop; y < kDividerBottom; y += kDashOn + kDashOff)
    {
        int16_t end = y + kDashOn;
        if (end > kDividerBottom)
            end = kDividerBottom;
        line(kDividerX, y, kDividerX, end);
    }
    endLines();

    API_COLOR(cfg.textColor);
    drawText(kTitleX, kTitleY, fontMain, cfg.title, kHeadingX - 4);
}

void cVjScreen::drawHeader()
{
    const VjConfig& cfg = *data->cfg;
    char heading[40];
    snprintf(heading, sizeof(heading), "> %s", cfg.heading);
    API_COLOR(cfg.textColor);
    int16_t x = drawText(kHeadingX, kTitleY, fontMain, heading, kScreenW - 10);

    const char* notice = data->quitAsk ? cfg.quitAsk : data->connected ? data->notice : cfg.waiting;
    if (notice[0] == '\0')
        return;
    API_COLOR(data->quitAsk ? cfg.quitColor : cfg.subTextColor);
    int16_t nx = kNoticeRight - textWidth(fontSmall, notice);
    if (nx < x + 16)
        nx = x + 16;
    drawFitted(nx, kTitleY, fontSmall, notice, kNoticeRight);
}

void cVjScreen::drawArt()
{
    const strFont& font = fontFor(kArtFont);
    const bool own = data->ownFont;
    API_BEGIN(BITMAPS);
    API_BITMAP_HANDLE(font.handle);
    for (const ArtPetal& petal : kPetals)
    {
        const ArtMember& m = kMembers[petal.member];
        for (int8_t k = -4; k <= 4; k++)
        {
            const char* name = m.name;
            const uint8_t n = (k == 0) ? (uint8_t)strlen(name) : (uint8_t)(5 - (k < 0 ? -k : k));
            const int16_t y = petal.y + (k * kArtRowTenths) / 10;
            for (uint8_t i = 0; i < n; i++)
            {
                uint8_t cell = (k == 0) ? (uint8_t)name[i] : (uint8_t)m.glyph;
                if (cell == kDaggerCell && !own)
                    cell = '+';
                const uint8_t w = cellWidth(font, cell);
                const int16_t x10 = petal.x * 10 + ((int16_t)(2 * i) - (n - 1)) * m.stepTenths / 2;
                vertex(font, (x10 + 5) / 10 - w / 2, y - font.height / 2, cell);
            }
        }
    }
    API_END();

    const int16_t right = kInputX1 - 2;
    for (uint8_t r = 0; r < 3; r++)
    {
        const int16_t w = textWidth(fontTiny, kCreature[2]);
        drawText(right - w, kCreatureY[r], fontTiny, kCreature[r], kScreenW);
    }
}

void cVjScreen::drawKeyboard()
{
    const VjConfig& cfg = *data->cfg;
    const int16_t keysRight = kKeysX + kKeyW * VjConfig::kKeyColumns;

    // filled keys: home position marks and the key being pressed
    for (uint8_t pad = 0; pad < VjConfig::kKeyRows * VjConfig::kKeyColumns; pad++)
    {
        bool pressed = pad == data->pressedKey;
        if (!pressed && !isMarked(cfg, pad))
            continue;
        int16_t x = kKeysX + (pad % VjConfig::kKeyColumns) * kKeyW;
        int16_t y = kKeysY + (pad / VjConfig::kKeyColumns) * kKeyH;
        API_COLOR(pressed ? cfg.selectColor : cfg.textColor);
        fillRect(x, y, x + kKeyW, y + kKeyH);
    }

    // grid
    API_COLOR(cfg.lineColor);
    beginLines();
    for (uint8_t r = 0; r <= VjConfig::kKeyRows; r++)
        line(kKeysX, kKeysY + r * kKeyH, keysRight, kKeysY + r * kKeyH);
    for (uint8_t r = 0; r < VjConfig::kKeyRows; r++)
    {
        const int16_t y0 = kKeysY + r * kKeyH;
        for (uint8_t c = 0; c <= VjConfig::kKeyColumns; c++)
        {
            // no line inside a wide key (two pads with the same special key)
            if (c > 0 && c < VjConfig::kKeyColumns && isSpecialKey(cfg.keys[r][c]) &&
                strcmp(cfg.keys[r][c], cfg.keys[r][c - 1]) == 0)
                continue;
            line(kKeysX + c * kKeyW, y0, kKeysX + c * kKeyW, y0 + kKeyH);
        }
    }
    endLines();

    // labels; Caps Lock in the select color (with its frame) while on
    for (uint8_t r = 0; r < VjConfig::kKeyRows; r++)
    {
        for (uint8_t c = 0; c < VjConfig::kKeyColumns; c++)
        {
            const uint8_t pad = r * VjConfig::kKeyColumns + c;
            const char* base = cfg.keys[r][c];
            const int16_t y = kKeysY + r * kKeyH + kKeyH / 2;
            const bool filled = isMarked(cfg, pad) || pad == data->pressedKey;
            if (isSpecialKey(base))
            {
                if (c > 0 && strcmp(cfg.keys[r][c - 1], base) == 0)
                    continue; // drawn with the first pad of the key
                uint8_t span = 1;
                while (c + span < VjConfig::kKeyColumns && strcmp(cfg.keys[r][c + span], base) == 0)
                    span++;
                const bool capsOn = data->caps && strcmp(base, "CAPS") == 0;
                if (capsOn)
                {
                    const int16_t x0 = kKeysX + c * kKeyW;
                    const int16_t y0 = kKeysY + r * kKeyH;
                    API_COLOR(cfg.selectColor);
                    beginLines();
                    outline(x0 + 1, y0 + 1, x0 + span * kKeyW - 1, y0 + kKeyH - 1);
                    endLines();
                }
                API_COLOR(filled ? cfg.backgroundColor : capsOn ? cfg.selectColor : cfg.textColor);
                drawCentered(kKeysX + c * kKeyW + span * kKeyW / 2, y, fontTiny, specialLabel(base));
                continue;
            }
            char label[VjConfig::kKeyLength];
            snprintf(label, sizeof(label), "%s", vjScreenKey(*data, pad));
            if (data->caps && !cfg.capsShowsShift && !data->shift && label[0] >= 'a' && label[0] <= 'z' &&
                label[1] == '\0')
                label[0] = (char)(label[0] - 'a' + 'A');
            API_COLOR(filled ? cfg.backgroundColor : cfg.textColor);
            drawCentered(kKeysX + c * kKeyW + kKeyW / 2, y, fontMain, label);
        }
    }
}

void cVjScreen::drawLeft()
{
    const VjConfig& cfg = *data->cfg;

    if (cfg.art)
    {
        API_COLOR(cfg.textColor);
        drawArt();
    }

    // input box and the return mark
    API_COLOR(cfg.lineColor);
    beginLines();
    outline(kInputX0, kInputY0, kInputX1, kInputY1);
    const int16_t my = (kInputY0 + kInputY1) / 2;
    line(382, my - 11, 382, my);
    line(382, my, 362, my);
    line(362, my, 368, my - 5);
    line(362, my, 368, my + 5);
    endLines();

    // input text: the end that fits, with a cursor
    char shown[VjScreenData::kInputLength + 2];
    uint8_t n = 0;
    for (uint8_t i = 0; i < data->inputLength && n < VjScreenData::kInputLength; i++)
        shown[n++] = data->input[i];
    shown[n++] = '_';
    shown[n] = '\0';
    const char* start = shown;
    const int16_t room = kInputX1 - kInputX0 - 8;
    while (*start && textWidth(fontMain, start) > room)
        start++;
    API_COLOR(cfg.textColor);
    drawText(kInputX0 + 4, my, fontMain, start, kInputX1 - 2);

    drawKeyboard();
}

void cVjScreen::drawRight()
{
    const VjConfig& cfg = *data->cfg;
    char heading[40];
    snprintf(heading, sizeof(heading), "> %s", cfg.heading);
    API_COLOR(cfg.textColor);
    drawText(kPaneTitleX, kPaneTitleY, fontMain, heading, kChatRight);

    const uint16_t total = data->chatCount + (data->chatBusy ? 1 : 0);
    uint16_t first = 0;
    if (total > VjScreenData::kChatRows)
    {
        uint16_t maxFirst = total - VjScreenData::kChatRows;
        first = data->chatScroll > maxFirst ? 0 : maxFirst - data->chatScroll;
    }
    for (uint8_t i = 0; i < VjScreenData::kChatRows; i++)
    {
        uint16_t index = first + i;
        if (index >= total)
            break;
        int16_t y = kChatFirstY + i * kChatStep;
        if (index >= data->chatCount)
        {
            API_COLOR(cfg.subTextColor);
            drawText(kChatX, y, fontMain, cfg.busy, kChatRight);
            break;
        }
        drawText(kChatX, y, fontMain, vjScreenChatLine(*data, index), kChatRight);
    }

    // scroll bar: outline and the visible part
    API_COLOR(cfg.lineColor);
    beginLines();
    outline(kScrollX, kScrollTop, kScrollX + kScrollW, kScrollBottom);
    endLines();
    const int16_t span = kScrollBottom - kScrollTop - 2;
    const uint16_t lines = total > kScrollMinLines ? total : kScrollMinLines;
    const uint16_t shown = total < VjScreenData::kChatRows ? VjScreenData::kChatRows : total > first + VjScreenData::kChatRows ? VjScreenData::kChatRows : total - first;
    int16_t y0 = kScrollTop + 1 + (int16_t)((int32_t)span * first / lines);
    int16_t y1 = kScrollTop + 1 + (int16_t)((int32_t)span * (first + shown) / lines);
    if (y1 < y0 + 4)
        y1 = y0 + 4;
    fillRect(kScrollX + 1, y0, kScrollX + kScrollW - 1, y1);
}

void cVjScreen::drawLabels()
{
    const VjConfig& cfg = *data->cfg;
    for (uint8_t i = 0; i < 8; i++)
    {
        const bool cancel = data->quitAsk && i == 6;
        const char* text = cancel ? cfg.cancel : cfg.labels[i];
        if (text[0] == '\0')
            continue;
        API_COLOR(!cancel && cfg.screenButtons[i] == vjActionQuit ? cfg.quitColor : cfg.textColor);
        drawCentered(kLabelStep * i + kLabelStep / 2, kLabelsY, fontMain, text);
    }
}
