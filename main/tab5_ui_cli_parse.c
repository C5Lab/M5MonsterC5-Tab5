#include "tab5_ui_cli_parse.h"

#include <limits.h>
#include <stddef.h>
#include <string.h>

static bool decimal(const char *text, uint32_t maximum, uint32_t *out)
{
    if (!text || !*text || !out) return false;
    uint32_t value = 0;
    for (const char *p = text; *p; ++p) {
        if (*p < '0' || *p > '9' || value > (maximum - (uint32_t)(*p - '0')) / 10U)
            return false;
        value = value * 10U + (uint32_t)(*p - '0');
    }
    *out = value;
    return true;
}

static bool handle(const char *text, uint32_t *generation, uint16_t *id)
{
    if (!text || !generation || !id) return false;
    const char *colon = strchr(text, ':');
    if (!colon || colon == text || !colon[1]) return false;
    char prefix[11];
    size_t count = (size_t)(colon - text);
    if (count >= sizeof(prefix)) return false;
    memcpy(prefix, text, count);
    prefix[count] = 0;
    uint32_t parsed_generation, parsed_id;
    if (!decimal(prefix, UINT32_MAX, &parsed_generation) || parsed_generation == 0U ||
        !decimal(colon + 1, UINT16_MAX, &parsed_id) || parsed_id == 0U)
        return false;
    *generation = parsed_generation;
    *id = (uint16_t)parsed_id;
    return true;
}

bool tab5_ui_cli_parse(int argc, char *const argv[], tab5_ui_cli_request_t *out)
{
    if (!out || !argv || argc < 1 || argc > 4) return false;
    for (int i = 0; i < argc; ++i) if (!argv[i]) return false;
    if (strcmp(argv[0], "tab5"))
        return false;
    memset(out, 0, sizeof(*out));
    if (argc == 1 || (argc == 2 && !strcmp(argv[1], "help"))) {
        out->action = TAB5_UI_CLI_HELP;
        return true;
    }
    if (argc == 2 && !strcmp(argv[1], "tabs")) {
        out->action = TAB5_UI_CLI_TABS;
        return true;
    }
    if (argc == 3 && !strcmp(argv[1], "use")) {
        const char *const tabs[] = {"internal", "grove", "usb", "mbus"};
        for (size_t i = 0; i < sizeof(tabs) / sizeof(tabs[0]); ++i)
            if (!strcmp(argv[2], tabs[i])) {
                out->action = TAB5_UI_CLI_USE;
                out->tab = (tab5_ui_cli_tab_t)i;
                return true;
            }
        return false;
    }
    if (argc == 2 && !strcmp(argv[1], "tiles")) {
        out->action = TAB5_UI_CLI_TILES;
        return true;
    }
    if (argc == 3 && !strcmp(argv[1], "open")) {
        uint32_t id;
        if (!decimal(argv[2], UINT8_MAX, &id) ||
            !((id >= 1U && id <= 13U) || (id >= 32U && id <= 34U))) return false;
        out->action = TAB5_UI_CLI_OPEN;
        out->tile_id = (uint8_t)id;
        return true;
    }
    if ((argc == 2 || argc == 3) && !strcmp(argv[1], "controls")) {
        uint32_t offset = 0;
        if (argc == 3 && !decimal(argv[2], UINT16_MAX, &offset)) return false;
        out->action = TAB5_UI_CLI_CONTROLS;
        out->offset = (uint16_t)offset;
        return true;
    }
    if (argc == 2 && !strcmp(argv[1], "back")) {
        out->action = TAB5_UI_CLI_BACK;
        return true;
    }
    if (argc == 2 && !strcmp(argv[1], "status")) {
        out->action = TAB5_UI_CLI_STATUS;
        return true;
    }
    if (argc != 3 && argc != 4) return false;
    if (!handle(argv[2], &out->generation, &out->id)) return false;
    if (argc == 3 && !strcmp(argv[1], "options")) out->action = TAB5_UI_CLI_OPTIONS;
    else if (argc == 3 && !strcmp(argv[1], "get")) out->action = TAB5_UI_CLI_GET;
    else if (argc == 3 && !strcmp(argv[1], "describe")) out->action = TAB5_UI_CLI_DESCRIBE;
    else if (argc == 3 && !strcmp(argv[1], "click")) out->action = TAB5_UI_CLI_CLICK;
    else if (argc == 3 && !strcmp(argv[1], "run")) out->action = TAB5_UI_CLI_CLICK;
    else if (argc == 3 && !strcmp(argv[1], "long")) out->action = TAB5_UI_CLI_LONG;
    else if (argc == 3 && !strcmp(argv[1], "commit")) out->action = TAB5_UI_CLI_COMMIT;
    else if (argc == 3 && !strcmp(argv[1], "newline")) out->action = TAB5_UI_CLI_NEWLINE;
    else if (argc == 3 && !strcmp(argv[1], "secret")) out->action = TAB5_UI_CLI_SECRET;
    else if (argc == 4 && (!strcmp(argv[1], "set") || !strcmp(argv[1], "append")) && argv[3] &&
             strlen(argv[3]) < sizeof(out->value)) {
        out->action = !strcmp(argv[1], "set") ? TAB5_UI_CLI_SET : TAB5_UI_CLI_APPEND;
        memcpy(out->value, argv[3], strlen(argv[3]) + 1U);
    } else return false;
    return true;
}
