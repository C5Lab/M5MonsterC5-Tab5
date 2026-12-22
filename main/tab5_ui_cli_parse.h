#ifndef TAB5_UI_CLI_PARSE_H
#define TAB5_UI_CLI_PARSE_H

#include <stdbool.h>
#include <stdint.h>

#define TAB5_UI_CLI_VALUE_MAX 96

typedef enum {
    TAB5_UI_CLI_HELP,
    TAB5_UI_CLI_TABS,
    TAB5_UI_CLI_USE,
    TAB5_UI_CLI_TILES,
    TAB5_UI_CLI_OPEN,
    TAB5_UI_CLI_CONTROLS,
    TAB5_UI_CLI_OPTIONS,
    TAB5_UI_CLI_GET,
    TAB5_UI_CLI_DESCRIBE,
    TAB5_UI_CLI_CLICK,
    TAB5_UI_CLI_LONG,
    TAB5_UI_CLI_SET,
    TAB5_UI_CLI_SECRET,
    TAB5_UI_CLI_APPEND,
    TAB5_UI_CLI_NEWLINE,
    TAB5_UI_CLI_COMMIT,
    TAB5_UI_CLI_BACK,
    TAB5_UI_CLI_STATUS,
} tab5_ui_cli_action_t;

typedef enum {
    TAB5_UI_CLI_TAB_INTERNAL,
    TAB5_UI_CLI_TAB_GROVE,
    TAB5_UI_CLI_TAB_USB,
    TAB5_UI_CLI_TAB_MBUS,
} tab5_ui_cli_tab_t;

typedef struct {
    tab5_ui_cli_action_t action;
    tab5_ui_cli_tab_t tab;
    uint32_t generation;
    uint16_t id;
    uint16_t offset;
    uint8_t tile_id;
    char value[TAB5_UI_CLI_VALUE_MAX];
} tab5_ui_cli_request_t;

bool tab5_ui_cli_parse(int argc, char *const argv[], tab5_ui_cli_request_t *out);

#endif
