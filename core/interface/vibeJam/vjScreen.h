#ifndef INTERFACE_VIBEJAM_VJSCREEN_H_
#define INTERFACE_VIBEJAM_VJSCREEN_H_

#include "displayControls.h"
#include "vibeJam/vjConfig.h"

// The †Vibe-Jamming† screen: one display control per part, so a new reply
// only rebuilds the chat pane. Layout follows the design (Tracker UI mockup,
// same grid as the Q.T.R.L. chat tab) on the 800 x 480 screen.

enum VjScreenPart : uint8_t
{
    vjScreenBackground = 0, // fill, frame, title, title line, divider
    vjScreenHeader,         // "> heading" and the notice in the title bar
    vjScreenLeft,           // art, input box, keyboard
    vjScreenRight,          // chat pane
    vjScreenLabels,         // QUIT (and Cancel while asking)
    vjScreenPartCount
};

struct VjScreenData
{
    static constexpr uint8_t kNoticeLength = 48;
    static constexpr uint16_t kMaxChatLines = 200;
    static constexpr uint8_t kChatLineLength = 48;
    static constexpr uint8_t kInputLength = 120; // one SysEx (128 bytes)
    static constexpr uint8_t kChatRows = 16;     // visible chat lines

    const VjConfig* cfg;
    bool ownFont; // VibeJam.ptfont is loaded (otherwise the UI font is used)

    bool connected;
    bool quitAsk; // QUIT was pressed once
    char notice[kNoticeLength];

    // Chat: wrapped lines in a ring (oldest dropped first)
    uint16_t chatStart;
    uint16_t chatCount;
    uint16_t chatScroll; // lines scrolled up from the newest
    bool chatBusy;
    char chat[kMaxChatLines][kChatLineLength];

    char input[kInputLength + 1];
    uint8_t inputLength;
    bool caps;
    bool shift;
    int8_t pressedKey; // pad being held, -1 = none
};

void vjScreenReset(VjScreenData& data);

// Chat: adds a message ("speaker:" line, the text wrapped to the pane, a
// blank line).
void vjScreenChatAdd(VjScreenData& data, const char* speaker, const char* text);
void vjScreenChatClear(VjScreenData& data);
const char* vjScreenChatLine(const VjScreenData& data, uint16_t index);

// True when the keyboard shows the second set (Shift held, or Caps Lock on
// with capsShowsShift).
bool vjScreenSecondSet(const VjScreenData& data);

// Text of the key on a pad (pads 0..47, top row first) in the set shown.
// Special keys are "BS", "CAPS" and "SP".
const char* vjScreenKey(const VjScreenData& data, uint8_t pad);

class cVjScreen : public cDisplayControl
{
  public:
    cVjScreen(strControlProperties* properties = nullptr);
    virtual ~cVjScreen() {}

    virtual void update();

    virtual void setStyle(uint32_t style) { this->style = style; }
    virtual void setText(const char* text) { this->text = text; }
    // The part and the data are fixed when the control is made: a module
    // that was just left can still poke its old handles (Config does).
    virtual void setValue(int) {}
    virtual void setColors(const uint32_t* colors) { this->colors = colors; }
    virtual void setData(void*) {}

  private:
    const VjScreenData* data = nullptr;

    void drawBackground();
    void drawHeader();
    void drawLeft();
    void drawRight();
    void drawLabels();
    void drawArt();
    void drawKeyboard();
};

#endif /* INTERFACE_VIBEJAM_VJSCREEN_H_ */
