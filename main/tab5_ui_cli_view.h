#ifndef TAB5_UI_CLI_VIEW_H
#define TAB5_UI_CLI_VIEW_H

#include "tab5_ui_cli_parse.h"
#include "lvgl.h"

typedef void (*tab5_ui_cli_write_fn)(void *context, const char *line);

/* Call only on the LVGL thread. A control handle is valid for one listing
 * generation and one tab; every successful mutation invalidates it. */
void tab5_ui_cli_list(uint16_t offset, int tab, tab5_ui_cli_write_fn write,
                      void *context);
void tab5_ui_cli_control(const tab5_ui_cli_request_t *request, int tab,
                         tab5_ui_cli_write_fn write, void *context);
void tab5_ui_cli_invalidate(void);

#endif
