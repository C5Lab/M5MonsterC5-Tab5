/* The browser terminal executes the same parser and LVGL control operations
 * as the USB CLI. This file is included at the end of application.c so it can
 * use the selected production tile and tab callbacks in generated/browser.c. */
#include "tab5_ui_cli_parse.h"
#include "tab5_ui_cli_view.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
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
        emu_cli_write(NULL, "[TAB5/CLI] tab5 tabs | use internal|grove|usb|mbus | tiles | open <tile-id|path>");
        emu_cli_write(NULL, "[TAB5/CLI] tab5 catalog | describe|get <path> | set <path> <value> | run <path>");
        emu_cli_write(NULL, "[TAB5/CLI] tab5 controls [offset] | describe|get|options <gen:id> | back | status");
        emu_cli_write(NULL, "[TAB5/CLI] Raw widget mutation is disabled; use a named catalog action.");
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
    case TAB5_UI_CLI_CATALOG:
        for (uint8_t id = TO_WIFI_SCAN; id <= TO_ANALYZER; ++id)
            emu_cli_printf("[TAB5/CLI] PATH=%s KIND=tile ID=%u COVERAGE=route-only",
                           tab5_ui_cli_tile_path(id), (unsigned)id);
        for (uint8_t id = TO_AUDITOR; id <= TO_ADHOC; ++id)
            emu_cli_printf("[TAB5/CLI] PATH=%s KIND=tile ID=%u COVERAGE=route-only",
                           tab5_ui_cli_tile_path(id), (unsigned)id);
        emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.brightness KIND=integer RANGE=1..100 GUARD=brightness-popup-open EFFECT=local-gui");
        emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.screen-timeout KIND=choice RANGE=0..4 GUARD=timeout-popup-open EFFECT=local-gui");
        emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.screen-lock KIND=boolean RANGE=0..1 GUARD=lock-popup-open EFFECT=local-gui");
        emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.screen-lock.auto KIND=boolean RANGE=0..1 GUARD=lock-popup-open EFFECT=local-gui");
        emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.rotation KIND=choice RANGE=0..3 GUARD=rotation-popup-open EFFECT=next-restart");
        emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.theme.dark KIND=boolean RANGE=0..1 GUARD=theme-popup-open EFFECT=gui-rebuild");
        emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.theme.dashboard KIND=boolean RANGE=0..1 GUARD=theme-popup-open EFFECT=local-gui");
        emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.theme.boot-sound KIND=choice RANGE=0..3 GUARD=theme-popup-open EFFECT=next-boot");
        emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.theme.alert-sound KIND=boolean RANGE=0..1 GUARD=theme-popup-open EFFECT=local-gui");
        for (size_t i = 0; i < tab5_ui_cli_route_count(); ++i)
            emu_cli_printf("[TAB5/CLI] PATH=%s KIND=route GUARD=visible-owner-page COVERAGE=route-only",
                           tab5_ui_cli_route_at(i)->path);
        break;
    case TAB5_UI_CLI_PATH_DESCRIBE: {
        uint8_t semantic_tile = 0;
        for (uint8_t id = TO_WIFI_SCAN; id <= TO_ADHOC; ++id) {
            const char *path = tab5_ui_cli_tile_path(id);
            if (path && !strcmp(path, request.path)) {
                semantic_tile = id;
                break;
            }
        }
        if (tab5_ui_cli_route(request.path))
            emu_cli_printf("[TAB5/CLI] PATH=%s KIND=route GUARD=visible-owner-page COVERAGE=route-only EFFECT=gui-callback",
                           request.path);
        else if (semantic_tile)
            emu_cli_printf("[TAB5/CLI] PATH=%s KIND=tile ID=%u GUARD=visible-tile-grid COVERAGE=route-only EFFECT=gui-callback",
                           request.path, (unsigned)semantic_tile);
        else if (!strcmp(request.path, "settings.brightness"))
            emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.brightness KIND=integer RANGE=1..100 GUARD=internal-settings-brightness-popup EFFECT=local-gui");
        else if (!strcmp(request.path, "settings.screen-timeout"))
            emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.screen-timeout KIND=choice CHOICES=0:10s,1:30s,2:1min,3:5min,4:stays-on GUARD=timeout-popup-open");
        else if (!strcmp(request.path, "settings.screen-lock"))
            emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.screen-lock KIND=boolean RANGE=0..1 GUARD=lock-popup-open");
        else if (!strcmp(request.path, "settings.screen-lock.auto"))
            emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.screen-lock.auto KIND=boolean RANGE=0..1 GUARD=lock-popup-open");
        else if (!strcmp(request.path, "settings.rotation"))
            emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.rotation KIND=choice CHOICES=0:portrait,1:landscape,2:portrait-flipped,3:landscape-flipped GUARD=rotation-popup-open EFFECT=next-restart");
        else if (!strcmp(request.path, "settings.theme.boot-sound"))
            emu_cli_write(NULL, "[TAB5/CLI] PATH=settings.theme.boot-sound KIND=choice CHOICES=0:off,1:nokia,2:intel,3:star-wars GUARD=theme-popup-open EFFECT=next-boot");
        else if (!strcmp(request.path, "settings.theme.dark") ||
                 !strcmp(request.path, "settings.theme.dashboard") ||
                 !strcmp(request.path, "settings.theme.alert-sound"))
            emu_cli_printf("[TAB5/CLI] PATH=%s KIND=boolean RANGE=0..1 GUARD=theme-popup-open",
                           request.path);
        else emu_cli_printf("[TAB5/CLI] ERROR PATH=%s REASON=unknown-semantic-action", request.path);
        break;
    }
    case TAB5_UI_CLI_PATH_GET:
        if (!strcmp(request.path, "settings.brightness"))
            emu_cli_printf("[TAB5/CLI] PATH=settings.brightness VALUE=%u SOURCE=local-gui",
                           (unsigned)screen_brightness_setting);
        else if (!strcmp(request.path, "settings.screen-timeout"))
            emu_cli_printf("[TAB5/CLI] PATH=settings.screen-timeout VALUE=%u SOURCE=local-gui",
                           (unsigned)screen_timeout_setting);
        else if (!strcmp(request.path, "settings.screen-lock"))
            emu_cli_printf("[TAB5/CLI] PATH=settings.screen-lock VALUE=%u SOURCE=local-gui",
                           (unsigned)screen_lock_enabled);
        else if (!strcmp(request.path, "settings.screen-lock.auto"))
            emu_cli_printf("[TAB5/CLI] PATH=settings.screen-lock.auto VALUE=%u SOURCE=local-gui",
                           (unsigned)screen_auto_lock_enabled);
        else if (!strcmp(request.path, "settings.rotation"))
            emu_cli_printf("[TAB5/CLI] PATH=settings.rotation VALUE=%u SOURCE=local-gui EFFECT=next-restart",
                           (unsigned)screen_rotation_setting);
        else if (!strcmp(request.path, "settings.theme.boot-sound"))
            emu_cli_printf("[TAB5/CLI] PATH=settings.theme.boot-sound VALUE=%u SOURCE=local-gui EFFECT=next-boot",
                           (unsigned)boot_sound_mode);
        else if (!strcmp(request.path, "settings.theme.dark") ||
                 !strcmp(request.path, "settings.theme.dashboard") ||
                 !strcmp(request.path, "settings.theme.alert-sound")) {
            unsigned value = !strcmp(request.path, "settings.theme.dark") ? dark_mode_enabled :
                             !strcmp(request.path, "settings.theme.dashboard") ? dashboard_enabled :
                             alert_sound_enabled;
            emu_cli_printf("[TAB5/CLI] PATH=%s VALUE=%u SOURCE=local-gui", request.path, value);
        }
        else emu_cli_printf("[TAB5/CLI] ERROR PATH=%s REASON=unknown-semantic-action", request.path);
        break;
    case TAB5_UI_CLI_PATH_RUN: {
        const tab5_ui_cli_route_t *route = tab5_ui_cli_route(request.path);
        lv_obj_t *root = NULL;
        lv_event_cb_t callback = NULL;
        if (route && route->scope == TAB5_UI_CLI_ROUTE_SETTINGS && current_tab == TAB_INTERNAL) {
            root = internal_settings_page; callback = settings_tile_event_cb;
        } else if (route && current_tab >= TAB_GROVE && current_tab <= TAB_MBUS) {
            tab_context_t *ctx = get_current_ctx();
            if (ctx) switch (route->scope) {
            case TAB5_UI_CLI_ROUTE_GLOBAL_WIFI:
                root = ctx->global_attacks_page; callback = global_attack_tile_event_cb; break;
            case TAB5_UI_CLI_ROUTE_COMPROMISED:
                root = ctx->compromised_data_page; callback = compromised_data_tile_event_cb; break;
            case TAB5_UI_CLI_ROUTE_BEACON_SPAM:
                root = ctx->beacon_spam_page; callback = beacon_spam_tile_event_cb; break;
            default: break;
            }
        }
        if (root && lv_obj_is_valid(root) && !lv_obj_has_flag(root, LV_OBJ_FLAG_HIDDEN) &&
            tab5_ui_cli_click_named(root, route->action, callback)) {
            emu_cli_printf("[TAB5/CLI] PATH=%s RESULT=%s", route->path,
                           route->scope == TAB5_UI_CLI_ROUTE_SETTINGS ?
                           "local-gui-opened" : "local-gui-dispatched");
        } else emu_cli_printf("[TAB5/CLI] ERROR PATH=%s REASON=%s", request.path,
                              route ? "unavailable-or-wrong-page" :
                                      "unknown-semantic-action");
        break;
    }
    case TAB5_UI_CLI_PATH_SET:
        if (!strcmp(request.path, "settings.screen-timeout")) {
            if (current_tab != TAB_INTERNAL || !screen_timeout_popup_overlay ||
                !lv_obj_is_valid(screen_timeout_popup_overlay)) {
                emu_cli_write(NULL, "[TAB5/CLI] ERROR PATH=settings.screen-timeout REASON=unavailable-or-wrong-page");
                break;
            }
            char *end = NULL;
            errno = 0;
            long value = strtol(request.value, &end, 10);
            if (errno || end == request.value || *end != '\0' || value < 0 || value > 4) {
                emu_cli_write(NULL, "[TAB5/CLI] ERROR PATH=settings.screen-timeout REASON=invalid-value RANGE=0..4");
                break;
            }
            if (tab5_ui_cli_set_dropdown(screen_timeout_popup_overlay,
                                         screen_timeout_dropdown_cb, (uint32_t)value))
                emu_cli_printf("[TAB5/CLI] PATH=settings.screen-timeout RESULT=local-gui-updated VALUE=%u PERSISTENCE=not-verified",
                               (unsigned)screen_timeout_setting);
            else emu_cli_write(NULL, "[TAB5/CLI] ERROR PATH=settings.screen-timeout REASON=unavailable-or-wrong-page");
            break;
        }
        if (!strcmp(request.path, "settings.screen-lock")) {
            if (current_tab == TAB_INTERNAL && screen_lock_popup_overlay &&
                lv_obj_is_valid(screen_lock_popup_overlay) &&
                (!strcmp(request.value, "0") || !strcmp(request.value, "1")) &&
                tab5_ui_cli_set_switch(screen_lock_popup_overlay,
                                       screen_lock_switch_cb, request.value[0] == '1'))
                emu_cli_printf("[TAB5/CLI] PATH=settings.screen-lock RESULT=local-gui-updated VALUE=%u PERSISTENCE=not-verified",
                               (unsigned)screen_lock_enabled);
            else emu_cli_write(NULL, "[TAB5/CLI] ERROR PATH=settings.screen-lock REASON=invalid-value-or-wrong-page");
            break;
        }
        if (!strcmp(request.path, "settings.screen-lock.auto")) {
            if (current_tab == TAB_INTERNAL && screen_lock_popup_overlay &&
                lv_obj_is_valid(screen_lock_popup_overlay) &&
                (!strcmp(request.value, "0") || !strcmp(request.value, "1")) &&
                tab5_ui_cli_set_switch(screen_lock_popup_overlay,
                                       auto_lock_switch_cb, request.value[0] == '1'))
                emu_cli_printf("[TAB5/CLI] PATH=settings.screen-lock.auto RESULT=local-gui-updated VALUE=%u PERSISTENCE=not-verified",
                               (unsigned)screen_auto_lock_enabled);
            else emu_cli_write(NULL, "[TAB5/CLI] ERROR PATH=settings.screen-lock.auto REASON=invalid-value-or-wrong-page");
            break;
        }
        if (!strcmp(request.path, "settings.rotation")) {
            if (current_tab != TAB_INTERNAL || !screen_rotation_popup_overlay ||
                !lv_obj_is_valid(screen_rotation_popup_overlay)) {
                emu_cli_write(NULL, "[TAB5/CLI] ERROR PATH=settings.rotation REASON=unavailable-or-wrong-page");
                break;
            }
            char *end = NULL;
            errno = 0;
            long value = strtol(request.value, &end, 10);
            if (errno || end == request.value || *end != '\0' || value < 0 || value > 3) {
                emu_cli_write(NULL, "[TAB5/CLI] ERROR PATH=settings.rotation REASON=invalid-value RANGE=0..3");
                break;
            }
            if (tab5_ui_cli_set_dropdown(screen_rotation_popup_overlay,
                                         screen_rotation_dropdown_cb, (uint32_t)value))
                emu_cli_printf("[TAB5/CLI] PATH=settings.rotation RESULT=local-gui-updated VALUE=%u EFFECT=next-restart PERSISTENCE=not-verified",
                               (unsigned)screen_rotation_setting);
            else emu_cli_write(NULL, "[TAB5/CLI] ERROR PATH=settings.rotation REASON=unavailable-or-wrong-page");
            break;
        }
        if (!strcmp(request.path, "settings.theme.boot-sound")) {
            if (current_tab != TAB_INTERNAL || !theme_popup_overlay ||
                !lv_obj_is_valid(theme_popup_overlay)) {
                emu_cli_write(NULL, "[TAB5/CLI] ERROR PATH=settings.theme.boot-sound REASON=unavailable-or-wrong-page");
                break;
            }
            char *end = NULL;
            errno = 0;
            long value = strtol(request.value, &end, 10);
            if (errno || end == request.value || *end != '\0' || value < 0 || value > 3) {
                emu_cli_write(NULL, "[TAB5/CLI] ERROR PATH=settings.theme.boot-sound REASON=invalid-value RANGE=0..3");
                break;
            }
            if (tab5_ui_cli_set_dropdown(theme_popup_overlay,
                                         theme_boot_sound_dropdown_cb, (uint32_t)value))
                emu_cli_printf("[TAB5/CLI] PATH=settings.theme.boot-sound RESULT=local-gui-updated VALUE=%u EFFECT=next-boot PERSISTENCE=not-verified",
                               (unsigned)boot_sound_mode);
            else emu_cli_write(NULL, "[TAB5/CLI] ERROR PATH=settings.theme.boot-sound REASON=unavailable-or-wrong-page");
            break;
        }
        if (!strcmp(request.path, "settings.theme.dark") ||
            !strcmp(request.path, "settings.theme.dashboard") ||
            !strcmp(request.path, "settings.theme.alert-sound")) {
            bool dark = !strcmp(request.path, "settings.theme.dark");
            bool dashboard = !strcmp(request.path, "settings.theme.dashboard");
            bool *state = dark ? &dark_mode_enabled :
                          dashboard ? &dashboard_enabled : &alert_sound_enabled;
            lv_event_cb_t callback = dark ? theme_dark_mode_switch_cb :
                                     dashboard ? theme_dashboard_switch_cb :
                                                 theme_alert_sound_switch_cb;
            if (current_tab == TAB_INTERNAL && theme_popup_overlay &&
                lv_obj_is_valid(theme_popup_overlay) &&
                (!strcmp(request.value, "0") || !strcmp(request.value, "1")) &&
                tab5_ui_cli_set_switch(theme_popup_overlay, callback,
                                       request.value[0] == '1'))
                emu_cli_printf("[TAB5/CLI] PATH=%s RESULT=local-gui-updated VALUE=%u EFFECT=%s PERSISTENCE=not-verified",
                               request.path, (unsigned)*state, dark ? "gui-rebuild" : "local-gui");
            else emu_cli_printf("[TAB5/CLI] ERROR PATH=%s REASON=invalid-value-or-wrong-page", request.path);
            break;
        }
        if (!strcmp(request.path, "settings.brightness") &&
            current_tab == TAB_INTERNAL && screen_brightness_slider &&
            lv_obj_is_valid(screen_brightness_slider) && screen_brightness_popup_overlay &&
            !lv_obj_has_flag(screen_brightness_popup_overlay, LV_OBJ_FLAG_HIDDEN) &&
            !lv_obj_has_state(screen_brightness_slider, LV_STATE_DISABLED)) {
            char *end = NULL;
            errno = 0;
            long value = strtol(request.value, &end, 10);
            if (!errno && end != request.value && *end == '\0' && value >= 1 && value <= 100) {
                lv_slider_set_value(screen_brightness_slider, (int32_t)value, LV_ANIM_OFF);
                lv_obj_send_event(screen_brightness_slider, LV_EVENT_VALUE_CHANGED, NULL);
                lv_obj_send_event(screen_brightness_slider, LV_EVENT_RELEASED, NULL);
                tab5_ui_cli_invalidate();
                emu_cli_printf("[TAB5/CLI] PATH=settings.brightness RESULT=local-gui-updated VALUE=%u PERSISTENCE=not-verified",
                               (unsigned)screen_brightness_setting);
            } else emu_cli_write(NULL, "[TAB5/CLI] ERROR PATH=settings.brightness REASON=invalid-value RANGE=1..100");
        } else emu_cli_printf("[TAB5/CLI] ERROR PATH=%s REASON=unavailable-or-wrong-page", request.path);
        break;
    case TAB5_UI_CLI_SECRET:
        emu_cli_write(NULL, "[TAB5/CLI] ERROR raw mutation unavailable; use a named semantic action");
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
