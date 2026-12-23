#include "tab5_ui_cli_parse.h"

#include <limits.h>
#include <stddef.h>
#include <string.h>

typedef struct { uint8_t id; const char *path; } tile_path_t;
static const tile_path_t tile_paths[] = {
    {1, "wifi-scan"}, {2, "global-wifi"}, {3, "compromised-data"},
    {4, "defence"}, {5, "bluetooth"}, {6, "network-observer"},
    {7, "karma"}, {8, "wardrive"}, {9, "anti-surv"},
    {10, "mesh-recon"}, {11, "subghz"}, {12, "nfc"},
    {13, "wifi-analyzer"}, {32, "wpa-psk-auditor"},
    {33, "settings"}, {34, "ad-hoc-portal"},
};

static const tab5_ui_cli_route_t routes[] = {
    {"settings.tool-order.open", "Tool Order", TAB5_UI_CLI_ROUTE_SETTINGS},
    {"settings.scan-setup.open", "Scan Setup", TAB5_UI_CLI_ROUTE_SETTINGS},
    {"settings.wifi-mac.open", "Wi-Fi MAC", TAB5_UI_CLI_ROUTE_SETTINGS},
    {"settings.red-team.open", "Red Team", TAB5_UI_CLI_ROUTE_SETTINGS},
    {"settings.screen-timeout.open", "Screen Timeout", TAB5_UI_CLI_ROUTE_SETTINGS},
    {"settings.brightness.open", "Screen Brightness", TAB5_UI_CLI_ROUTE_SETTINGS},
    {"settings.rotation.open", "Screen Rotation", TAB5_UI_CLI_ROUTE_SETTINGS},
    {"settings.theme.open", "Theme", TAB5_UI_CLI_ROUTE_SETTINGS},
    {"settings.time.open", "Time", TAB5_UI_CLI_ROUTE_SETTINGS},
    {"settings.screen-lock.open", "Screen Lock", TAB5_UI_CLI_ROUTE_SETTINGS},
    {"settings.ota.open", "Monster OTA", TAB5_UI_CLI_ROUTE_SETTINGS},
    {"settings.sd-admin.open", "Monster SD Admin", TAB5_UI_CLI_ROUTE_SETTINGS},
    {"settings.transfer-speed.open", "Transfer Speed", TAB5_UI_CLI_ROUTE_SETTINGS},
    {"global-wifi.blackout.open", "Blackout", TAB5_UI_CLI_ROUTE_GLOBAL_WIFI},
    {"global-wifi.handshaker.open", "Handshakes", TAB5_UI_CLI_ROUTE_GLOBAL_WIFI},
    {"global-wifi.portal.open", "Portal", TAB5_UI_CLI_ROUTE_GLOBAL_WIFI},
    {"global-wifi.snifferdog.open", "Snifferdog", TAB5_UI_CLI_ROUTE_GLOBAL_WIFI},
    {"global-wifi.beacon-spam.open", "Beacon Spam", TAB5_UI_CLI_ROUTE_GLOBAL_WIFI},
    {"global-wifi.gitm.open", "Capture GW", TAB5_UI_CLI_ROUTE_GLOBAL_WIFI},
    {"global-wifi.beacon-spam.ssids.open", "List SSIDs", TAB5_UI_CLI_ROUTE_BEACON_SPAM},
    {"compromised-data.evil-twin-passwords.open", "Evil Twin Passwords", TAB5_UI_CLI_ROUTE_COMPROMISED},
    {"compromised-data.portal-data.open", "Portal Data", TAB5_UI_CLI_ROUTE_COMPROMISED},
    {"compromised-data.handshakes.open", "Handshakes", TAB5_UI_CLI_ROUTE_COMPROMISED},
    {"compromised-data.espshark.open", "ESPShark", TAB5_UI_CLI_ROUTE_COMPROMISED},
    {"compromised-data.wardrive-files.open", "Wardrive Files", TAB5_UI_CLI_ROUTE_COMPROMISED},
};

size_t tab5_ui_cli_route_count(void)
{
    return sizeof(routes) / sizeof(routes[0]);
}

const tab5_ui_cli_route_t *tab5_ui_cli_route_at(size_t index)
{
    return index < tab5_ui_cli_route_count() ? &routes[index] : NULL;
}

const tab5_ui_cli_route_t *tab5_ui_cli_route(const char *path)
{
    if (!path) return NULL;
    for (size_t i = 0; i < tab5_ui_cli_route_count(); ++i)
        if (!strcmp(routes[i].path, path)) return &routes[i];
    return NULL;
}

const char *tab5_ui_cli_tile_path(uint8_t id)
{
    for (size_t i = 0; i < sizeof(tile_paths) / sizeof(tile_paths[0]); ++i)
        if (tile_paths[i].id == id) return tile_paths[i].path;
    return NULL;
}

static uint8_t tile_path_id(const char *path)
{
    for (size_t i = 0; i < sizeof(tile_paths) / sizeof(tile_paths[0]); ++i)
        if (!strcmp(tile_paths[i].path, path)) return tile_paths[i].id;
    return 0;
}

static bool semantic_path(const char *text, char out[TAB5_UI_CLI_PATH_MAX])
{
    if (!text || !(*text >= 'a' && *text <= 'z')) return false;
    size_t n = strlen(text);
    if (n >= TAB5_UI_CLI_PATH_MAX) return false;
    for (size_t i = 0; i < n; ++i) {
        char ch = text[i];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
              ch == '-' || ch == '_' || ch == '.')) return false;
    }
    memcpy(out, text, n + 1U);
    return true;
}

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
    if (argc == 2 && !strcmp(argv[1], "catalog")) {
        out->action = TAB5_UI_CLI_CATALOG;
        return true;
    }
    if (argc == 3 && !strcmp(argv[1], "open")) {
        uint32_t id = 0;
        if (!decimal(argv[2], UINT8_MAX, &id)) id = tile_path_id(argv[2]);
        if (!id ||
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
    if (argc == 3 && !strcmp(argv[1], "describe") &&
        semantic_path(argv[2], out->path)) {
        out->action = TAB5_UI_CLI_PATH_DESCRIBE;
        return true;
    }
    if (argc == 3 && !strcmp(argv[1], "get") &&
        semantic_path(argv[2], out->path)) {
        out->action = TAB5_UI_CLI_PATH_GET;
        return true;
    }
    if (argc == 3 && !strcmp(argv[1], "run") &&
        semantic_path(argv[2], out->path)) {
        out->action = TAB5_UI_CLI_PATH_RUN;
        return true;
    }
    if (argc == 4 && !strcmp(argv[1], "set") &&
        semantic_path(argv[2], out->path) && argv[3] &&
        strlen(argv[3]) < sizeof(out->value)) {
        out->action = TAB5_UI_CLI_PATH_SET;
        memcpy(out->value, argv[3], strlen(argv[3]) + 1U);
        return true;
    }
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
