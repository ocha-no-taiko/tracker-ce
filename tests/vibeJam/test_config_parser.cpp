// Host-side test of the Vibe-Jamming JSON parser (no hardware needed).
#include <cassert>
#include <cstdio>
#include <cstring>

#include "core/interfaceDefs.h"
#include "vibeJam/vjConfig.h"

static VjConfig cfg;

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        printf("FAIL: %s\n", what);
        assert(false);
    }
}

int main()
{
    // defaults follow the design and the protocol of tomoe-bridge
    vjConfigSetDefaults(cfg);
    check(cfg.controlChannel == 12, "default channel ch12");
    check(cfg.helloCc == 119, "hello CC");
    check(vjConfigAction(cfg, interfaceButton7, false) == vjActionQuit, "Screen8 = QUIT");
    check(vjConfigAction(cfg, interfaceButton0, false) == vjActionNone, "Screen1 = nothing");
    check(vjConfigAction(cfg, interfaceButtonDelete, false) == vjActionQuit, "Delete = QUIT");
    check(vjConfigAction(cfg, interfaceButtonDelete, true) == vjActionClear, "Shift+Delete = clear");
    check(vjConfigAction(cfg, interfaceButtonConfig, false) == vjActionConfig, "Config");
    check(cfg.sendButton == interfaceButtonPlay, "Play sends");
    check(strcmp(cfg.keys[1][10], ";") == 0 && strcmp(cfg.shiftKeys[1][11], "*") == 0, "JIS keys");
    check(strcmp(cfg.keys[2][10], "CAPS") == 0 && strcmp(cfg.keys[3][11], "SP") == 0, "special keys");
    check(cfg.capsShowsShift, "Caps Lock shows the second set");
    check(cfg.markedCount == 2 && cfg.markedKeys[0] == 27 && cfg.markedKeys[1] == 30, "home keys f j");
    check(strcmp(cfg.title, "\xE2\x80\xA0" "mimizu") == 0, "dagger title");
    check(strcmp(cfg.labels[7], "QUIT") == 0 && cfg.labels[0][0] == '\0', "only QUIT is labelled");

    // the sample file parses and is the same as the defaults
    FILE* f = fopen(SDJSON, "rb");
    check(f != nullptr, "sample JSON exists");
    static char json[16384];
    size_t n = fread(json, 1, sizeof(json), f);
    fclose(f);
    static VjConfig sample;
    vjConfigSetDefaults(sample);
    check(vjConfigParse(json, n, sample), "sample JSON parses");
    check(memcmp(&sample, &cfg, sizeof(cfg)) == 0, "sample JSON == compiled-in defaults");

    // overrides
    const char* custom = "{\"controlChannel\": 30, \"bindings\": {\"Shift+Up\": \"scrollUp\"},"
                         " \"screenButtons\": [\"clear\"], \"sendButton\": \"Rec\","
                         " \"keyboard\": {\"capsShowsShift\": false, \"marked\": [1, 99], \"ledKey\": 99},"
                         " \"screen\": {\"aiName\": \"qoala\", \"art\": false, \"colors\": {\"quit\": \"#010203\"}}}";
    static VjConfig c;
    vjConfigSetDefaults(c);
    check(vjConfigParse(custom, strlen(custom), c), "custom parses");
    check(c.controlChannel == 16, "channel clamped");
    check(c.bindingCount == 1, "bindings replaced");
    check(vjConfigAction(c, interfaceButtonUp, true) == vjActionScrollUp, "Shift+Up");
    check(vjConfigAction(c, interfaceButtonDelete, false) == vjActionNone, "old binding gone");
    check(vjConfigAction(c, interfaceButton0, false) == vjActionClear, "screen button 1");
    check(c.sendButton == interfaceButtonRec, "send button");
    check(!c.capsShowsShift && !c.art, "booleans");
    check(c.markedCount == 1 && c.markedKeys[0] == 1, "marked keys checked");
    check(c.ledKey == 31, "LED clamped");
    check(strcmp(c.aiName, "qoala") == 0 && c.quitColor == 0x010203, "texts and colors");

    check(!vjConfigParse("{\"labels\": [", 12, c), "syntax error detected");

    printf("all Vibe-Jamming parser checks passed\n");
    return 0;
}
