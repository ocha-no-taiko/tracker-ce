#ifndef INTERFACE_VIBEJAM_VJCONFIG_H_
#define INTERFACE_VIBEJAM_VJCONFIG_H_

#include <stddef.h>
#include <stdint.h>

// Settings of the †Vibe-Jamming† screen (TOMOE, Tusq's terminal). Defaults
// are compiled in and can be overridden by /VibeJamControl.json on the SD
// card (sample: sd-card/VibeJamControl.json).
//
// Protocol with tomoe-bridge on the Mac (bridge/tomoe_bridge/protocol.py in
// the tomoe repository), all on controlChannel (ch12 by default):
//   both ways : CC helloCc, 127 = screen opened / bridge (re)started,
//               0 = screen closed. On 127 the bridge sends HELLO and BUSY.
//   texts     : SysEx F0 7D 56 4A <command> <ASCII> F7 (see VjSysEx).
//               7D = non-commercial manufacturer id, "VJ" (56 4A) marks the
//               messages as Vibe-Jamming's. At most 128 bytes per message.

enum VjSysEx : uint8_t
{
    // Tracker -> bridge
    vjSysExPrompt = 0x01, // text: the whole prompt, sent once on the send key
    // bridge -> Tracker
    vjSysExReply = 0x02,  // text: the LLM's reply
    vjSysExBusy = 0x03,   // text: "1" = the LLM is answering, "0" = idle
    vjSysExNotice = 0x04, // text: short message for the title bar
    vjSysExHello = 0x05,  // text: bridge name (marks the link as up)
    vjSysExClear = 0x06,  // clears the conversation
};

// What a button can do ("bindings" and "screenButtons" in the JSON)
enum VjAction : uint8_t
{
    vjActionNone = 0,
    vjActionQuit,   // asks first; a second press leaves the screen
    vjActionConfig, // leaves the screen and opens the Tracker's Config
    vjActionClear,  // clears the conversation on the screen
    vjActionScrollUp,
    vjActionScrollDown,
    vjActionCount
};

struct VjConfig
{
    static constexpr uint8_t kBindings = 12;
    static constexpr uint8_t kKeyRows = 4;
    static constexpr uint8_t kKeyColumns = 12;
    static constexpr uint8_t kKeyLength = 6; // "BS", "CAPS", "SP" or one character
    static constexpr uint8_t kMarkedKeys = 4;

    uint8_t controlChannel; // 1..16
    uint8_t helloCc;

    // A press of button `button` (with Shift when `shift`) runs `action`.
    struct Binding
    {
        uint8_t button;
        bool shift;
        uint8_t action;
    };
    Binding bindings[kBindings];
    uint8_t bindingCount;
    uint8_t screenButtons[8]; // action of the buttons under the screen
    uint8_t sendButton;       // sends the prompt
    uint8_t exitButton;       // Shift + this leaves the screen at once

    // Texts. UTF-8; ASCII and the dagger "†" are drawn, others show as '?'.
    char fontPath[48];
    char title[24];   // "†mimizu"
    char heading[32]; // "†Vibe-Jamming†" (title bar and chat pane)
    char labels[8][12];
    char youName[16];
    char aiName[16];
    char waiting[40];
    char busy[40];
    char quitAsk[48];
    char cancel[12];

    // Keyboard on the pads: 4 rows x 12 keys, top row first.
    char keys[kKeyRows][kKeyColumns][kKeyLength];
    char shiftKeys[kKeyRows][kKeyColumns][kKeyLength];
    bool capsShowsShift; // Caps Lock locks the whole second row set (as in the design)
    uint8_t markedKeys[kMarkedKeys]; // pads drawn filled (home position)
    uint8_t markedCount;
    uint8_t ledKey;    // 0..31
    uint8_t ledMarked;
    uint8_t ledPressed;

    bool art; // draw the †mimizu art above the input box

    uint32_t backgroundColor; // 0xRRGGBB
    uint32_t textColor;
    uint32_t subTextColor;
    uint32_t lineColor;
    uint32_t selectColor;
    uint32_t quitColor;

    bool loadedFromSd;
};

extern VjConfig vjConfig;

void vjConfigSetDefaults(VjConfig& cfg);

// Parses JSON text into cfg. Unknown keys are ignored; keys that are present
// override the current values. Returns false on a syntax error.
bool vjConfigParse(const char* json, size_t len, VjConfig& cfg);

// Resets to defaults, then applies /VibeJamControl.json when it exists.
void vjConfigLoad();

// Action for a button press, or vjActionNone.
uint8_t vjConfigAction(const VjConfig& cfg, uint8_t button, bool shift);

#endif /* INTERFACE_VIBEJAM_VJCONFIG_H_ */
