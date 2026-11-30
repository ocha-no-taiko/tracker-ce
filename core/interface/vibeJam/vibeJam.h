#ifndef INTERFACE_VIBEJAM_VIBEJAM_H_
#define INTERFACE_VIBEJAM_VIBEJAM_H_

#include "core/modulesBase.h"
#include "elapsedMillis.h"
#include "vibeJam/vjConfig.h"

// †Vibe-Jamming† screen (TOMOE, Tusq's terminal): the pads are a keyboard,
// the send key sends the typed English prompt once as SysEx to tomoe-bridge
// on the Mac, and the LLM's reply comes back as SysEx and is shown in the
// chat pane (see vjConfig.h for the protocol). The Tracker's own sequencer
// is stopped while it is open.

// Called through the DAW Control receive hooks (fDawControl.cpp), which the
// USB MIDI handlers use for every control screen.
bool vjIsActive();
void vjReceiveUsbMidi(uint8_t status, uint8_t channel, uint8_t data1, uint8_t data2);
void vjReceiveUsbSysEx(const uint8_t* data, uint16_t length, bool complete);

class cVibeJam : public ModuleBase
{
  public:
    static constexpr uint8_t kPadCount = 48;

    virtual void update();
    virtual void start(uint32_t options);
    virtual void stop();

    virtual void initDisplayControls();
    virtual void destroyDisplayControls() {}

    cVibeJam() {}
    ~cVibeJam() {}

    void onButton(uint8_t button, uint8_t state);
    void onPad(uint8_t pad, uint8_t state);
    void onJog(int16_t value);

    // display (gVibeJam.cpp)
    void showScreen();
    void refreshPart(uint8_t part);
    void refreshAll();

  private:
    void sendCc(uint8_t cc, uint8_t value);
    void sendSysEx(uint8_t command, const char* text, uint8_t length);
    void handleIncoming(uint8_t status, uint8_t data1, uint8_t data2);
    void handleSysEx(const uint8_t* data, uint16_t length);
    void loadScreenFont();
    void restoreUiFont();

    void runAction(uint8_t action);
    void scrollChat(int16_t lines);
    void typeKey(uint8_t pad);
    void sendPrompt();
    void showPadLeds();
    void showNotice(const char* text);
    void exitScreen(bool openConfig);

    bool fontSwapped = false;
    bool ownFont = false;
    elapsedMillis noticeAge;
    uint8_t dirty = 0; // bit per VjScreenPart
    bool padLit[kPadCount] = {};

  public:
    hControl screenPart[5] = { -1, -1, -1, -1, -1 };
};

extern cVibeJam vibeJam;

#endif /* INTERFACE_VIBEJAM_VIBEJAM_H_ */
