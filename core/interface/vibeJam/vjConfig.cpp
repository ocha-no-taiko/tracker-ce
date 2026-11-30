// The 1 MB flash is nearly full; settings are read once when the screen opens.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

#include "vibeJam/vjConfig.h"

#include <string.h>

#include "SdTextFile.h"
#include "TrackerImpl.h"
#include "cr_section_macros.h"
#include "core/interfaceDefs.h"
#include "dawControl/miniJson.h"

// External RAM: the texts and the key map make the settings large.
__NOINIT(EXTERNAL_RAM) VjConfig vjConfig;

static constexpr const char* kConfigPath = "/VibeJamControl.json";

__NOINIT(EXTERNAL_RAM) static char s_jsonBuffer[8192];
__NOINIT(EXTERNAL_RAM) static VjConfig s_parsed;

namespace
{
using namespace miniJson;

#define VJ_DAGGER "\xE2\x80\xA0"

template <size_t N>
void copyText(char (&dst)[N], const char* src)
{
    strncpy(dst, src, N - 1);
    dst[N - 1] = '\0';
}

constexpr const char* kActionNames[vjActionCount] = {
    "none", "quit", "config", "clear", "scrollUp", "scrollDown",
};

uint8_t actionFromName(const char* name)
{
    for (uint8_t i = 0; i < vjActionCount; i++)
    {
        if (strcmp(kActionNames[i], name) == 0)
            return i;
    }
    return vjActionNone;
}

bool buttonFromName(const char* name, uint8_t& out)
{
    for (const ButtonName& b : kButtonNames)
    {
        if (strcmp(b.name, name) == 0)
        {
            out = b.id;
            return true;
        }
    }
    return false;
}

void addBinding(VjConfig& cfg, uint8_t button, bool shift, uint8_t action)
{
    for (uint8_t i = 0; i < cfg.bindingCount; i++)
    {
        if (cfg.bindings[i].button == button && cfg.bindings[i].shift == shift)
        {
            cfg.bindings[i].action = action;
            return;
        }
    }
    if (cfg.bindingCount < VjConfig::kBindings)
        cfg.bindings[cfg.bindingCount++] = { button, shift, action };
}

// "Left", "Shift+Left", ...
bool parseKeyName(const char* key, uint8_t& button, bool& shift)
{
    shift = strncmp(key, "Shift+", 6) == 0;
    return buttonFromName(shift ? key + 6 : key, button);
}

void readAction(Reader& r, uint8_t& out)
{
    char name[16];
    if (r.peek('"') && r.readString(name, sizeof(name)))
        out = actionFromName(name);
    else if (r.readNull())
        out = vjActionNone;
    else
        r.skipValue();
}

void readBrightness(Reader& r, uint8_t& out)
{
    int v;
    if (r.readInt(v))
        out = clampU8(v, 0, 31);
    else
        r.skipValue();
}

void readBool(Reader& r, bool& out)
{
    r.skipWs();
    if (r.pos + 4 <= r.len && strncmp(r.json + r.pos, "true", 4) == 0)
    {
        out = true;
        r.pos += 4;
    }
    else if (r.pos + 5 <= r.len && strncmp(r.json + r.pos, "false", 5) == 0)
    {
        out = false;
        r.pos += 5;
    }
    else
    {
        r.skipValue();
    }
}

// [["1", "2", ...], ...] (4 rows of 12 keys)
void readKeyRows(Reader& r, char (&keys)[VjConfig::kKeyRows][VjConfig::kKeyColumns][VjConfig::kKeyLength])
{
    if (!r.match('['))
    {
        r.skipValue();
        return;
    }
    uint8_t row = 0;
    while (!r.peek(']') && r.pos < r.len && !r.error)
    {
        if (row < VjConfig::kKeyRows)
            readTextArray(r, keys[row]);
        else
            r.skipValue();
        row++;
        r.match(',');
    }
    r.match(']');
}

void readMarked(Reader& r, VjConfig& cfg)
{
    if (!r.match('['))
    {
        r.skipValue();
        return;
    }
    cfg.markedCount = 0;
    while (!r.peek(']') && r.pos < r.len && !r.error)
    {
        int v;
        if (r.readInt(v))
        {
            if (v >= 0 && v < 48 && cfg.markedCount < VjConfig::kMarkedKeys)
                cfg.markedKeys[cfg.markedCount++] = (uint8_t)v;
        }
        else
        {
            r.skipValue();
        }
        r.match(',');
    }
    r.match(']');
}
} // namespace

//==============================================================================
void vjConfigSetDefaults(VjConfig& cfg)
{
    memset(&cfg, 0, sizeof(cfg));

    // ch16 Live Tracker, ch15 Q.T.R.L., ch14 Q-4, ch13 SOTI
    cfg.controlChannel = 12;
    cfg.helloCc = 119;

    addBinding(cfg, interfaceButtonConfig, false, vjActionConfig);
    addBinding(cfg, interfaceButtonDelete, false, vjActionQuit);
    addBinding(cfg, interfaceButtonUp, false, vjActionScrollUp);
    addBinding(cfg, interfaceButtonDown, false, vjActionScrollDown);
    addBinding(cfg, interfaceButtonDelete, true, vjActionClear);

    memset(cfg.screenButtons, vjActionNone, sizeof(cfg.screenButtons));
    cfg.screenButtons[7] = vjActionQuit;
    cfg.sendButton = interfaceButtonPlay;
    cfg.exitButton = interfaceButtonConfig;

    copyText(cfg.fontPath, "/VibeJam.ptfont");
    copyText(cfg.title, VJ_DAGGER "mimizu");
    copyText(cfg.heading, VJ_DAGGER "Vibe-Jamming" VJ_DAGGER);
    copyText(cfg.labels[7], "QUIT");
    copyText(cfg.youName, "you");
    copyText(cfg.aiName, "m!m!z");
    copyText(cfg.waiting, "Waiting for tomoe-bridge...");
    copyText(cfg.busy, "m!m!z is listening...");
    copyText(cfg.quitAsk, "Press QUIT again to leave " VJ_DAGGER "Vibe-Jamming" VJ_DAGGER);
    copyText(cfg.cancel, "Cancel");

    // The design: a JIS-like layout, Caps Lock shows the second set.
    static constexpr const char* kKeys[VjConfig::kKeyRows][VjConfig::kKeyColumns] = {
        { "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "BS", "BS" },
        { "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", ";", ":" },
        { "a", "s", "d", "f", "g", "h", "j", "k", "l", "-", "CAPS", "CAPS" },
        { "z", "x", "c", "v", "b", "n", "m", ",", ".", "/", "SP", "SP" },
    };
    static constexpr const char* kShiftKeys[VjConfig::kKeyRows][VjConfig::kKeyColumns] = {
        { "!", "\"", "#", "$", "%", "&", "'", "(", ")", "0", "BS", "BS" },
        { "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "+", "*" },
        { "A", "S", "D", "F", "G", "H", "J", "K", "L", "=", "CAPS", "CAPS" },
        { "Z", "X", "C", "V", "B", "N", "M", "<", ">", "?", "SP", "SP" },
    };
    for (uint8_t r = 0; r < VjConfig::kKeyRows; r++)
    {
        for (uint8_t c = 0; c < VjConfig::kKeyColumns; c++)
        {
            copyText(cfg.keys[r][c], kKeys[r][c]);
            copyText(cfg.shiftKeys[r][c], kShiftKeys[r][c]);
        }
    }
    cfg.capsShowsShift = true;
    cfg.markedKeys[0] = 2 * VjConfig::kKeyColumns + 3; // f
    cfg.markedKeys[1] = 2 * VjConfig::kKeyColumns + 6; // j
    cfg.markedCount = 2;
    cfg.ledKey = 3;
    cfg.ledMarked = 16;
    cfg.ledPressed = 31;

    cfg.art = true;

    cfg.backgroundColor = 0x121212;
    cfg.textColor = 0xFFFFFF;
    cfg.subTextColor = 0x9A9A9A;
    cfg.lineColor = 0xFFFFFF;
    cfg.selectColor = 0xFFFF00;
    cfg.quitColor = 0xFF0000;

    cfg.loadedFromSd = false;
}

bool vjConfigParse(const char* json, size_t len, VjConfig& cfg)
{
    Reader r{ json, len, 0, false };

    readObject(r, [&](const char* key) {
        if (strcmp(key, "controlChannel") == 0)
        {
            int v;
            if (r.readInt(v))
                cfg.controlChannel = clampU8(v, 1, 16);
            else
                r.skipValue();
        }
        else if (strcmp(key, "helloCc") == 0)
        {
            int v;
            if (r.readInt(v))
                cfg.helloCc = clampU8(v, 0, 127);
            else
                r.skipValue();
        }
        else if (strcmp(key, "bindings") == 0)
        {
            // the JSON list replaces the built-in one
            bool first = true;
            readObject(r, [&](const char* k) {
                if (first)
                {
                    cfg.bindingCount = 0;
                    first = false;
                }
                uint8_t button;
                bool shift;
                uint8_t action = vjActionNone;
                readAction(r, action);
                if (parseKeyName(k, button, shift))
                    addBinding(cfg, button, shift, action);
            });
        }
        else if (strcmp(key, "screenButtons") == 0)
        {
            if (!r.match('['))
            {
                r.skipValue();
                return;
            }
            uint8_t i = 0;
            while (!r.peek(']') && r.pos < r.len && !r.error)
            {
                uint8_t action = vjActionNone;
                readAction(r, action);
                if (i < 8)
                    cfg.screenButtons[i] = action;
                i++;
                r.match(',');
            }
            r.match(']');
        }
        else if (strcmp(key, "sendButton") == 0)
            readButton(r, cfg.sendButton);
        else if (strcmp(key, "exitButton") == 0)
            readButton(r, cfg.exitButton);
        else if (strcmp(key, "labels") == 0)
            readTextArray(r, cfg.labels);
        else if (strcmp(key, "keyboard") == 0)
        {
            readObject(r, [&](const char* k) {
                if (strcmp(k, "rows") == 0)
                    readKeyRows(r, cfg.keys);
                else if (strcmp(k, "shiftRows") == 0)
                    readKeyRows(r, cfg.shiftKeys);
                else if (strcmp(k, "capsShowsShift") == 0)
                    readBool(r, cfg.capsShowsShift);
                else if (strcmp(k, "marked") == 0)
                    readMarked(r, cfg);
                else if (strcmp(k, "ledKey") == 0)
                    readBrightness(r, cfg.ledKey);
                else if (strcmp(k, "ledMarked") == 0)
                    readBrightness(r, cfg.ledMarked);
                else if (strcmp(k, "ledPressed") == 0)
                    readBrightness(r, cfg.ledPressed);
                else
                    r.skipValue();
            });
        }
        else if (strcmp(key, "screen") == 0)
        {
            readObject(r, [&](const char* k) {
                if (strcmp(k, "font") == 0)
                    readText(r, cfg.fontPath);
                else if (strcmp(k, "title") == 0)
                    readText(r, cfg.title);
                else if (strcmp(k, "heading") == 0)
                    readText(r, cfg.heading);
                else if (strcmp(k, "youName") == 0)
                    readText(r, cfg.youName);
                else if (strcmp(k, "aiName") == 0)
                    readText(r, cfg.aiName);
                else if (strcmp(k, "waiting") == 0)
                    readText(r, cfg.waiting);
                else if (strcmp(k, "busy") == 0)
                    readText(r, cfg.busy);
                else if (strcmp(k, "quitAsk") == 0)
                    readText(r, cfg.quitAsk);
                else if (strcmp(k, "cancel") == 0)
                    readText(r, cfg.cancel);
                else if (strcmp(k, "art") == 0)
                    readBool(r, cfg.art);
                else if (strcmp(k, "colors") == 0)
                {
                    readObject(r, [&](const char* c) {
                        if (strcmp(c, "background") == 0)
                            readColor(r, cfg.backgroundColor);
                        else if (strcmp(c, "text") == 0)
                            readColor(r, cfg.textColor);
                        else if (strcmp(c, "subText") == 0)
                            readColor(r, cfg.subTextColor);
                        else if (strcmp(c, "line") == 0)
                            readColor(r, cfg.lineColor);
                        else if (strcmp(c, "select") == 0)
                            readColor(r, cfg.selectColor);
                        else if (strcmp(c, "quit") == 0)
                            readColor(r, cfg.quitColor);
                        else
                            r.skipValue();
                    });
                }
                else
                    r.skipValue();
            });
        }
        else
            r.skipValue();
    });

    return !r.error;
}

void vjConfigLoad()
{
    vjConfigSetDefaults(vjConfig);

    FileSystem* fs = TrackerImpl::getInstance()->getPlatform()->getFileSystem();
    if (fs == nullptr || !fs->isSdCardInserted() || !fs->exists(kConfigPath))
        return;

    size_t bytesRead = 0;
    if (!SdTextFile::readAll(fs, kConfigPath, s_jsonBuffer, sizeof(s_jsonBuffer), &bytesRead))
        return;

    s_parsed = vjConfig;
    if (vjConfigParse(s_jsonBuffer, bytesRead, s_parsed))
    {
        s_parsed.loadedFromSd = true;
        vjConfig = s_parsed;
    }
}

uint8_t vjConfigAction(const VjConfig& cfg, uint8_t button, bool shift)
{
    for (uint8_t i = 0; i < cfg.bindingCount; i++)
    {
        if (cfg.bindings[i].button == button && cfg.bindings[i].shift == shift)
            return cfg.bindings[i].action;
    }
    if (!shift && button <= interfaceButton7)
        return cfg.screenButtons[button - interfaceButton0];
    return vjActionNone;
}
