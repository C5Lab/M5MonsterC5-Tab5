/* The browser terminal executes the same parser and LVGL control operations
 * as the USB CLI. This file is included at the end of application.c so it can
 * use the selected production tile and tab callbacks in generated/browser.c. */
#include "tab5_ui_cli_parse.h"
#include "tab5_ui_cli_view.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static char emu_cli_output[8192];
static size_t emu_cli_output_length;

static void emu_cli_write(void *unused, const char *line)
{
    (void)unused;
    if (!line || emu_cli_output_length >= sizeof(emu_cli_output) - 2U) return;
    int written = snprintf(emu_cli_output + emu_cli_output_length,
                           sizeof(emu_cli_output) - emu_cli_output_length,
                           "%s\n", line);
    if (written > 0) {
        size_t available = sizeof(emu_cli_output) - emu_cli_output_length - 1U;
        emu_cli_output_length += (size_t)written < available ? (size_t)written : available;
    }
}

static void emu_cli_printf(const char *fmt, ...)
{
    char line[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    emu_cli_write(NULL, line);
}

/* A bounded, quote-aware equivalent of the ESP console's argv input. */
static int emu_cli_argv(const char *line, char scratch[128], char *argv[5])
{
    if (!line || strlen(line) >= 128U) return -1;
    strcpy(scratch, line);
    char *read = scratch, *write = scratch;
    int argc = 0;
    while (*read) {
        while (*read == ' ' || *read == '\t') ++read;
        if (!*read) break;
        if (argc == 5) return -1;
        argv[argc++] = write;
        char quote = 0;
        while (*read) {
            if (!quote && (*read == ' ' || *read == '\t')) break;
            if (*read == '"' || *read == '\'') {
                if (!quote) { quote = *read++; continue; }
                if (quote == *read) { quote = 0; ++read; continue; }
            }
            if (*read == '\\' && read[1] && (read[1] == quote || read[1] == '\\')) ++read;
            *write++ = *read++;
        }
        if (quote) return -1;
        /* In the no-quote case read==write; consume the delimiter before
         * replacing it with NUL or the next argument disappears. */
        if (*read) ++read;
        *write++ = 0;
    }
    return argc;
}

static bool emu_cli_tab_available(tab_id_t tab)
{
    switch (tab) {
    case TAB_INTERNAL: return true;
    case TAB_GROVE: return grove_detected;
    case TAB_USB: return usb_detected;
    case TAB_MBUS: return mbus_detected && uart2_initialized;
    default: return false;
    }
}

static lv_obj_t *emu_cli_find_tile(uint8_t id)
{
    bool internal = current_tab == TAB_INTERNAL;
    if (internal ? id < TO_AUDITOR : id > TO_ANALYZER) return NULL;
    const char *action = tool_order_action(id);
    if (!action) return NULL;
    tab_context_t *ctx = get_current_ctx();
    lv_obj_t *grid = internal ? internal_tiles :
        (ctx && ctx->tiles && lv_obj_get_child_count(ctx->tiles)
            ? lv_obj_get_child(ctx->tiles, 0) : NULL);
    if (!grid) return NULL;
    lv_event_cb_t callback = internal ? internal_tile_event_cb : main_tile_event_cb;
    for (uint32_t i = 0; i < lv_obj_get_child_count(grid); ++i) {
        lv_obj_t *tile = lv_obj_get_child(grid, i);
        for (uint32_t j = 0; j < lv_obj_get_event_count(tile); ++j) {
            lv_event_dsc_t *event = lv_obj_get_event_dsc(tile, j);
            if (lv_event_dsc_get_cb(event) != callback) continue;
            const char *key = lv_event_dsc_get_user_data(event);
            if (key && !strcmp(key, action)) return tile;
        }
    }
    return NULL;
}

EMSCRIPTEN_KEEPALIVE const char *emu_cli(const char *line)
{
    emu_cli_output[0] = 0;
    emu_cli_output_length = 0U;
    char scratch[128], *argv[5];
    int argc = emu_cli_argv(line, scratch, argv);
    tab5_ui_cli_request_t request;
    if (argc < 0 || !tab5_ui_cli_parse(argc, argv, &request)) {
        emu_cli_write(NULL, "[TAB5/CLI] ERROR syntax; run tab5 help");
        return emu_cli_output;
    }
    switch (request.action) {
    case TAB5_UI_CLI_HELP:
        emu_cli_write(NULL, "[TAB5/CLI] tab5 tabs | use internal|grove|usb|mbus | tiles | open <tile-id>");
        emu_cli_write(NULL, "[TAB5/CLI] tab5 controls [offset] | describe|get|options|click|run|long|commit <gen:id>");
        emu_cli_write(NULL, "[TAB5/CLI] tab5 set|append <gen:id> <value> | secret|newline <gen:id>");
        emu_cli_write(NULL, "[TAB5/CLI] tab5 back | status");
        break;
    case TAB5_UI_CLI_TABS:
        for (tab_id_t tab = TAB_GROVE; tab <= TAB_INTERNAL; ++tab)
            emu_cli_printf("[TAB5/CLI] TAB=%s AVAILABLE=%u SELECTED=%u",
                           tab_transport_name(tab), (unsigned)emu_cli_tab_available(tab),
                           (unsigned)(tab == current_tab));
        break;
    case TAB5_UI_CLI_USE: {
        tab_id_t tab = request.tab == TAB5_UI_CLI_TAB_INTERNAL ? TAB_INTERNAL :
                       request.tab == TAB5_UI_CLI_TAB_GROVE ? TAB_GROVE :
                       request.tab == TAB5_UI_CLI_TAB_USB ? TAB_USB : TAB_MBUS;
        if (!emu_cli_tab_available(tab)) emu_cli_printf("[TAB5/CLI] ERROR %s unavailable", tab_transport_name(tab));
        else {
            tab_select(tab);
            tab5_ui_cli_invalidate();
            emu_cli_printf("[TAB5/CLI] selected %s", tab_transport_name(current_tab));
        }
        break;
    }
    case TAB5_UI_CLI_TILES: {
        uint8_t first = current_tab == TAB_INTERNAL ? TO_AUDITOR : TO_WIFI_SCAN;
        uint8_t last = current_tab == TAB_INTERNAL ? TO_ADHOC : TO_ANALYZER;
        for (uint8_t id = first; id <= last; ++id) {
            const char *name = tool_order_action(id);
            lv_obj_t *tile = emu_cli_find_tile(id);
            if (name) emu_cli_printf("[TAB5/CLI] TILE=%u AVAILABLE=%u NAME=%s",
                                     (unsigned)id,
                                     (unsigned)(tile && !lv_obj_has_flag(tile, LV_OBJ_FLAG_HIDDEN) &&
                                                !lv_obj_has_state(tile, LV_STATE_DISABLED)),
                                     name);
        }
        break;
    }
    case TAB5_UI_CLI_OPEN: {
        tab_context_t *ctx = get_current_ctx();
        lv_obj_t *page = current_tab == TAB_INTERNAL ? internal_tiles :
                         (ctx ? ctx->tiles : NULL);
        lv_obj_t *tile = emu_cli_find_tile(request.tile_id);
        if (!page || lv_obj_has_flag(page, LV_OBJ_FLAG_HIDDEN) || !tile ||
            lv_obj_has_flag(tile, LV_OBJ_FLAG_HIDDEN) ||
            lv_obj_has_state(tile, LV_STATE_DISABLED)) {
            emu_cli_write(NULL, "[TAB5/CLI] ERROR tile unavailable; return to tiles or check module");
            break;
        }
        lv_obj_scroll_to_view(tile, LV_ANIM_OFF);
        lv_obj_send_event(tile, LV_EVENT_CLICKED, NULL);
        tab5_ui_cli_invalidate();
        emu_cli_write(NULL, "[TAB5/CLI] tile action dispatched; inspect tab5 status/controls");
        break;
    }
    case TAB5_UI_CLI_CONTROLS:
        tab5_ui_cli_list(request.offset, (int)current_tab, emu_cli_write, NULL);
        break;
    case TAB5_UI_CLI_BACK: {
        bool handled = app_keyboard_navigation_escape(NULL);
        tab5_ui_cli_invalidate();
        emu_cli_printf("[TAB5/CLI] back %s", handled ? "dispatched" : "unavailable");
        break;
    }
    case TAB5_UI_CLI_STATUS:
        emu_cli_printf("[TAB5/CLI] TAB=%s GROVE=%u USB=%u MBUS=%u UART2=%u",
                       tab_transport_name(current_tab), (unsigned)grove_detected,
                       (unsigned)usb_detected, (unsigned)mbus_detected,
                       (unsigned)uart2_initialized);
        break;
    case TAB5_UI_CLI_SECRET:
        emu_cli_write(NULL, "[TAB5/CLI] SECRET_INPUT use the hidden value field in the browser panel");
        break;
    default:
        tab5_ui_cli_control(&request, (int)current_tab, emu_cli_write, NULL);
        break;
    }
    return emu_cli_output;
}

EMSCRIPTEN_KEEPALIVE const char *emu_cli_secret(const char *handle, const char *value)
{
    emu_cli_output[0] = 0;
    emu_cli_output_length = 0U;
    if (!handle || !value || strlen(value) >= TAB5_UI_CLI_VALUE_MAX) {
        emu_cli_write(NULL, "[TAB5/CLI] ERROR invalid secret length");
        return emu_cli_output;
    }
    char command[] = "tab5", verb[] = "secret";
    char *argv[] = {command, verb, (char *)handle};
    tab5_ui_cli_request_t request;
    if (!tab5_ui_cli_parse(3, argv, &request))
        emu_cli_write(NULL, "[TAB5/CLI] ERROR invalid control handle");
    else {
        memcpy(request.value, value, strlen(value) + 1U);
        tab5_ui_cli_control(&request, (int)current_tab, emu_cli_write, NULL);
        memset(request.value, 0, sizeof(request.value));
    }
    return emu_cli_output;
}
