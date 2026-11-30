// Runs only while the screen is open; built small to save flash.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

#include "vibeJam/vibeJam.h"

#include <string.h>

#include "cr_section_macros.h"
#include "vibeJam/vjScreen.h"

// What the screen shows; the display controls keep a pointer to it.
__NOINIT(EXTERNAL_RAM) VjScreenData vjScreenData;

void cVibeJam::initDisplayControls()
{
    vjScreenData.cfg = &vjConfig;
    vjScreenData.ownFont = false;
    vjScreenData.input[0] = '\0';
    vjScreenData.inputLength = 0;
    vjScreenData.pressedKey = -1;
    vjScreenData.caps = false;
    vjScreenData.shift = false;
    vjConfigSetDefaults(vjConfig);
    vjScreenReset(vjScreenData);

    // Controls are drawn in the reverse of the order they are created in,
    // so the background (created last) is drawn first.
    static constexpr VjScreenPart kOrder[vjScreenPartCount] = {
        vjScreenLabels, vjScreenRight, vjScreenLeft, vjScreenHeader, vjScreenBackground,
    };
    for (VjScreenPart part : kOrder)
    {
        strControlProperties prop;
        prop.text = nullptr;
        prop.colors = nullptr;
        prop.style = controlStyleShow;
        prop.x = 0;
        prop.y = 0;
        prop.w = 800;
        prop.h = 480;
        prop.value = part;
        prop.data = &vjScreenData;
        screenPart[part] = display.createControl<cVjScreen>(&prop);
    }
}

void cVibeJam::showScreen()
{
    titleBar->hide();
    vjScreenData.ownFont = ownFont;
    refreshAll();
    display.synchronizeRefresh();
}

void cVibeJam::refreshPart(uint8_t part)
{
    if (part < vjScreenPartCount)
        display.refreshControl(screenPart[part]);
}

void cVibeJam::refreshAll()
{
    for (uint8_t part = 0; part < vjScreenPartCount; part++)
        refreshPart(part);
}
