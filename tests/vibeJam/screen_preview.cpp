// Host-side preview of the Vibe-Jamming screen: runs the real drawing code of
// core/interface/vibeJam/vjScreen.cpp against a stub display list, with the
// font metrics of VibeJam.ptfont. tests/dawControl/preview_screen.py draws it.
//   screen_preview font.ptfont VibeJamControl.json out_prefix
// writes out_prefix<state>.txt for every state and fails when a state needs
// more display-list words than a frame allows.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "vibeJam/vjScreen.h"

FILE* g_list = nullptr;
unsigned g_words = 0;
strFont fonts[5];

static bool loadFonts(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f)
        return false;
    uint8_t header[16];
    if (fread(header, 1, 16, f) != 16 || memcmp(header, "PTFN", 4) != 0)
        return false;
    for (int i = 0; i < 5; i++)
    {
        uint32_t entry[3];
        fseek(f, 16 + i * 12, SEEK_SET);
        if (fread(entry, 4, 3, f) != 3)
            return false;
        uint8_t block[148];
        fseek(f, entry[0], SEEK_SET);
        if (fread(block, 1, 148, f) != 148)
            return false;
        memcpy(fonts[i].data, block, 128);
        fonts[i].width = block[136];
        fonts[i].height = block[140];
        fonts[i].handle = i + 1;
    }
    fclose(f);
    return true;
}

static VjScreenData data;

enum Sample
{
    sampleIdle,
    sampleChat,
    sampleCaps,
    sampleBusy,
    sampleQuit,
    sampleLong,
};

static void fill(Sample s)
{
    vjScreenReset(data);
    data.connected = s != sampleIdle;
    data.caps = s == sampleCaps;
    data.shift = false;
    data.pressedKey = s == sampleBusy ? 28 : -1;
    data.quitAsk = s == sampleQuit;
    data.input[0] = '\0';
    if (s != sampleIdle)
    {
        vjScreenChatAdd(data, "you", "hello");
        vjScreenChatAdd(data, "m!m!z", "hi :)");
        snprintf(data.input, sizeof(data.input), "Make a sound like Mimiz.");
    }
    if (s == sampleBusy || s == sampleLong)
    {
        vjScreenChatAdd(data, "you", "Make a sound like Mimiz.");
        vjScreenChatAdd(data, "m!m!z", "The room is getting colder. Let it drift, and let the echoes of Scott and "
                                       "Nakamura melt into one slow tide.");
        snprintf(data.input, sizeof(data.input), "Suddenly, chaos! Break every echo into tiny pieces and "
                                                 "scatter them across the room before it ends.");
        data.chatBusy = true;
    }
    if (s == sampleLong)
    {
        for (int i = 0; i < 6; i++)
        {
            vjScreenChatAdd(data, "you", "more");
            vjScreenChatAdd(data, "m!m!z", "Deeper still: the floor tilts and the tide rolls back in.");
        }
        data.chatBusy = false;
        data.chatScroll = 5;
    }
    if (s == sampleChat)
        snprintf(data.notice, sizeof(data.notice), "Queued: answering the last prompt");
    data.inputLength = (uint8_t)strlen(data.input);
}

int main(int argc, char** argv)
{
    if (argc < 4)
    {
        fprintf(stderr, "usage: %s font.ptfont VibeJamControl.json out_prefix\n", argv[0]);
        return 2;
    }
    if (!loadFonts(argv[1]))
    {
        fprintf(stderr, "cannot read %s\n", argv[1]);
        return 1;
    }
    static VjConfig cfg;
    vjConfigSetDefaults(cfg);
    FILE* jf = fopen(argv[2], "rb");
    static char json[16384];
    size_t n = jf ? fread(json, 1, sizeof(json), jf) : 0;
    if (jf)
        fclose(jf);
    if (n > 0 && !vjConfigParse(json, n, cfg))
    {
        fprintf(stderr, "JSON error\n");
        return 1;
    }
    data.cfg = &cfg;
    data.ownFont = true;

    struct Shot
    {
        const char* name;
        Sample sample;
    };
    static const Shot shots[] = {
        { "idle", sampleIdle }, { "chat", sampleChat }, { "caps", sampleCaps },
        { "busy", sampleBusy }, { "quit", sampleQuit }, { "scrolled", sampleLong },
    };
    bool ok = true;
    FILE* sink = fopen("/dev/null", "w");
    for (const Shot& shot : shots)
    {
        fill(shot.sample);
        char path[512];
        snprintf(path, sizeof(path), "%s%s.txt", argv[3], shot.name);
        g_list = fopen(path, "w");
        unsigned total = 0;
        for (int part = 0; part < vjScreenPartCount; part++)
        {
            strControlProperties prop;
            prop.value = part;
            prop.data = &data;
            cVjScreen screen(&prop);
            g_words = 0;
            screen.update();
            total += g_words;

            // Config pokes its old handles after its menu opened this screen;
            // a part must keep drawing itself.
            FILE* list = g_list;
            g_list = sink;
            const unsigned words = g_words;
            cVjScreen poked(&prop);
            poked.setValue(vjScreenHeader);
            poked.setData(nullptr);
            g_words = 0;
            poked.update();
            g_list = list;
            if (g_words != words)
            {
                printf("%s: part %d changed after setValue/setData\n", shot.name, part);
                ok = false;
            }
        }
        fclose(g_list);
        printf("%-9s %4u words (a frame allows 2043)\n", shot.name, total);
        if (total > 2043)
            ok = false;
    }

    // chat helpers
    vjScreenReset(data);
    vjScreenChatAdd(data, "m!m!z", "one two three four five six seven eight nine ten eleven twelve thirteen");
    if (data.chatCount != 4 || strcmp(vjScreenChatLine(data, 0), "m!m!z:") != 0 ||
        vjScreenChatLine(data, 3)[0] != '\0')
    {
        printf("chat wrap: %u lines\n", data.chatCount);
        ok = false;
    }
    data.caps = true;
    data.shift = false;
    if (strcmp(vjScreenKey(data, 0), "!") != 0 || strcmp(vjScreenKey(data, 12), "Q") != 0)
    {
        printf("Caps Lock should show the second set\n");
        ok = false;
    }
    data.shift = true;
    if (strcmp(vjScreenKey(data, 0), "1") != 0)
    {
        printf("Shift with Caps Lock should show the first set\n");
        ok = false;
    }
    return ok ? 0 : 1;
}
