// Runs only while the screen is open; built small to save flash.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

#include "vibeJam/vibeJam.h"

#include <stdio.h>
#include <string.h>

#include "mtPadsBacklight.h"
#include "mtSequencer.h"

#include "Platform.h"
#include "ThemeManager.h"
#include "TrackerImpl.h"
#include "cr_section_macros.h"
#include "core/interface.h"
#include "core/songTimer.h"
#include "vibeJam/vjScreen.h"

cVibeJam vibeJam;
static cVibeJam* VJ = &vibeJam;

extern VjScreenData vjScreenData; // gVibeJam.cpp
static VjScreenData& D = vjScreenData;

//==============================================================================
// Incoming USB MIDI, queued by the receive handlers (they may run from the
// audio callback) and handled in update(), as on the other control screens.
namespace
{
struct MidiEvent
{
    uint8_t status;
    uint8_t data1;
    uint8_t data2;
};

constexpr uint8_t kQueueSize = 32; // power of two
MidiEvent s_queue[kQueueSize];
volatile uint8_t s_queueHead = 0;
volatile uint8_t s_queueTail = 0;
volatile bool s_active = false;

inline void compilerBarrier()
{
    __asm volatile("" ::: "memory");
}

// Complete SysEx messages from the bridge: F0 7D 56 4A <command> <text> F7
constexpr uint8_t kSysExSlots = 32; // power of two
constexpr uint8_t kSysExLength = 128;
struct SysExMessage
{
    uint8_t length;
    uint8_t data[kSysExLength];
};
__NOINIT(EXTERNAL_RAM) SysExMessage s_sysEx[kSysExSlots];
volatile uint8_t s_sysExHead = 0;
volatile uint8_t s_sysExTail = 0;
__NOINIT(EXTERNAL_RAM) SysExMessage s_sysExPart;
bool s_sysExTooLong = false;

constexpr uint8_t kSysExHeader[4] = { 0xF0, 0x7D, 0x56, 0x4A };
constexpr uint32_t kNoticeMs = 6000;

bool shiftHeld()
{
    return mtInterface.getPlatform()->getButtons()->isButtonPressed(interfaceButtonShift);
}

template <size_t N>
void copyText(char (&dst)[N], const char* src)
{
    snprintf(dst, N, "%s", src);
}
} // namespace

bool vjIsActive()
{
    return s_active;
}

void vjReceiveUsbMidi(uint8_t status, uint8_t channel, uint8_t data1, uint8_t data2)
{
    if (channel != vjConfig.controlChannel)
        return;
    uint8_t head = s_queueHead;
    uint8_t next = (head + 1) & (kQueueSize - 1);
    if (next == s_queueTail)
        return; // full: drop
    s_queue[head] = { status, data1, data2 };
    compilerBarrier();
    s_queueHead = next;
}

void vjReceiveUsbSysEx(const uint8_t* data, uint16_t length, bool complete)
{
    for (uint16_t i = 0; i < length; i++)
    {
        if (s_sysExPart.length < kSysExLength)
            s_sysExPart.data[s_sysExPart.length++] = data[i];
        else
            s_sysExTooLong = true;
    }
    if (!complete)
        return;

    bool ours = !s_sysExTooLong && s_sysExPart.length >= 6 &&
                memcmp(s_sysExPart.data, kSysExHeader, sizeof(kSysExHeader)) == 0;
    uint8_t head = s_sysExHead;
    uint8_t next = (head + 1) & (kSysExSlots - 1);
    if (ours && next != s_sysExTail)
    {
        s_sysEx[head] = s_sysExPart;
        compilerBarrier();
        s_sysExHead = next;
    }
    s_sysExPart.length = 0;
    s_sysExTooLong = false;
}

//==============================================================================
static void functButton(uint8_t button, uint8_t state)
{
    VJ->onButton(button, state);
}

static void functPads(uint8_t pad, uint8_t state, [[maybe_unused]] int16_t velo)
{
    VJ->onPad(pad, state);
}

static void functJog(int16_t value)
{
    VJ->onJog(value);
}

//==============================================================================
void cVibeJam::start([[maybe_unused]] uint32_t options)
{
    vjConfigLoad();

    if (!sequencer.isStop())
        sequencer.stop();

    D.cfg = &vjConfig;
    // The conversation and the typed text stay while the screen is closed
    // and opened again; the link state is learned again.
    D.connected = false;
    D.quitAsk = false;
    D.notice[0] = '\0';
    D.chatBusy = false;
    D.shift = false;
    D.pressedKey = -1;
    memset(padLit, 0, sizeof(padLit));

    songTimer.hide();
    loadScreenFont();

    for (uint8_t i = 0; i < interfaceButtonsCount; i++)
        ip->setButtonObj(i, functButton);
    ip->setPotObj(interfacePot0, functJog, false);
    ip->setPadsGlobal(functPads);

    s_queueTail = s_queueHead;
    s_sysExTail = s_sysExHead;
    s_sysExPart.length = 0;
    s_sysExTooLong = false;
    s_active = true;

    padsBacklight.clearGlobalPads(1, 1, 0);
    showScreen();
    showPadLeds();

    // Tells the bridge the screen is open (it answers with HELLO).
    sendCc(vjConfig.helloCc, 127);
    moduleRefresh = 1;
}

void cVibeJam::stop()
{
    sendCc(vjConfig.helloCc, 0);
    s_active = false;
    padsBacklight.clearGlobalPads(1, 1, 0);
    restoreUiFont();
    songTimer.show();
    moduleRefresh = 0;
}

// VibeJam.ptfont replaces the UI font while the screen is open.
void cVibeJam::loadScreenFont()
{
    ownFont = false;
    fontSwapped = false;
    const char* path = vjConfig.fontPath;
    FileSystem* fs = platform->getFileSystem();
    if (path[0] == '\0' || fs == nullptr || !fs->isSdCardInserted() || !fs->exists(path))
        return;

    // A file that fails half way may have replaced some of the UI fonts.
    fontSwapped = true;
    ownFont = display.loadCustomFontFromSD(fs, path);
    if (!ownFont)
        restoreUiFont();
}

void cVibeJam::restoreUiFont()
{
    if (!fontSwapped)
        return;
    fontSwapped = false;
    ownFont = false;
    ThemeManager::applyFont(ThemeManager::getCurrentFontIndex());
}

void cVibeJam::update()
{
    for (uint8_t n = 0; n < kQueueSize && s_queueTail != s_queueHead; n++)
    {
        uint8_t tail = s_queueTail;
        MidiEvent ev = s_queue[tail];
        compilerBarrier();
        s_queueTail = (tail + 1) & (kQueueSize - 1);
        handleIncoming(ev.status, ev.data1, ev.data2);
    }
    for (uint8_t n = 0; n < kSysExSlots && s_sysExTail != s_sysExHead; n++)
    {
        uint8_t tail = s_sysExTail;
        compilerBarrier();
        handleSysEx(s_sysEx[tail].data, s_sysEx[tail].length);
        compilerBarrier();
        s_sysExTail = (tail + 1) & (kSysExSlots - 1);
    }

    if (D.notice[0] != '\0' && noticeAge > kNoticeMs)
    {
        D.notice[0] = '\0';
        dirty |= 1 << vjScreenHeader;
    }

    if (dirty)
    {
        for (uint8_t part = 0; part < vjScreenPartCount; part++)
        {
            if (dirty & (1 << part))
                refreshPart(part);
        }
        dirty = 0;
        display.synchronizeRefresh();
    }
}

//==============================================================================
void cVibeJam::sendCc(uint8_t cc, uint8_t value)
{
    if (cc > 127)
        return;
    platform->getUsbMidi()->sendControlChange(cc, value, vjConfig.controlChannel);
}

void cVibeJam::sendSysEx(uint8_t command, const char* text, uint8_t length)
{
    uint8_t message[6 + VjScreenData::kInputLength];
    if (length > VjScreenData::kInputLength)
        length = VjScreenData::kInputLength;
    memcpy(message, kSysExHeader, sizeof(kSysExHeader));
    message[4] = command;
    for (uint8_t i = 0; i < length; i++)
        message[5 + i] = (uint8_t)text[i] & 0x7F;
    message[5 + length] = 0xF7;
    platform->getUsbMidi()->sendSysEx(message, 6 + length);
}

void cVibeJam::handleIncoming(uint8_t status, uint8_t data1, uint8_t data2)
{
    if (status == 0xB0 && data1 == vjConfig.helloCc && data2 > 0)
    {
        // The bridge (re)started: answer so it sends its state again.
        sendCc(vjConfig.helloCc, 127);
    }
}

void cVibeJam::showNotice(const char* text)
{
    copyText(D.notice, text);
    noticeAge = 0;
    dirty |= 1 << vjScreenHeader;
}

// F0 7D 56 4A <command> <ASCII text> F7 (see VjSysEx)
void cVibeJam::handleSysEx(const uint8_t* data, uint16_t length)
{
    if (length < 6 || data[length - 1] != 0xF7)
        return;

    const uint8_t command = data[4];
    char text[kSysExLength];
    uint8_t n = 0;
    for (uint16_t i = 5; i + 1 < length && n + 1u < sizeof(text); i++)
    {
        uint8_t c = data[i];
        text[n++] = (c >= 0x20 && c < 0x7F) ? (char)c : ' ';
    }
    text[n] = '\0';

    if (!D.connected)
    {
        D.connected = true;
        dirty |= 1 << vjScreenHeader;
    }

    switch (command)
    {
        case vjSysExHello: dirty |= 1 << vjScreenHeader; break;
        case vjSysExReply:
            vjScreenChatAdd(D, vjConfig.aiName, text);
            dirty |= 1 << vjScreenRight;
            break;
        case vjSysExBusy:
            D.chatBusy = (text[0] == '1');
            if (D.chatBusy)
                D.chatScroll = 0;
            dirty |= 1 << vjScreenRight;
            break;
        case vjSysExNotice: showNotice(text); break;
        case vjSysExClear:
            vjScreenChatClear(D);
            dirty |= 1 << vjScreenRight;
            break;
        default: break;
    }
}

//==============================================================================
void cVibeJam::onButton(uint8_t button, uint8_t state)
{
    if (state != buttonPress && state != buttonRelease)
        return;
    const VjConfig& cfg = vjConfig;
    const bool press = (state == buttonPress);

    // Shift shows the second set of keys while held.
    if (button == interfaceButtonShift)
    {
        if (D.shift != press)
        {
            D.shift = press;
            dirty |= 1 << vjScreenLeft;
        }
        return;
    }
    if (!press)
        return;

    const bool shift = shiftHeld();

    // Shift + exit button always leaves the screen, whatever the JSON says.
    if (shift && button == cfg.exitButton)
    {
        exitScreen(false);
        return;
    }

    const uint8_t action = vjConfigAction(cfg, button, shift);

    // A pending QUIT: QUIT again leaves, anything else cancels.
    if (D.quitAsk)
    {
        D.quitAsk = false;
        dirty |= (1 << vjScreenHeader) | (1 << vjScreenLabels);
        if (action == vjActionQuit)
            exitScreen(false);
        return;
    }

    if (button == cfg.sendButton && !shift)
    {
        sendPrompt();
        return;
    }

    runAction(action);
}

void cVibeJam::runAction(uint8_t action)
{
    switch (action)
    {
        case vjActionQuit:
            D.quitAsk = true;
            dirty |= (1 << vjScreenHeader) | (1 << vjScreenLabels);
            break;
        case vjActionConfig: exitScreen(true); break;
        case vjActionClear:
            vjScreenChatClear(D);
            dirty |= 1 << vjScreenRight;
            break;
        case vjActionScrollUp: scrollChat(1); break;
        case vjActionScrollDown: scrollChat(-1); break;
        default: break;
    }
}

// lines > 0 scrolls towards older lines
void cVibeJam::scrollChat(int16_t lines)
{
    int32_t scroll = (int32_t)D.chatScroll + lines;
    uint16_t total = D.chatCount + (D.chatBusy ? 1 : 0);
    int32_t maxScroll = total > VjScreenData::kChatRows ? total - VjScreenData::kChatRows : 0;
    if (scroll < 0)
        scroll = 0;
    if (scroll > maxScroll)
        scroll = maxScroll;
    if (scroll == D.chatScroll)
        return;
    D.chatScroll = (uint16_t)scroll;
    dirty |= 1 << vjScreenRight;
}

void cVibeJam::onJog(int16_t value)
{
    // right = towards the newest line
    if (value != 0)
        scrollChat(-value);
}

//==============================================================================
void cVibeJam::onPad(uint8_t pad, uint8_t state)
{
    if (pad >= kPadCount || (state != 0 && state != 1))
        return;
    if (state == 1)
    {
        if (D.quitAsk)
        {
            D.quitAsk = false;
            dirty |= (1 << vjScreenHeader) | (1 << vjScreenLabels);
        }
        D.pressedKey = (int8_t)pad;
        typeKey(pad);
        showPadLeds();
    }
    else
    {
        if (D.pressedKey == (int8_t)pad)
            D.pressedKey = -1;
        showPadLeds();
    }
    dirty |= 1 << vjScreenLeft;
}

void cVibeJam::typeKey(uint8_t pad)
{
    D.shift = shiftHeld();
    const char* key = vjScreenKey(D, pad);
    if (strcmp(key, "BS") == 0)
    {
        if (D.inputLength > 0)
            D.input[--D.inputLength] = '\0';
        return;
    }
    if (strcmp(key, "CAPS") == 0)
    {
        D.caps = !D.caps;
        return;
    }
    const char* add = strcmp(key, "SP") == 0 ? " " : key;
    const bool upper = D.caps && !vjConfig.capsShowsShift && !D.shift;
    for (const char* p = add; *p && D.inputLength < VjScreenData::kInputLength; p++)
    {
        char c = *p;
        if (upper && c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
        if ((uint8_t)c < 0x20 || (uint8_t)c >= 0x7F)
            continue; // the bridge and the screen take ASCII only
        D.input[D.inputLength++] = c;
    }
    D.input[D.inputLength] = '\0';
}

// The whole prompt goes out in one SysEx; it is shown at once as "you:".
void cVibeJam::sendPrompt()
{
    uint8_t start = 0;
    while (start < D.inputLength && D.input[start] == ' ')
        start++;
    if (start == D.inputLength)
        return;
    if (!D.connected)
    {
        showNotice(vjConfig.waiting);
        return;
    }
    sendSysEx(vjSysExPrompt, D.input + start, D.inputLength - start);
    vjScreenChatAdd(D, vjConfig.youName, D.input + start);
    D.inputLength = 0;
    D.input[0] = '\0';
    dirty |= (1 << vjScreenLeft) | (1 << vjScreenRight);
}

// The keyboard on the pads: dim keys, brighter home position and Caps Lock.
void cVibeJam::showPadLeds()
{
    const VjConfig& cfg = vjConfig;
    for (uint8_t pad = 0; pad < kPadCount; pad++)
    {
        const char* key = cfg.keys[pad / VjConfig::kKeyColumns][pad % VjConfig::kKeyColumns];
        uint8_t level = key[0] != '\0' ? cfg.ledKey : 0;
        for (uint8_t i = 0; i < cfg.markedCount; i++)
        {
            if (cfg.markedKeys[i] == pad)
                level = cfg.ledMarked;
        }
        if (D.caps && strcmp(key, "CAPS") == 0)
            level = cfg.ledMarked;
        if (D.pressedKey == (int8_t)pad)
            level = cfg.ledPressed;
        if (level > 0)
        {
            padsBacklight.setFrontLayer(1, level, pad);
            padLit[pad] = true;
        }
        else if (padLit[pad])
        {
            padsBacklight.setFrontLayer(0, 0, pad);
            padLit[pad] = false;
        }
    }
}

void cVibeJam::exitScreen(bool openConfig)
{
    if (openConfig)
    {
        uint8_t button = interfaceButtonConfig;
        eventFunct(eventSwitchModule, this, &button, 0);
        return;
    }
    hModule prev = mtInterface.getPreviousModule();
    if (prev == nullptr || prev == this)
    {
        uint8_t button = interfaceButtonPattern;
        eventFunct(eventSwitchModule, this, &button, 0);
    }
    else
    {
        eventFunct(eventSwitchToPreviousModule, this, 0, 0);
    }
}
