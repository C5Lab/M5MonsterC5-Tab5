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
/* Execute one explicitly registered navigation tile through its touch
 * callback. The caller must bind the correct page and callback. */
bool tab5_ui_cli_click_named(lv_obj_t *root, const char *action,
                            lv_event_cb_t callback);
bool tab5_ui_cli_set_dropdown(lv_obj_t *root, lv_event_cb_t callback,
                              uint32_t index);
bool tab5_ui_cli_set_switch(lv_obj_t *root, lv_event_cb_t callback,
                            bool checked);

#endif
